/* Frontend and backend of PELCR: the channel between them (see h/channel.h)

 Copyright (C) 1997-2015 Marco Pedicini

 This file is part of PELCR.

 PELCR is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 PELCR is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with PELCR.  If not, see <http://www.gnu.org/licenses/>.  */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include "var.h"

#ifndef MSG_NOSIGNAL /* macOS: SIGPIPE is ignored instead (ch_nonblocking) */
#define MSG_NOSIGNAL 0
#endif

extern int yyparse(void);

int pelcr_role = PELCR_ALONE;
int principal_rank = INITIALIZERPROCESS;

/* ------------------------------------------------------------------------------------------- */
/* blocks on the channel: a header and, for CH_ACTIONS, the records of h/message.h */

#define CH_HELLO 1    /* backend -> frontend: count = the ranks of the backend */
#define CH_ACTIONS 2  /* both ways: count records */
#define CH_TERM_END 3 /* frontend -> backend: the term is over */
#define CH_STATS 4    /* backend -> frontend: the counters of the term (count longs) */
#define CH_BYE 5      /* frontend -> backend: the channel closes */
#define CH_SINK 6     /* frontend -> backend: the ranks drop the cold edges of this channel (h/channel.h) */
#define CH_DEBTS 7    /* backend -> frontend: count records ch_debt, the net debts of a batch of one rank */

typedef struct ch_header {
	int type;
	int count;
	long bytes; /* of what follows the header */
} ch_header;

static int ch_fd = -1;     /* the channel */
static int ch_listen = -1; /* the gateway: the socket that accepts channels */
static int ch_rank = -1;   /* the gateway: the rank of the open channel (h/channel.h) */
static int ch_next = 0;    /* the gateway: channels opened so far */
static long ch_dropped = 0; /* the gateway: messages for a channel that is closed */

/* output: complete blocks not yet written (from out_sent), then the block being filled */
static char *out_buf = NULL;
static size_t out_len = 0, out_cap = 0, out_sent = 0;
static size_t blk_start = 0;
static int blk_count = 0, blk_open = 0;

/* input of the gateway: bytes read and not yet a complete block */
static char *in_buf = NULL;
static size_t in_len = 0, in_cap = 0;

static long ch_records_out = 0, ch_records_in = 0;

/* a change of a debt of the frontend, as a rank that sinks sends it (CH_DEBTS) */
typedef struct ch_debt {
	long key;
	int creator;
	int side;
	int delta;
	int pad;
} ch_debt;

static void serve_close(const char *why);
static void ch_close_block(void);

/* the records of a block: the frontend processes its queue at least this often, so that it never
   holds more than about this many messages from the channel (its queue has a maximum) */
#define CH_BLOCK_RECORDS 65536

static void
ch_reserve(char **b, size_t *cap, size_t need) {
	if (need <= *cap)
		return;
	size_t c = (*cap == 0) ? 65536 : *cap;
	while (c < need)
		c *= 2;
	char *p = (char *)realloc(*b, c);
	if (p == NULL) {
		fprintf(stderr, "(%d) PELCR channel: no memory for %zu bytes\n", rank, c);
		exit(-1);
	}
	*b = p;
	*cap = c;
}

/* the record of m in the block being filled; m no longer owns its weight (MessagePack) */
static void
ch_write_record(struct messaggio *m) {
	if (!blk_open) {
		ch_reserve(&out_buf, &out_cap, out_len + sizeof(ch_header));
		blk_start = out_len;
		out_len += sizeof(ch_header);
		blk_count = 0;
		blk_open = 1;
	}
	ch_reserve(&out_buf, &out_cap,
	           out_len + MessagePackBound(m));
	out_len += MessagePack(out_buf + out_len, m);
	blk_count++;
	ch_records_out++;
	if (blk_count >= CH_BLOCK_RECORDS)
		ch_close_block();
}

static void
ch_close_block(void) {
	ch_header h;

	if (!blk_open)
		return;
	h.type = CH_ACTIONS;
	h.count = blk_count;
	h.bytes = (long)(out_len - blk_start - sizeof(ch_header));
	memcpy(out_buf + blk_start, &h, sizeof(h));
	blk_open = 0;
}

/* a block without records, or with count longs */
static void
ch_put_block(int type, int count, const void *payload, long bytes) {
	ch_header h;

	ch_close_block();
	h.type = type;
	h.count = count;
	h.bytes = bytes;
	ch_reserve(&out_buf, &out_cap, out_len + sizeof(h) + (size_t)bytes);
	memcpy(out_buf + out_len, &h, sizeof(h));
	out_len += sizeof(h);
	if (bytes > 0) {
		memcpy(out_buf + out_len, payload, (size_t)bytes);
		out_len += (size_t)bytes;
	}
}

/* write the complete blocks: all of them (blocking), or what the socket takes now */
static void
ch_flush(int blocking) {
	ch_close_block();
	while ((ch_fd >= 0) && (out_sent < out_len)) {
		ssize_t n = send(ch_fd, out_buf + out_sent, out_len - out_sent, MSG_NOSIGNAL);
		if (n > 0) {
			out_sent += (size_t)n;
			continue;
		}
		if ((n < 0) && (errno == EINTR))
			continue;
		if ((n < 0) && ((errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == ENOBUFS))) {
			/* the socket takes nothing now (ENOBUFS: macOS under load): later */
			struct pollfd p;
			if (!blocking)
				return;
			p.fd = ch_fd;
			p.events = POLLOUT;
			poll(&p, 1, 1000);
			continue;
		}
		fprintf(stderr, "(%d) PELCR channel: write failed (%s)\n", rank, strerror(errno));
		if (pelcr_role == PELCR_BACKEND) {
			serve_close("write failed");
			return;
		}
		close(ch_fd);
		ch_fd = -1;
		break;
	}
	if (out_sent == out_len)
		out_sent = out_len = 0;
}

/* blocking read of n bytes; 0 if the channel closed */
static int
ch_read_all(void *dst, size_t n) {
	char *p = (char *)dst;

	while (n > 0) {
		ssize_t r = recv(ch_fd, p, n, 0);
		if (r > 0) {
			p += r;
			n -= (size_t)r;
		} else if ((r < 0) && (errno == EINTR))
			continue;
		else if ((r < 0) && ((errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == ENOBUFS))) {
			struct pollfd q;
			q.fd = ch_fd;
			q.events = POLLIN;
			poll(&q, 1, 1000);
		} else
			return 0;
	}
	return 1;
}

static void
ch_nonblocking(int fd) {
	int one = 1;

	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
	signal(SIGPIPE, SIG_IGN); /* a channel that closes is seen by send (EPIPE) */
}

/* ------------------------------------------------------------------------------------------- */
/* where the nodes are */

/* the hot initial nodes of a frontend go to the ranks of the backend in round robin, in the order
   in which InitializeIncoming meets them; every message names a node with the same rank */
static node **initial_node = NULL;
static int *initial_rank = NULL;
static long initial_cap = 0, initial_used = 0;
static int initial_next = 0;

void
ChannelInitialReset(void) {
	free(initial_node);
	free(initial_rank);
	initial_node = NULL;
	initial_rank = NULL;
	initial_cap = initial_used = 0;
	initial_next = 0;
}

static unsigned long
pointer_hash(const void *p) {
	unsigned long z = (unsigned long)p;

	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9UL;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebUL;
	return z ^ (z >> 31);
}

static int
initial_round_robin(node *n) {
	unsigned long i;

	if (2 * (initial_used + 1) > initial_cap) {
		node **on = initial_node;
		int *orr = initial_rank;
		long oc = initial_cap, j;

		initial_cap = (initial_cap == 0) ? 1024 : 2 * initial_cap;
		initial_node = (node **)calloc((size_t)initial_cap, sizeof(node *));
		initial_rank = (int *)calloc((size_t)initial_cap, sizeof(int));
		if ((initial_node == NULL) || (initial_rank == NULL)) {
			fprintf(stderr, "(%d) PELCR frontend: no memory for the initial nodes\n", rank);
			exit(-1);
		}
		for (j = 0; j < oc; j++)
			if (on[j] != NULL) {
				for (i = pointer_hash(on[j]) % (unsigned long)initial_cap; initial_node[i] != NULL;
				     i = (i + 1) % (unsigned long)initial_cap)
					;
				initial_node[i] = on[j];
				initial_rank[i] = orr[j];
			}
		free(on);
		free(orr);
	}
	for (i = pointer_hash(n) % (unsigned long)initial_cap; initial_node[i] != NULL; i = (i + 1) % (unsigned long)initial_cap)
		if (initial_node[i] == n)
			return initial_rank[i];
	initial_node[i] = n;
	initial_rank[i] = initial_next;
	initial_next = (initial_next + 1) % size;
	initial_used++;
	return initial_rank[i];
}

int
ChannelInitialRank(node *n) {
	if (pelcr_role == PELCR_FRONTEND)
		return (n->sto == OUT) ? rank : initial_round_robin(n);
	return rank;
}

int
ColdNodeRank(edge *XI, edge *XJ) {
	if (pelcr_role == PELCR_BACKEND)
		return (XI->sto == OUT) ? XI->rankpuit : XJ->rankpuit;
	return rank;
}

void
ChannelMarkCreated(struct messaggio *m, edge *other) {
	if ((pelcr_role == PELCR_BACKEND) && (m->vtarget.rankpuit >= size))
		m->vtarget.sign = CH_CREATED | ((other->rankpuit < size) ? CH_OTHER_BACKEND : 0);
}

/* ------------------------------------------------------------------------------------------- */
/* the debts of the frontend: the EOTs that the sides of its nodes wait from the backend */

typedef struct debt {
	long key; /* the node: its key for its creator (an address, or a booking) */
	int creator;
	int side;
	int balance;
	int used;
} debt;

static debt *debts = NULL;
static long debts_cap = 0, debts_used = 0;
static long unbalanced = 0; /* sides with balance != 0 */
static long debt_initial = 0, debt_created = 0, debt_moved = 0, debt_eot = 0;

static unsigned long
debt_hash(int creator, long key, int side) {
	unsigned long z = (unsigned long)key ^ ((unsigned long)creator << 48) ^ ((unsigned long)side << 63);

	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9UL;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebUL;
	return z ^ (z >> 31);
}

/* the slot of the side (creator, key, side), new with balance 0 if it was not there */
static unsigned long
debt_find(int creator, long key, int side) {
	unsigned long i;

	if (2 * (debts_used + 1) > debts_cap) {
		debt *old = debts;
		long oldcap = debts_cap, j;

		debts_cap = (debts_cap == 0) ? 4096 : 2 * debts_cap;
		debts = (debt *)calloc((size_t)debts_cap, sizeof(debt));
		if (debts == NULL) {
			fprintf(stderr, "(%d) PELCR frontend: no memory for the debts\n", rank);
			exit(-1);
		}
		debts_used = 0;
		for (j = 0; j < oldcap; j++)
			if (old[j].used)
				debts[debt_find(old[j].creator, old[j].key, old[j].side)].balance = old[j].balance;
		free(old);
	}
	for (i = debt_hash(creator, key, side) % (unsigned long)debts_cap;; i = (i + 1) % (unsigned long)debts_cap) {
		debt *d = &debts[i];
		if (!d->used) {
			d->used = 1;
			d->creator = creator;
			d->key = key;
			d->side = side;
			d->balance = 0;
			debts_used++;
			return i;
		}
		if ((d->creator == creator) && (d->key == key) && (d->side == side))
			return i;
	}
}

/* a side whose balance is back to 0 leaves the table (a side that is not there has balance 0), so the
   table holds only the unbalanced sides; linear probing: the slots after it move back */
static void
debt_remove(unsigned long i) {
	unsigned long j = i, h, cap = (unsigned long)debts_cap;

	for (;;) {
		j = (j + 1) % cap;
		if (!debts[j].used)
			break;
		h = debt_hash(debts[j].creator, debts[j].key, debts[j].side) % cap;
		/* the slot j can fill the hole i when its home h is not in (i, j] (cyclically) */
		if ((i <= j) ? ((h <= i) || (h > j)) : ((h <= i) && (h > j))) {
			debts[i] = debts[j];
			i = j;
		}
	}
	debts[i].used = 0;
	debts_used--;
}

static void
debt_add(int creator, long key, int side, int delta) {
	unsigned long i = debt_find(creator, key, side);
	debt *d = &debts[i];
	int before = d->balance;

	d->balance += delta;
	if ((before == 0) && (d->balance != 0))
		unbalanced++;
	else if ((before != 0) && (d->balance == 0))
		unbalanced--;
	if (d->balance == 0)
		debt_remove(i);
}

static void
debts_reset(void) {
	free(debts);
	debts = NULL;
	debts_cap = debts_used = unbalanced = 0;
	debt_initial = debt_created = debt_moved = debt_eot = 0;
}

/* the changes of the debts of the frontend that a message to the frontend makes: applied by the
   frontend when the message arrives (frontend_account), or by the rank that drops the message when
   the channel sinks (sink_take): the same function for both */
#define DEBT_CREATED 0 /* +1: the other side of a cold node created by the backend, its other edge there */
#define DEBT_MOVED 1   /* -1: an optimization of one moved into the frontend the edge PLUS of a side */
#define DEBT_EOT 2     /* -1: the EOT of a side (EOT_TAG, or EOTADD_TAG with an edge) */

typedef void (*debt_fn)(int creator, long key, int side, int delta, int kind);

static void
message_debts(const struct messaggio *m, debt_fn add) {
	switch (m->tpy) {
		case EOT_TAG:
			add(m->vsource.creator, (long)m->vsource.source, m->side, -1, DEBT_EOT);
			break;
		case ADD_TAG:
		case EOTADD_TAG:
			if (m->vtarget.sign & CH_CREATED) {
				if (m->vtarget.sign & CH_OTHER_BACKEND)
					add(m->vsource.creator, (long)m->vsource.source, !m->vsource.side, +1, DEBT_CREATED);
			} else /* an optimization of one: the edge PLUS of the source side is now in the frontend */
				add(m->vsource.creator, (long)m->vsource.source, m->vsource.side, -1, DEBT_MOVED);
			if (m->tpy == EOTADD_TAG)
				add(m->vtarget.creator, (long)m->vtarget.source, m->side, -1, DEBT_EOT);
			break;
	}
}

static void
frontend_debt(int creator, long key, int side, int delta, int kind) {
	debt_add(creator, key, side, delta);
	if (kind == DEBT_CREATED)
		debt_created++;
	else if (kind == DEBT_MOVED)
		debt_moved++;
	else
		debt_eot++;
}

/* a message that the frontend receives from the backend */
static void
frontend_account(struct messaggio *m) {
	message_debts(m, frontend_debt);
}

/* ------------------------------------------------------------------------------------------- */
/* the frontend sink: a rank of the backend drops the messages to a sinking channel (h/channel.h)
   and keeps their debts in a batch: one net change for each side, sent as one block */

#ifndef SINK_BATCH
#define SINK_BATCH 65536 /* sides in the batch of a rank: sent at once when there are so many */
#endif
#ifndef SINK_GATEWAY_BATCH
#define SINK_GATEWAY_BATCH (1L << 20) /* ... of the gateway, which adds to it the batches of the other ranks */
#endif
#ifndef SINK_IDLE_US
#define SINK_IDLE_US 20000.0 /* an idle rank sends its batch at most this often (microseconds) */
#endif

typedef struct sink_entry {
	long key;
	int creator;
	int side;
	int delta;
	int used;
} sink_entry;

static sink_entry *sink_tab = NULL;
static long sink_cap = 0, sink_used = 0;
/* the slots taken since the last sink_flush (2026-12-30): sink_flush visits them and not the whole table, at
   least 2 SINK_BATCH entries; at 127 ranks on iulia (dd7, perf) that scan took 8-9 % of the cycles of a rank,
   flushing when idle */
static long *sink_list = NULL, sink_list_n = 0;
static int sink_chan = -1;        /* the channel of the batch */
static double sink_last = 0.0;    /* the last batch sent */

/* the counters of a term on this rank (CH_STATS) */
static long sink_edges = 0, sink_eots = 0, sink_other = 0; /* messages dropped: ADD/EOTADD, EOT, others */
static long sink_bytes = 0;                                /* the bytes of their records (MessagePack) */
static long sink_debts[3] = {0, 0, 0};                     /* changes of debts, by kind (DEBT_*) */
static long sink_records = 0, sink_batches = 0;            /* net changes sent to the gateway, in batches */
static long sink_ch_records = 0, sink_ch_blocks = 0;       /* the gateway: net changes written on the channel */
static long sink_created_other = 0, sink_created_both = 0; /* edges of cold nodes created here */

/* the gateway: Isend of the other ranks still in flight */
static MPI_Request *sink_req = NULL;
static char **sink_reqbuf = NULL;
static int sink_nreq = 0, sink_capreq = 0;

static double now_seconds(void);

static void
sink_tab_grow(void) {
	sink_entry *old = sink_tab;
	long oldcap = sink_cap, j;

	sink_cap = (sink_cap == 0) ? 2 * SINK_BATCH : 2 * sink_cap;
	sink_tab = (sink_entry *)calloc((size_t)sink_cap, sizeof(sink_entry));
	sink_list = (long *)realloc(sink_list, (size_t)sink_cap * sizeof(long)); /* at most half full */
	if ((sink_tab == NULL) || (sink_list == NULL)) {
		fprintf(stderr, "(%d) PELCR backend: no memory for the batch of debts\n", rank);
		exit(-1);
	}
	sink_used = 0;
	sink_list_n = 0;
	for (j = 0; j < oldcap; j++)
		if (old[j].used) {
			unsigned long i;
			for (i = debt_hash(old[j].creator, old[j].key, old[j].side) % (unsigned long)sink_cap; sink_tab[i].used;
			     i = (i + 1) % (unsigned long)sink_cap)
				;
			sink_tab[i] = old[j];
			sink_used++;
			sink_list[sink_list_n++] = (long)i;
		}
	free(old);
}

static void
sink_add(int creator, long key, int side, int delta) {
	unsigned long i;

	if (2 * (sink_used + 1) > sink_cap)
		sink_tab_grow();
	for (i = debt_hash(creator, key, side) % (unsigned long)sink_cap;; i = (i + 1) % (unsigned long)sink_cap) {
		sink_entry *e = &sink_tab[i];
		if (!e->used) {
			e->used = 1;
			e->creator = creator;
			e->key = key;
			e->side = side;
			e->delta = delta;
			sink_used++;
			sink_list[sink_list_n++] = (long)i;
			break;
		}
		if ((e->creator == creator) && (e->key == key) && (e->side == side)) {
			e->delta += delta;
			break;
		}
	}
}

static void
sink_debt(int creator, long key, int side, int delta, int kind) {
	sink_add(creator, key, side, delta);
	sink_debts[kind]++;
}

/* the gateway: a batch of debts goes on the channel as one block, if its channel is still open */
static void
sink_deliver(int chan, int n, const ch_debt *r) {
	if ((ch_fd >= 0) && (chan == ch_rank)) {
		ch_put_block(CH_DEBTS, n, r, (long)n * (long)sizeof(ch_debt));
		sink_ch_records += n;
		sink_ch_blocks++;
	} else
		ch_dropped += n;
}

static void sink_flush(void);

/* the gateway and the batch of another rank.  Idle, it adds the batch to its own one, which it sends
   whole, so that the changes of a side made on two ranks (a +1 here, its -1 there) cancel before the
   channel; busy, it does not spend its time on that: it sends its own batch, then the other one as it
   is (in this order: the batches of each rank reach the channel in the order in which they came).
   The frontend still sees, at the end of each block, the balances of the stream of edges at a point
   where every rank has sent a prefix of its stream (its batches up to one), which is safe
   (h/channel.h) */
static void
sink_absorb(int chan, int n, const ch_debt *r, int idle) {
	int i;

	if ((ch_fd < 0) || (chan != ch_rank)) {
		ch_dropped += n; /* a channel that closed */
		return;
	}
	if (((sink_chan != chan) || !idle) && (sink_used > 0))
		sink_flush();
	if (!idle) {
		sink_deliver(chan, n, r);
		return;
	}
	sink_chan = chan;
	for (i = 0; i < n; i++)
		sink_add(r[i].creator, r[i].key, r[i].side, r[i].delta);
}

/* the batch of this rank, to the frontend of its channel: the sides whose net change is not 0 */
static void
sink_flush(void) {
	long i, k;
	int n = 0;
	char *buf;
	ch_debt *r;

	sink_last = now_seconds();
	if (sink_used == 0)
		return;
	buf = (char *)malloc(2 * sizeof(int) + (size_t)sink_used * sizeof(ch_debt));
	if (buf == NULL) {
		fprintf(stderr, "(%d) PELCR backend: no memory for a batch of debts\n", rank);
		exit(-1);
	}
	r = (ch_debt *)(buf + 2 * sizeof(int));
	for (k = 0; k < sink_list_n; k++)
		if (i = sink_list[k], sink_tab[i].used) {
			if (sink_tab[i].delta != 0) {
				r[n].key = sink_tab[i].key;
				r[n].creator = sink_tab[i].creator;
				r[n].side = sink_tab[i].side;
				r[n].delta = sink_tab[i].delta;
				r[n].pad = 0;
				n++;
			}
			sink_tab[i].used = 0;
		}
	sink_used = 0;
	sink_list_n = 0;
	if (n == 0) {
		free(buf);
		return;
	}
	if (rank == CH_GATEWAY) {
		sink_deliver(sink_chan, n, r);
		free(buf);
		return;
	}
	sink_records += n;
	sink_batches++;
	/* to the gateway, after the batches sent before it (MPI keeps their order) */
	memcpy(buf, &sink_chan, sizeof(int));
	memcpy(buf + sizeof(int), &n, sizeof(int));
	if (sink_nreq == sink_capreq) {
		sink_capreq = (sink_capreq == 0) ? 16 : 2 * sink_capreq;
		sink_req = (MPI_Request *)realloc(sink_req, (size_t)sink_capreq * sizeof(MPI_Request));
		sink_reqbuf = (char **)realloc(sink_reqbuf, (size_t)sink_capreq * sizeof(char *));
		if ((sink_req == NULL) || (sink_reqbuf == NULL)) {
			fprintf(stderr, "(%d) PELCR backend: no memory for the batches in flight\n", rank);
			exit(-1);
		}
	}
	MPI_Isend(buf, (int)(2 * sizeof(int) + (size_t)n * sizeof(ch_debt)), MPI_BYTE, CH_GATEWAY, CHANNEL_DEBTS_TAG,
	          MPI_COMM_WORLD, &sink_req[sink_nreq]);
	sink_reqbuf[sink_nreq++] = buf;
}

/* a message toward a node of a sinking channel: its debts in the batch, then it is dropped */
static void
sink_take(struct messaggio *m, int chan) {
	if ((sink_chan != chan) && (sink_used > 0))
		sink_flush(); /* a batch of another channel (a closed one) */
	sink_chan = chan;
	message_debts(m, sink_debt);
	switch (m->tpy) {
		case ADD_TAG:
		case EOTADD_TAG:
			sink_edges++;
			if (m->vtarget.sign & CH_CREATED) {
				if (m->vtarget.sign & CH_OTHER_BACKEND)
					sink_created_other++;
				else
					sink_created_both++;
			}
			break;
		case EOT_TAG:
			sink_eots++;
			break;
		default:
			sink_other++; /* COLD_TAG: the frontend does nothing with it */
	}
	sink_bytes += (long)(sizeof(int) + MESSAGE_FIXED + W_BYTES(MessageWeight(m)));
	MessageFreeWeight(m);
}

/* each turn of ServeLoop: the gateway takes the batches of the other ranks, every rank sends its
   batch when it is large, or when it is idle (so the last debts of a term always arrive) */
static void
sink_tick(int idle) {
	int k;

	if (rank == CH_GATEWAY)
		for (;;) {
			static char *rb = NULL;
			static int rbcap = 0;
			int flag = 0, bytes, chan, n;
			MPI_Message mm;
			MPI_Status st;
			MPI_Improbe(MPI_ANY_SOURCE, CHANNEL_DEBTS_TAG, MPI_COMM_WORLD, &flag, &mm, &st);
			if (!flag)
				break;
			MPI_Get_count(&st, MPI_BYTE, &bytes);
			if (bytes > rbcap) {
				rbcap = bytes;
				rb = (char *)realloc(rb, (size_t)rbcap);
				if (rb == NULL) {
					fprintf(stderr, "(%d) PELCR backend: no memory for a batch of debts\n", rank);
					exit(-1);
				}
			}
			MPI_Mrecv(rb, bytes, MPI_BYTE, &mm, &st);
			memcpy(&chan, rb, sizeof(int));
			memcpy(&n, rb + sizeof(int), sizeof(int));
			sink_absorb(chan, n, (const ch_debt *)(rb + 2 * sizeof(int)), idle);
		}
	for (k = 0; k < sink_nreq;) {
		int done = 0;
		MPI_Test(&sink_req[k], &done, MPI_STATUS_IGNORE);
		if (done) {
			free(sink_reqbuf[k]);
			sink_req[k] = sink_req[--sink_nreq];
			sink_reqbuf[k] = sink_reqbuf[sink_nreq];
		} else
			k++;
	}
	if ((sink_used >= ((rank == CH_GATEWAY) ? SINK_GATEWAY_BATCH : SINK_BATCH))
	    || ((sink_used > 0) && idle && (1e6 * (now_seconds() - sink_last) >= SINK_IDLE_US)))
		sink_flush();
}

int
ChannelFrontendSink(void) {
	const char *v = getenv("PELCR_FRONTEND_SINK");

	if ((v == NULL) || (v[0] == '\0') || (strcmp(v, "0") == 0) || (strcmp(v, "off") == 0))
		return 0;
	if (strcmp(v, "count") != 0) {
		fprintf(stderr, "PELCR_FRONTEND_SINK=%s: only count is known, so no frontend sink\n", v);
		return 0;
	}
	return 1;
}

/* ------------------------------------------------------------------------------------------- */
/* routing */

int
ChannelRoute(struct messaggio *m, int dest) {
	m->sender = rank;
	if (pelcr_role == PELCR_FRONTEND) {
		if (dest == rank)
			return dest;
		/* an edge from a node of the frontend held by the backend: its side waits for the EOT */
		if (((m->tpy == ADD_TAG) || (m->tpy == EOTADD_TAG)) && (m->vsource.rankpuit == rank)) {
			debt_add(m->vsource.creator, (long)m->vsource.source, m->vsource.side, +1);
			debt_initial++;
		}
		ch_write_record(m);
		return -1;
	}
	if ((pelcr_role == PELCR_BACKEND) && (dest >= size)) {
		if (ChannelSinks(dest)) { /* the frontend sink: counted and dropped here, its debts kept */
			sink_take(m, dest);
			return -1;
		}
		if (rank != CH_GATEWAY)
			return CH_GATEWAY;
		ChannelForward(m);
		return -1;
	}
	return dest;
}

int
ChannelForward(struct messaggio *m) {
	if ((pelcr_role != PELCR_BACKEND) || (rank != CH_GATEWAY) || (m->vtarget.rankpuit < size))
		return 0;
	if ((ch_fd >= 0) && (m->vtarget.rankpuit == ch_rank))
		ch_write_record(m);
	else {
		/* a term whose channel closed: its frontend is gone */
		MessageFreeWeight(m);
		ch_dropped++;
	}
	return 1;
}

/* ------------------------------------------------------------------------------------------- */
/* the backend */

static void
serve_listen(int port) {
	struct sockaddr_in a;
	int one = 1;

	ch_listen = socket(AF_INET, SOCK_STREAM, 0);
	if (ch_listen < 0) {
		perror("PELCR backend: socket");
		exit(-1);
	}
	setsockopt(ch_listen, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	a.sin_port = htons((unsigned short)port);
	if ((bind(ch_listen, (struct sockaddr *)&a, sizeof(a)) < 0) || (listen(ch_listen, 8) < 0)) {
		perror("PELCR backend: bind/listen");
		exit(-1);
	}
	fcntl(ch_listen, F_SETFL, fcntl(ch_listen, F_GETFL, 0) | O_NONBLOCK);
	printf("(%d) backend of %d ranks: waiting for frontends on port %d\n", rank, size, port);
	fflush(stdout);
}

/* the changes of debts still in the batch of this rank (not 0): none at the end of a term */
static long
sink_pending(void) {
	long i, n = 0;

	for (i = 0; i < sink_cap; i++)
		if (sink_tab[i].used && (sink_tab[i].delta != 0))
			n++;
	return n;
}

/* The useful time of a term in a backend (Marco, 2026-12-28: a backend never ends, its time is the one of the
   last useful step): the gateway notes when the first actions of the term arrive, every rank the end of its
   last iteration that processed actions, and the time of those iterations.  At the end of the term the gateway
   sends the frontend the last of those ends minus the start, and the busy time per rank (mean and largest).
   The clock is the time of day: the ranks of one machine read the same clock. */
static double serve_term_start = -1.0, serve_last_work = 0.0, serve_busy = 0.0;
/* the iterations of ServeLoop in the term, and those that processed actions (2026-12-30): the useful time
   over the iterations of a rank is the cost of one turn of the loop, the floor of the latency of a hop when
   the ranks are mostly idle (dd7 at 127 ranks: about 6 s of work per rank in 96 s) */
static long serve_iterations = 0, serve_work_iterations = 0;

static double
serve_clock(void) {
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (double)tv.tv_sec + 1e-6 * (double)tv.tv_usec;
}

/* the counters of a term on this rank, then zero */
static void
serve_counters(long *c) {
	long pending = sink_pending();

	if (pending > 0) /* the end of the term came before the debts of this rank: a fault of the protocol */
	{
		printf("(%d) frontend sink: %ld changes of debts still in the batch at the end of the term\n", rank, pending);
		fflush(stdout);
	}
	c[0] = edge_compositions;
	c[1] = fires;
	c[2] = one_optimizations;
	c[3] = family_reductions;
	c[4] = hot_nodes;
	c[5] = processed_actions;
	c[6] = addrev_compositions;
	c[7] = failed_compositions;
	/* the frontend sink (h/channel.h) */
	c[8] = sink_edges;
	c[9] = sink_eots;
	c[10] = sink_other;
	c[11] = sink_bytes;
	c[12] = sink_debts[DEBT_CREATED];
	c[13] = sink_debts[DEBT_MOVED];
	c[14] = sink_debts[DEBT_EOT];
	c[15] = sink_records;
	c[16] = sink_batches;
	c[17] = sink_created_other + sink_created_both / 2; /* cold nodes created (both edges sent from here) */
	c[18] = sink_ch_records;
	c[19] = sink_ch_blocks;
	/* ADDREV and EOT of the term (rev.c, graph.c): how much of the contraction the order allowed */
	RevTermCounters(&c[20]); /* c[20] sent, c[21] forwarded, c[22] missed, c[23] too long */
	c[24] = eot_alone;
	c[25] = eot_with_edge;
	c[26] = (long)(serve_last_work * 1e6); /* microseconds of the time of day; the largest over the ranks */
	c[27] = (long)(serve_busy * 1e6);      /* summed over the ranks */
	c[28] = c[27];                         /* the largest over the ranks */
	serve_last_work = serve_busy = 0.0;
	LatencyCounters(c + 29);               /* PELCR_LATENCY: summed over the ranks */
	c[29 + LATENCY_COUNTERS] = serve_iterations;          /* summed over the ranks */
	c[30 + LATENCY_COUNTERS] = serve_work_iterations;
	LoopStatCounters(c + 31 + LATENCY_COUNTERS);           /* PELCR_LOOPSTAT: summed over the ranks (maxima: largest) */
	serve_iterations = serve_work_iterations = 0;
	eot_alone = eot_with_edge = 0;
	edge_compositions = fires = one_optimizations = family_reductions = processed_actions = 0;
	addrev_compositions = failed_compositions = 0;
	sink_edges = sink_eots = sink_other = sink_bytes = sink_records = sink_batches = 0;
	sink_ch_records = sink_ch_blocks = 0;
	sink_debts[0] = sink_debts[1] = sink_debts[2] = 0;
	sink_created_other = sink_created_both = 0;
	/* the keys of the graph builder are addresses of the frontend: the next term reuses them */
	table_idestroy(BookTable[size]);
	table_init(BookTable[size]);
}

#define SERVE_COUNTERS (31 + LATENCY_COUNTERS + LOOPSTAT_COUNTERS)

static void
serve_term_end(void) {
	long total[SERVE_COUNTERS], c[SERVE_COUNTERS];
	int r, k;
	MPI_Status st;

	serve_counters(total);
	for (r = 0; r < size; r++)
		if (r != CH_GATEWAY) {
			int ask = 1;
			MPI_Send(&ask, 1, MPI_INT, r, CHANNEL_STATS_TAG, MPI_COMM_WORLD);
			MPI_Recv(c, SERVE_COUNTERS, MPI_LONG, r, CHANNEL_STATS_TAG, MPI_COMM_WORLD, &st);
			for (k = 0; k < 31 + LATENCY_COUNTERS; k++)
				if ((k == 26) || (k == 28))
					total[k] = (c[k] > total[k]) ? c[k] : total[k];
				else
					total[k] += c[k];
			LoopStatMerge(total + 31 + LATENCY_COUNTERS, c + 31 + LATENCY_COUNTERS);
		}
	/* the useful time of the term: from its first actions to the last useful step of any rank */
	total[26] = ((total[26] > 0) && (serve_term_start > 0.0)) ? total[26] - (long)(serve_term_start * 1e6) : 0;
	total[27] /= size;
	total[29 + LATENCY_COUNTERS] /= size; /* per rank */
	total[30 + LATENCY_COUNTERS] /= size;
	serve_term_start = -1.0;
	ch_put_block(CH_STATS, SERVE_COUNTERS, total, (long)sizeof(total));
	printf("(%d) term over: %ld compositions, %ld family reductions, %ld hot nodes left (%ld messages of closed "
	       "channels dropped)\n",
	       rank, total[0], total[3], total[4], ch_dropped);
	printf("(%d) term composition breakdown: ordinary %ld, ADDREV %ld, one-optimizations %ld, failed %ld\n", rank,
	       total[0], total[6], total[2], total[7]);
	printf("(%d) term useful time: %.3f s from its first actions to the last useful step; busy per rank %.3f s on average, "
	       "%.3f s at most\n", rank, 1e-6 * total[26], 1e-6 * total[27], 1e-6 * total[28]);
	printf("(%d) term ADDREV and EOT: %ld sent, %ld forwarded, %ld missed (unary known only by a later EOT), %ld too "
	       "long; EOT %ld alone, %ld with an edge\n",
	       rank, total[20], total[21], total[22], total[23], total[24], total[25]);
	if (total[8] + total[9] + total[10] > 0)
		printf("(%d) frontend sink: %ld edges, %ld EOT, %ld other messages dropped on the ranks (%ld bytes of records); "
		       "debts +%ld -%ld -%ld, %ld net changes to the gateway in %ld batches, %ld on the channel in %ld blocks\n",
		       rank, total[8], total[9], total[10], total[11], total[12], total[13], total[14], total[15], total[16],
		       total[18], total[19]);
	fflush(stdout);
}

static void
serve_close(const char *why) {
	printf("(%d) channel closed (%s): %ld records in, %ld out\n", rank, why, ch_records_in, ch_records_out);
	fflush(stdout);
	close(ch_fd);
	ch_fd = -1;
	ch_rank = -1;
	in_len = out_len = out_sent = 0;
	blk_open = 0;
	ch_records_in = ch_records_out = 0;
}

static void
serve_blocks(void) {
	size_t pos = 0;

	while (in_len - pos >= sizeof(ch_header)) {
		ch_header h;
		memcpy(&h, in_buf + pos, sizeof(h));
		if (in_len - pos - sizeof(h) < (size_t)h.bytes)
			break;
		pos += sizeof(h);
		if (h.type == CH_ACTIONS) {
			char *p = in_buf + pos;
			int i;
			if (serve_term_start < 0.0)
				serve_term_start = serve_clock(); /* the first actions of a term */
			for (i = 0; i < h.count; i++) {
				struct messaggio m;
				p += MessageUnpack(&m, p);
				ch_records_in++;
				PushMessage(&m);
			}
		} else if (h.type == CH_TERM_END)
			serve_term_end();
		else if ((h.type == CH_SINK) && !ChannelSinks(ch_rank)) {
			/* the frontend sink: the nodes of the frontend are now in the sinking range (h/channel.h) */
			ch_rank += CH_SLOTS;
			printf("(%d) channel rank %d: the ranks drop its cold edges (frontend sink)\n", rank, ch_rank);
			fflush(stdout);
		}
		else if (h.type == CH_BYE) {
			serve_close("bye");
			return;
		}
		pos += (size_t)h.bytes;
	}
	memmove(in_buf, in_buf + pos, in_len - pos);
	in_len -= pos;
}

static void
serve_poll(void) {
	if (ch_fd < 0) {
		int fd = accept(ch_listen, NULL, NULL);
		int n = size;
		if (fd < 0)
			return;
		ch_fd = fd;
		ch_nonblocking(ch_fd);
		ch_rank = size + 1 + (ch_next++ % CH_SLOTS);
		{
			long r = ch_rank;
			ch_put_block(CH_HELLO, n, &r, (long)sizeof(r));
		}
		printf("(%d) channel open (rank %d)\n", rank, ch_rank);
		fflush(stdout);
	}
	for (;;) {
		ssize_t r;
		ch_reserve(&in_buf, &in_cap, in_len + 65536);
		r = recv(ch_fd, in_buf + in_len, in_cap - in_len, 0);
		if (r > 0) {
			in_len += (size_t)r;
			continue;
		}
		if ((r < 0) && ((errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == EINTR) || (errno == ENOBUFS)))
			break;
		if (r < 0)
			printf("(%d) channel: read failed (%s)\n", rank, strerror(errno));
		serve_blocks();
		if (ch_fd >= 0)
			serve_close("the frontend went away");
		return;
	}
	serve_blocks();
}

void
ServeLoop(int port) {
	const char *v = getenv("PELCR_SERVE_SLEEP");
	int serve_sleep = (v != NULL) ? atoi(v) : 20; /* microseconds of pause when a rank has nothing to do */
	/* PELCR_SERVE_SPIN=us (default 2000 since 2026-12-30, 0 turns it off): after its last useful step a rank goes on
	   looking for messages without pausing for that long, then pauses as above (2026-12-29: on dd7 with hold, no
	   pause at all halves the time at 16 and 64 ranks, and a window of 2000 us is as good; it keeps the gain on the
	   short gaps of the critical path and does not hold the cores of a backend with nothing to do, which never
	   ends; PELCR_SERVE_SLEEP=0 never pauses) */
	double serve_spin = ((v = getenv("PELCR_SERVE_SPIN")) != NULL) ? ((atof(v) > 0.0) ? 1e-6 * atof(v) : 0.0) : 2e-3;
	double last_activity = 0.0;
	int spun = 0;             /* PELCR_LEAN: the window of PELCR_SERVE_SPIN is over (until the next useful step) */
	unsigned int idle_checks = 0;

	principal_rank = -1; /* the root of a term is in its frontend */
	if ((rank == CH_GATEWAY) && ((serve_sleep != 20) || (serve_spin != 2e-3)))
		printf("(%d) backend: a rank with nothing to do pauses %d us (PELCR_SERVE_SLEEP), %.0f us after its last useful "
		       "step (PELCR_SERVE_SPIN)\n", rank, serve_sleep, 1e6 * serve_spin);
	OpenFileInitStruct();
	CombustionSetup(); /* PELCR_AGG_*, PELCR_PLACE*: as in a plain run (they were not read in a backend) */
	if ((rank == CH_GATEWAY) && (getenv("PELCR_FRONTEND_SINK") != NULL))
		printf("(%d) PELCR_FRONTEND_SINK is ignored in a backend: each frontend asks for it\n", rank);
	if (rank == CH_GATEWAY)
		serve_listen(port);
	for (;;) {
		long long i0 = LOOPNOW(), ir, i1, i2, i3; /* PELCR_LOOPSTAT */
		if (rank == CH_GATEWAY)
			serve_poll();
		else if (!lean_on || ((serve_iterations & 63) == 0)) { /* PELCR_LEAN: every 64 iterations (combustion.c) */
			int flag = 0;
			MPI_Status st;
			MPI_Iprobe(CH_GATEWAY, CHANNEL_STATS_TAG, MPI_COMM_WORLD, &flag, &st);
			if (flag) {
				int ask;
				long c[SERVE_COUNTERS];
				MPI_Recv(&ask, 1, MPI_INT, CH_GATEWAY, CHANNEL_STATS_TAG, MPI_COMM_WORLD, &st);
				serve_counters(c);
				MPI_Send(c, SERVE_COUNTERS, MPI_LONG, CH_GATEWAY, CHANNEL_STATS_TAG, MPI_COMM_WORLD);
			}
		}
		{
			long before = processed_actions;
			double t0 = lean_on ? 0.0 : serve_clock(), t1;

			ir = LOOPNOW();
			FunReceiveMessages();
			i1 = LOOPNOW();
			/* PELCR_LEAN: the clock only if this iteration can do something, so the busy time of a rank leaves
			   out the receive that finds the actions (it is left out of no other figure) */
			if (lean_on && ((pending_actions > 0) || (local_pending > 0) || (hold_used > 0)))
				t0 = serve_clock();
			FunInteraction();
			if (loopstat_on)
				LoopStatMark();
			i2 = LOOPNOW();
			if ((hold_used > 0) && (pending_actions == 0) && (local_pending == 0)) {
				HoldFlush(); /* PELCR_HOLD: nothing else to do, the kept edges leave */
				/* and they leave now: until 2026-12-29 they waited in the buffers through the pause below,
				   and the ranks waiting for them with it (FunInteraction without actions only sends) */
				FunInteraction();
			}
			i3 = LOOPNOW();
			serve_iterations++;
			if (processed_actions != before) { /* a useful step: its end, and its time */
				serve_work_iterations++;
				t1 = serve_clock();
				serve_busy += t1 - ((t0 > 0.0) ? t0 : t1);
				serve_last_work = last_activity = t1;
				spun = 0;
			}
			sink_tick((pending_actions == 0) && (local_pending == 0)); /* the frontend sink */
			if (rank == CH_GATEWAY)
				ch_flush(0);
			if (loopstat_on)
				LoopStatIteration(processed_actions != before, i0, ir, i1, i2, i3, LoopNow());
		}
		/* PELCR_LEAN: the end of the spin window is looked for every 16 empty iterations, not at each one (at most
		   about 10 us later in a window of 2000), and once it is over the rank pauses until the next useful step */
		if (lean_on && (serve_spin > 0.0) && !spun && ((++idle_checks & 15) == 0)
		    && (pending_actions == 0) && (local_pending == 0) && (serve_clock() - last_activity > serve_spin))
			spun = 1;
		if ((pending_actions == 0) && (local_pending == 0) && (serve_sleep > 0)
		    && ((serve_spin <= 0.0) || (lean_on ? spun : (serve_clock() - last_activity > serve_spin)))) {
			long long ip = LOOPNOW();
			usleep(serve_sleep); /* nothing to do: do not burn the core (PELCR_SERVE_SLEEP, 0 = never) */
			if (loopstat_on)
				LoopStatPause(LoopNow() - ip);
		}
	}
}

/* ------------------------------------------------------------------------------------------- */
/* the frontend */

static void
frontend_connect(const char *address) {
	char host[256];
	const char *colon = strrchr(address, ':');
	struct addrinfo hints, *res, *p;

	if (colon == NULL) {
		fprintf(stderr, "PELCR frontend: the backend is host:port, not %s\n", address);
		exit(-1);
	}
	snprintf(host, sizeof(host), "%.*s", (int)(colon - address), address);
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host, colon + 1, &hints, &res) != 0) {
		fprintf(stderr, "PELCR frontend: unknown backend %s\n", address);
		exit(-1);
	}
	for (p = res; p != NULL; p = p->ai_next) {
		ch_fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
		if (ch_fd < 0)
			continue;
		if (connect(ch_fd, p->ai_addr, p->ai_addrlen) == 0)
			break;
		close(ch_fd);
		ch_fd = -1;
	}
	freeaddrinfo(res);
	if (ch_fd < 0) {
		fprintf(stderr, "PELCR frontend: no backend at %s\n", address);
		exit(-1);
	}
	ch_nonblocking(ch_fd);
}

static long backend_counters[SERVE_COUNTERS];
static int backend_counters_in = 0;
static int frontend_sink = 0;                                  /* PELCR_FRONTEND_SINK=count */
static long fsink_records = 0, fsink_plus = 0, fsink_minus = 0; /* CH_DEBTS of the term */
static int frontend_over = 0; /* the term is over: CH_TERM_END sent, its counters awaited */

/* the messages in the queue of the frontend: processed (they may push others, all local) */
static void
frontend_drain(void) {
	buf_flush();
	while (pending_actions > 0) {
		FunInteraction();
		buf_flush();
	}
}

/* one block from the backend */
static void
frontend_read_block(void) {
	static char *payload = NULL;
	static size_t payload_cap = 0;
	ch_header h;

	if (!ch_read_all(&h, sizeof(h))) {
		fprintf(stderr, "(%d) PELCR frontend: the backend closed the channel\n", rank);
		exit(-1);
	}
	ch_reserve(&payload, &payload_cap, (size_t)h.bytes + 1);
	if ((h.bytes > 0) && !ch_read_all(payload, (size_t)h.bytes)) {
		fprintf(stderr, "(%d) PELCR frontend: the backend closed the channel\n", rank);
		exit(-1);
	}
	if (h.type == CH_ACTIONS) {
		char *p = payload;
		int i;
		for (i = 0; i < h.count; i++) {
			struct messaggio m;
			p += MessageUnpack(&m, p);
			ch_records_in++;
			frontend_account(&m);
			PushIncomingMessage(0, &m);
			if (pending_actions >= CH_BLOCK_RECORDS)
				frontend_drain(); /* a big block (an old backend): the queue has a maximum */
		}
	} else if (h.type == CH_DEBTS) {
		/* the net debts of a batch of one rank (the frontend sink): the whole block before the balance
		   is looked at (frontend_term) */
		const ch_debt *r = (const ch_debt *)payload;
		int i;
		if (frontend_over) /* the balance was zero: no change may come after it (a fault of the protocol) */
			printf("(%d) PELCR frontend: %d changes of debts after the end of the term\n", rank, h.count);
		for (i = 0; i < h.count; i++) {
			debt_add(r[i].creator, r[i].key, r[i].side, r[i].delta);
			if (r[i].delta > 0)
				fsink_plus += r[i].delta;
			else
				fsink_minus -= r[i].delta;
		}
		fsink_records += h.count;
	} else if (h.type == CH_STATS) {
		memset(backend_counters, 0, sizeof(backend_counters));
		memcpy(backend_counters, payload,
		       ((size_t)h.bytes < sizeof(backend_counters)) ? (size_t)h.bytes : sizeof(backend_counters));
		backend_counters_in = 1;
	}
}

static double
now_seconds(void) {
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return (double)tv.tv_sec + 1e-6 * (double)tv.tv_usec;
}

/* the evaluation of the term just parsed (its actions are in the buffers) */
static void
frontend_term(void) {
	double t0 = now_seconds();
	long blocks = 0;

	ch_flush(1);
	for (;;) {
		frontend_drain();
		ch_flush(1);
		if (unbalanced == 0)
			break;
		frontend_read_block();
		blocks++;
	}
	ch_put_block(CH_TERM_END, 0, NULL, 0);
	ch_flush(1);
	backend_counters_in = 0;
	frontend_over = 1;
	while (!backend_counters_in)
		frontend_read_block();
	frontend_over = 0;

	printf("(%d) finished - collecting results\n", rank);
	printf("(%d) elapsed time        :  %.3f s\n", rank, now_seconds() - t0);
	printf("(%d) useful time         :  %.3f s (backend: from the first actions of the term to its last useful step; busy per "
	       "rank %.3f s on average, %.3f s at most)\n", rank, 1e-6 * backend_counters[26], 1e-6 * backend_counters[27],
	       1e-6 * backend_counters[28]);
	{
		char who[32];

		snprintf(who, sizeof(who), "(%d) backend", rank);
		LatencyPrint(who, backend_counters + 29);
	}
	if (backend_counters[29 + LATENCY_COUNTERS] > 0)
		printf("(%d) backend loop        :  %ld iterations per rank, %ld with actions; %.2f us per iteration over the useful time\n",
		       rank, backend_counters[29 + LATENCY_COUNTERS], backend_counters[30 + LATENCY_COUNTERS],
		       1e6 * 1e-6 * backend_counters[26] / backend_counters[29 + LATENCY_COUNTERS]);
	{
		char who[32];

		snprintf(who, sizeof(who), "(%d)", rank);
		LoopStatPrint(who, backend_counters + 31 + LATENCY_COUNTERS, size); /* PELCR_LOOPSTAT, if it was on */
	}
	printf("(%d) final nodes         :  %d\n", rank, graph_nodes);
	printf("(%d) cold nodes          :  %ld\n", rank, cold_nodes);
	printf("(%d) edge compositions   :  %ld (backend)\n", rank, backend_counters[0]);
	printf("(%d) ADDREV compositions :  %ld (backend)\n", rank, backend_counters[6]);
	printf("(%d) fires               :  %ld (backend)\n", rank, backend_counters[1]);
	printf("(%d) trivial             :  %ld optimized (backend)\n", rank, backend_counters[2]);
	printf("(%d) family reductions   :  %ld (backend)\n", rank, backend_counters[3]);
	printf("(%d) hot nodes left      :  %ld (backend)\n", rank, backend_counters[4]);
	printf("(%d) term composition breakdown: ordinary %ld, ADDREV %ld, one-optimizations %ld, failed %ld\n", rank,
	       backend_counters[0], backend_counters[6], backend_counters[2], backend_counters[7]);
	printf("(%d) channel             :  %ld records sent, %ld received in %ld blocks\n", rank, ch_records_out,
	       ch_records_in, blocks);
	printf("(%d) debts of EOT        :  %ld initial, %ld from created nodes, %ld moved here by one, %ld EOT "
	       "received\n",
	       rank, debt_initial, debt_created, debt_moved, debt_eot);
	printf("(%d) ADDREV of the term  :  %ld sent, %ld forwarded, %ld missed (unary known only by a later EOT), %ld "
	       "too long; EOT %ld alone, %ld with an edge (backend)\n",
	       rank, backend_counters[20], backend_counters[21], backend_counters[22], backend_counters[23],
	       backend_counters[24], backend_counters[25]);
	if (frontend_sink) {
		/* the cold edges counted and dropped by the ranks: added to those of the frontend (ColdSinkClose) */
		printf("(%d) frontend sink       :  %ld edges, %ld EOT, %ld other messages dropped by the backend (%ld bytes "
		       "of records not sent)\n",
		       rank, backend_counters[8], backend_counters[9], backend_counters[10], backend_counters[11]);
		printf("(%d) frontend sink debts :  backend +%ld created, -%ld moved, -%ld EOT; %ld net changes to the "
		       "gateway in %ld batches; received %ld net changes in %ld blocks (+%ld -%ld)\n",
		       rank, backend_counters[12], backend_counters[13], backend_counters[14], backend_counters[15],
		       backend_counters[16], fsink_records, backend_counters[19], fsink_plus, fsink_minus);
		ColdSinkAdd(backend_counters[8], backend_counters[17], backend_counters[9]);
	}
	fflush(stdout);
	read_back(principal);
	debts_reset();
	ch_records_in = ch_records_out = 0;
	fsink_records = fsink_plus = fsink_minus = 0;
}

void
FrontendMain(const char *address) {
	int parse_status = 0;
	ch_header h;

	frontend_connect(address);
	{
		long r = 0;
		if (!ch_read_all(&h, sizeof(h)) || (h.type != CH_HELLO) || (h.bytes != (long)sizeof(r))
		    || !ch_read_all(&r, sizeof(r))) {
			fprintf(stderr, "PELCR frontend: %s is not a PELCR backend (of this version)\n", address);
			exit(-1);
		}
		size = h.count;
		rank = (int)r; /* the rank of this channel (h/channel.h) */
	}
	if (ChannelFrontendSink()) {
		/* the frontend sink: asked before the first term; the nodes of this frontend are in the sinking range */
		ch_put_block(CH_SINK, 0, NULL, 0);
		ch_flush(1);
		rank += CH_SLOTS;
		frontend_sink = 1;
	}
	principal_rank = rank;
	printf("(%d) frontend of a backend of %d ranks at %s%s\n", rank, size, address,
	       frontend_sink ? ": the ranks count and drop the cold edges (PELCR_FRONTEND_SINK=count)" : "");
	fflush(stdout);

	while (parse_status != MAXNUMCOST + 1) {
		OpenFileInitStruct();
		principal = NULL;
		printf("(%d) PELCR 10.0> ", rank);
		fflush(stdout);
		parse_status = yyparse();
		if (parse_status != MAXNUMCOST + 1)
			frontend_term();
	}
	ch_put_block(CH_BYE, 0, NULL, 0);
	ch_flush(1);
	close(ch_fd);
	ch_fd = -1;
}
