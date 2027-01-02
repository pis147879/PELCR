/* Processor of the workload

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

#include <math.h>
#include <stddef.h>
#include <unistd.h>
#ifdef SOLARIS
#include <sys/systeminfo.h>
#endif
#include <sys/times.h>
#include <sys/types.h>
#ifdef MPE_GRAPH
#include <mpe.h>
#endif
#include "var.h"
#include <ctype.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
/* Aggregation of the messages toward the other ranks (2026-12-19). The timeouts of the buffers are
   advanced and checked every agg_scan actions (PELCR_AGG_SCAN, default 16) instead of at every action:
   the check walks all the destinations, so it cost O(ranks) per action; PELCR_AGG_SCAN=1 is the old
   behaviour. Experimental, off by default: PELCR_AGG_FLUSH=0 sends a buffer at the end of a batch only
   if no local work is left; PELCR_AGG_TICK sets the initial timeout (TICK), PELCR_AGG_TICK_PER_RANK=1
   multiplies it by the number of the other ranks. */
static int agg_scan = 16, agg_flush = 1, agg_count = 0;
/* PELCR_LATENCY=1 (2026-12-29, off by default): every message carries the times of day when it was made
   (PushMessage), entered an outgoing buffer (push_now) and left (MPI_Bsend); the process that receives it notes
   the arrival and, when it processes it, adds four stretches: kept by PELCR_HOLD, in the buffer, travelling
   (MPI and the receiver not looking), waiting in the queue.  Separately for EOTADD, which carries the critical
   chain (78 % of its crossings, dd5 with hold), and for the other messages from other ranks; for the messages
   to the process itself the whole wait.  Microseconds of the time of day: the ranks of one machine share it. */
int latency_on = 0;
static double lat_sum[2][4], lat_local_sum = 0.0;
static long lat_n[2], lat_local_n = 0;

unsigned int
LatencyNow(void) {
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (unsigned int)((unsigned long long)tv.tv_sec * 1000000ULL + (unsigned long long)tv.tv_usec);
}

void
LatencySent(char *packet, int records) {
	unsigned int now = LatencyNow();
	char *p = packet + sizeof(int); /* the count of the packet, then the records (MessagePack) */
	int k, len;

	for (k = 0; k < records; k++) {
		memcpy(&len, p, sizeof(int));
		memcpy(p + sizeof(int) + offsetof(struct messaggio, lat_sent), &now, sizeof(now));
		p += len;
	}
}

/* a stretch in microseconds, or -1 if it is not one (a message made without PushMessage, as the stream of a
   term injected at the start) */
static int
lat_stretch(unsigned int from, unsigned int to) {
	int d = (int)(to - from);

	return ((d >= 0) && (d < 600000000)) ? d : -1;
}

static void
LatencyProcessed(const struct messaggio *m) {
	unsigned int now = LatencyNow();

	if (m->sender == rank) {
		int d = lat_stretch(m->lat_made, now);

		if (d >= 0) {
			lat_local_sum += d;
			lat_local_n++;
		}
	} else {
		int c = (m->tpy == EOTADD_TAG), d[4], j;

		d[0] = lat_stretch(m->lat_made, m->lat_out);
		d[1] = lat_stretch(m->lat_out, m->lat_sent);
		d[2] = lat_stretch(m->lat_sent, m->lat_recv);
		d[3] = lat_stretch(m->lat_recv, now);
		if ((d[0] < 0) || (d[1] < 0) || (d[2] < 0) || (d[3] < 0))
			return;
		for (j = 0; j < 4; j++)
			lat_sum[c][j] += d[j];
		lat_n[c]++;
	}
}

void
LatencyCounters(long *c) {
	int k, j;

	for (k = 0; k < 2; k++) {
		c[5 * k] = lat_n[k];
		for (j = 0; j < 4; j++)
			c[5 * k + 1 + j] = (long)lat_sum[k][j];
		lat_n[k] = 0;
		for (j = 0; j < 4; j++)
			lat_sum[k][j] = 0.0;
	}
	c[10] = lat_local_n;
	c[11] = (long)lat_local_sum;
	lat_local_n = 0;
	lat_local_sum = 0.0;
}

void
LatencyPrint(const char *who, const long *c) {
	int k;
	const char *name[2] = {"other", "EOTADD"};

	for (k = 1; k >= 0; k--)
		if (c[5 * k] > 0)
			printf("%s latency %-7s:  %ld messages from other ranks, mean us: kept %.1f, buffer %.1f, travel %.1f, "
			       "queue %.1f\n", who, name[k], c[5 * k], (double)c[5 * k + 1] / c[5 * k], (double)c[5 * k + 2] / c[5 * k],
			       (double)c[5 * k + 3] / c[5 * k], (double)c[5 * k + 4] / c[5 * k]);
	if (c[10] > 0)
		printf("%s latency local  :  %ld messages to the process itself, mean wait %.1f us\n", who, c[10],
		       (double)c[11] / c[10]);
}

/* PELCR_BATCH (default CHECKTICKS, 1000): the actions processed by one call of FunInteraction before the process
   looks again for messages (2026-12-29: with hold the ready actions are a few hundred, and a message waits for
   the batch of the process that receives it). */
static int check_ticks = CHECKTICKS;

/* PELCR_LOOPSTAT=1 (2027-01-02, off by default): where the time of the loop goes, to explain the ~20 us of a hop
   of the critical chain when MPI alone takes 1-2 us (make bench-mpi on 256 ranks, agents/MEMORY.md).  For each
   iteration of the loop (ServeLoop in a backend, ComputeResult in a plain run): its time, split into receiving
   (FunReceiveMessages), processing the actions (the loop of FunInteraction, the sends by timeout included),
   sending the buffers at the end of the batch, hold (HoldFlush and its sends) and the rest; the iterations with
   and without actions, with a histogram of their duration; the pauses; the packets received and sent, why they
   left (full, timeout, end of the batch) and how long their first record waited in the buffer; the batches.
   Each iteration reads the clock about six times (about 20 ns each): the loop is measured a little slower. */
int loopstat_on = 0;
static long ls[LOOPSTAT_COUNTERS];
/* PELCR_LEAN=1 (2027-01-02, off by default): a lighter empty iteration, with the same order of the messages: at
   the end of FunInteraction only the buffers that are not empty are visited (outdirty), and in a backend the ranks
   other than the gateway look for the request of the counters of a term every 64 iterations (ServeLoop) */
static long long ls_first[MAXNPROCESS];
static long long ls_batch_act = 0, ls_batch_flush = 0; /* the calls of FunInteraction since the last mark */
static long long ls_main_act = 0, ls_main_flush = 0;   /* the first FunInteraction of the iteration */
/* indices in ls[] (and in the counters of a term) */
enum {
	LS_WORK_IT, LS_IDLE_IT, LS_WORK_NS, LS_IDLE_NS, LS_RECV_NS, LS_ACT_NS, LS_FLUSH_NS, LS_HOLD_NS, LS_REST_NS,
	LS_PAUSES, LS_PAUSE_NS, LS_TESTS, LS_PACKETS_IN, LS_ACTIONS_IN, LS_SENT_FULL, LS_SENT_TIMEOUT, LS_SENT_BATCH,
	LS_RECORDS_OUT, LS_AGE_NS, LS_AGE_MAX, LS_BATCHES, LS_BATCH_ACTIONS, LS_BATCH_MAX, LS_IDLE_HIST,
	LS_WORK_HIST = LS_IDLE_HIST + 8, LS_BSEND_NS = LS_WORK_HIST + 8
};

long long
LoopNow(void) {
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

void
LoopStatSetup(void) {
	const char *v = getenv("PELCR_LOOPSTAT");

	loopstat_on = (v != NULL) && (atoi(v) != 0);
	if (loopstat_on && rank == 0)
		printf("(0) PELCR_LOOPSTAT: the time of the loop is measured\n");
}

/* the first record of a packet toward dest enters its buffer */
void
LoopStatFirst(int dest) {
	ls_first[dest] = LoopNow();
}

/* a packet leaves: cause 0 full, 1 timeout, 2 end of the batch */
void
LoopStatPacket(int cause, int dest, int records, long long bsend_ns) {
	long long age = LoopNow() - ls_first[dest];

	ls[(cause == 0) ? LS_SENT_FULL : (cause == 1) ? LS_SENT_TIMEOUT : LS_SENT_BATCH]++;
	ls[LS_RECORDS_OUT] += records;
	ls[LS_AGE_NS] += age;
	if (age > ls[LS_AGE_MAX])
		ls[LS_AGE_MAX] = age;
	ls[LS_BSEND_NS] += bsend_ns;
}

static int
ls_bucket(long long ns, long long first) {
	int b = 0;

	while (b < 7 && ns >= first) {
		first *= 2;
		b++;
	}
	return b;
}

/* after the first FunInteraction of an iteration: its time is that of the actions and of the sends at the end;
   a later call (ServeLoop, after HoldFlush) counts as hold */
void
LoopStatMark(void) {
	ls_main_act = ls_batch_act;
	ls_main_flush = ls_batch_flush;
	ls_batch_act = ls_batch_flush = 0;
}

/* an iteration of the loop: t0 its start, t_recv0 and t_recv the start and end of receiving, then the ends of
   the first FunInteraction, of hold and of the rest */
void
LoopStatIteration(int work, long long t0, long long t_recv0, long long t_recv, long long t_act, long long t_hold,
                  long long t_end) {
	long long d = t_end - t0;

	if (work) {
		ls[LS_WORK_IT]++;
		ls[LS_WORK_NS] += d;
		ls[LS_WORK_HIST + ls_bucket(d, 1000)]++; /* <1, <2, ... <64, >=64 us */
	} else {
		ls[LS_IDLE_IT]++;
		ls[LS_IDLE_NS] += d;
		ls[LS_IDLE_HIST + ls_bucket(d, 250)]++; /* <0.25, <0.5, ... <16, >=16 us */
	}
	ls[LS_RECV_NS] += t_recv - t_recv0;
	ls[LS_ACT_NS] += ls_main_act;
	ls[LS_FLUSH_NS] += ls_main_flush;
	ls[LS_REST_NS] += (t_recv0 - t0) + (t_act - t_recv) - ls_main_act - ls_main_flush; /* the rest of FunInteraction */
	ls[LS_HOLD_NS] += t_hold - t_act;
	ls[LS_REST_NS] += t_end - t_hold;
	ls_main_act = ls_main_flush = ls_batch_act = ls_batch_flush = 0;
}

void
LoopStatPause(long long ns) {
	ls[LS_PAUSES]++;
	ls[LS_PAUSE_NS] += ns;
}

static void
ls_batch(int actions, long long act_ns, long long flush_ns) {
	if (actions > 0) {
		ls[LS_BATCHES]++;
		ls[LS_BATCH_ACTIONS] += actions;
		if (actions > ls[LS_BATCH_MAX])
			ls[LS_BATCH_MAX] = actions;
	}
	ls_batch_act += act_ns;
	ls_batch_flush += flush_ns;
}

/* the counters of this rank, then zero */
void
LoopStatCounters(long *c) {
	memcpy(c, ls, sizeof(ls));
	memset(ls, 0, sizeof(ls));
}

/* the counters of another rank summed into total (the largest for the maxima) */
void
LoopStatMerge(long *total, const long *c) {
	int k;

	for (k = 0; k < LOOPSTAT_COUNTERS; k++)
		if (k == LS_AGE_MAX || k == LS_BATCH_MAX)
			total[k] = (c[k] > total[k]) ? c[k] : total[k];
		else
			total[k] += c[k];
}

/* ranks: how many ranks the counters are summed over (the times are printed per rank) */
void
LoopStatPrint(const char *who, const long *c, long ranks) {
	double r = (ranks > 0) ? (double)ranks : 1.0;
	long packets_out = c[LS_SENT_FULL] + c[LS_SENT_TIMEOUT] + c[LS_SENT_BATCH];
	int k;

	if (c[LS_WORK_IT] + c[LS_IDLE_IT] == 0)
		return;
	printf("%s loop (PELCR_LOOPSTAT):  per rank %.0f iterations with actions (%.2f us each), %.0f without (%.3f us "
	       "each); %.0f pauses, %.3f s\n", who, c[LS_WORK_IT] / r,
	       c[LS_WORK_IT] ? 1e-3 * c[LS_WORK_NS] / c[LS_WORK_IT] : 0.0, c[LS_IDLE_IT] / r,
	       c[LS_IDLE_IT] ? 1e-3 * c[LS_IDLE_NS] / c[LS_IDLE_IT] : 0.0, c[LS_PAUSES] / r, 1e-9 * c[LS_PAUSE_NS] / r);
	printf("%s loop time per rank:  receiving %.3f s, actions %.3f s, sends at the end of a batch %.3f s, hold "
	       "%.3f s, rest %.3f s; MPI_Bsend %.3f s of them\n", who, 1e-9 * c[LS_RECV_NS] / r, 1e-9 * c[LS_ACT_NS] / r,
	       1e-9 * c[LS_FLUSH_NS] / r, 1e-9 * c[LS_HOLD_NS] / r, 1e-9 * c[LS_REST_NS] / r, 1e-9 * c[LS_BSEND_NS] / r);
	printf("%s loop receive       :  %ld tests, %ld packets, %ld actions (%.2f per packet)\n", who, c[LS_TESTS],
	       c[LS_PACKETS_IN], c[LS_ACTIONS_IN], c[LS_PACKETS_IN] ? (double)c[LS_ACTIONS_IN] / c[LS_PACKETS_IN] : 0.0);
	printf("%s loop send          :  %ld packets full, %ld by timeout, %ld at the end of a batch; %.2f records per "
	       "packet; the first record waited %.2f us on average, %.1f us at most\n", who, c[LS_SENT_FULL],
	       c[LS_SENT_TIMEOUT], c[LS_SENT_BATCH], packets_out ? (double)c[LS_RECORDS_OUT] / packets_out : 0.0,
	       packets_out ? 1e-3 * c[LS_AGE_NS] / packets_out : 0.0, 1e-3 * c[LS_AGE_MAX]);
	printf("%s loop batches       :  %ld, %.2f actions on average, %ld at most\n", who, c[LS_BATCHES],
	       c[LS_BATCHES] ? (double)c[LS_BATCH_ACTIONS] / c[LS_BATCHES] : 0.0, c[LS_BATCH_MAX]);
	printf("%s loop idle iterations (us, <0.25 <0.5 <1 <2 <4 <8 <16 more):", who);
	for (k = 0; k < 8; k++)
		printf(" %ld", c[LS_IDLE_HIST + k]);
	printf("\n%s loop work iterations (us, <1 <2 <4 <8 <16 <32 <64 more):", who);
	for (k = 0; k < 8; k++)
		printf(" %ld", c[LS_WORK_HIST + k]);
	printf("\n");
}

/* PELCR_RECV_POST=k (2027-01-02, off by default): the packets are received by k receives posted in advance
   (persistent, from any source), tested in the order in which they were posted, instead of MPI_Improbe +
   MPI_Mrecv.  A probed message has already arrived with no receive posted: MPI keeps it among the unexpected
   ones and copies it twice (make bench-mpi on 256 ranks: 0.94 us instead of 0.29 on the same socket).  The
   order between two ranks does not change: the messages of one sender match the posted receives in the order
   they were sent, and the receives are tested and posted again in a ring. */
static int recv_post = -1;
static MPI_Request *recv_req = NULL;
static char **recv_buf = NULL;
static int recv_head = 0;

static void
RecvPostSetup(void) {
	const char *v = getenv("PELCR_RECV_POST");
	int k;

	recv_post = (v != NULL && atoi(v) > 0 && size > 1) ? atoi(v) : 0;
	if (recv_post == 0)
		return;
	recv_req = (MPI_Request *)malloc((size_t)recv_post * sizeof(MPI_Request));
	recv_buf = (char **)malloc((size_t)recv_post * sizeof(char *));
	if (recv_req == NULL || recv_buf == NULL) {
		fprintf(stderr, "(%d) PELCR_RECV_POST: no memory\n", rank);
		exit(-1);
	}
	for (k = 0; k < recv_post; k++) {
		recv_buf[k] = (char *)malloc(MESSAGE_BUFFER);
		if (recv_buf[k] == NULL) {
			fprintf(stderr, "(%d) PELCR_RECV_POST: no memory\n", rank);
			exit(-1);
		}
		MPI_Recv_init(recv_buf[k], MESSAGE_BUFFER, MPI_CHAR, MPI_ANY_SOURCE, DATA_TAG, MPI_COMM_WORLD, &recv_req[k]);
		MPI_Start(&recv_req[k]);
	}
	recv_head = 0;
	if (rank == 0)
		printf("(0) packets received by %d receives posted in advance (PELCR_RECV_POST)\n", recv_post);
}

/* the receives posted in advance are cancelled (before MPI_Finalize) */
void
RecvPostClose(void) {
	int k;

	for (k = 0; k < recv_post; k++) {
		MPI_Cancel(&recv_req[k]);
		MPI_Wait(&recv_req[k], MPI_STATUS_IGNORE);
		MPI_Request_free(&recv_req[k]);
		free(recv_buf[k]);
	}
	if (recv_post > 0) {
		free(recv_req);
		free(recv_buf);
		recv_req = NULL;
		recv_buf = NULL;
	}
	recv_post = 0;
}

#define DIE_NOTICE_ACTIVE 0
#define DIE_NOTICE_IDLE 1
#define DIE_NOTICE_FINAL 2
#define DIE_NOTICE_STOP 3 /* -fires reached on some process: all of them stop (StopComputation) */

static int die_idle_notice_sent = 0;
/* The termination protocol seen by this process (PrintResult): the notices sent and received, the time spent
   sending them (MPI_Send) and in PollDieMessages, the passages from work to idle (IdleClock).  PELCR_DIE_HOLDOFF
   (microseconds, 0 = off, experimental): a process other than 0 sends the notice that it is idle only after
   being idle that long without interruption.  It only delays the recognition of the end: rank 0 still ends
   when every process has said it is idle and the counters of every channel agree.  (2026-12-28: dd7 with
   hold on iulia stays busy about 63 s per rank at 16, 64 and 256 ranks, whatever the number of ranks.) */
static long die_sent_idle = 0, die_sent_active = 0, die_sent_other = 0, die_received = 0, idle_periods = 0;
static double die_send_time = 0.0, die_poll_time = 0.0, die_holdoff = 0.0, die_idle_since = -1.0;
/* PELCR_DIE_POLL=k (default 1, experimental): while it has work a process looks for termination notices
   (MPI_Iprobe) only every k iterations of ComputeResult, always when it is drained.  Every MPI call drives the
   progress of all the channels; the notices only matter for the end and for -fires, which come k iterations
   later at most. */
static long die_poll_every = 1, die_poll_count = 0;
/* Per rank, the cost of the term without its end (Marco, 2026-12-28): the computation time of a plain run ends
   for every rank at the final notice of rank 0, after the termination protocol.  work_end is the last time the
   rank was drained after some work (no action pending, nothing left to send, the kept edges sent), from the
   start of the computation, with the time spent until then in the termination protocol and in receiving and
   sending (WorkEndClock); and the iterations of ComputeResult, with and without actions. */
static double mpi_recv_time = 0.0, mpi_send_time = 0.0, work_end = 0.0, work_end_protocol = 0.0, work_end_mpi = 0.0;
static long loop_iterations = 0, work_iterations = 0;
static int work_drained = 1;
static int die_stop = 0; /* stopped by -fires: the queued messages are dropped, the channels drained */
static int die_idle_rank[MAXNPROCESS];
static int die_max_pending_load = 0;
static long pending_buffer_slots_hwm = 0;
static long pending_buffer_max_slots_hwm = 0;
static long pending_buffer_capacity_hwm = 0;
static int die_sendbuf[2 + 2 * MAXNPROCESS];
static int die_recvbuf[2 + 2 * MAXNPROCESS];
static int die_last_out_counter[MAXNPROCESS];
static int die_last_in_counter[MAXNPROCESS];

static int
StatsLogsDisabled(void) {
	const char *value;

	value = getenv("PELCR_DISABLE_STATS_LOGS");
	return value != NULL && value[0] != '\0' && strcmp(value, "0") != 0;
}

static long
EnvLongValue(const char *name, long fallback, long min_value, long max_value) {
	const char *value;
	char *end;
	long parsed;

	value = getenv(name);
	parsed = fallback;
	if (value != NULL && value[0] != '\0') {
		long env_value = strtol(value, &end, 10);
		if (end != value)
			parsed = env_value;
	}
	if (parsed < min_value)
		parsed = min_value;
	if (parsed > max_value)
		parsed = max_value;
	return parsed;
}

static unsigned long long
MachineRamBytes(void) {
#if defined(_SC_PHYS_PAGES) && defined(_SC_PAGESIZE)
	long pages;
	long page_size;

	pages = sysconf(_SC_PHYS_PAGES);
	page_size = sysconf(_SC_PAGESIZE);
	if ((pages <= 0) || (page_size <= 0))
		return 0;
	return (unsigned long long)pages * (unsigned long long)page_size;
#else
	return 0;
#endif
}

static int
ClampPendingCapacity(long value) {
	if (value < 2)
		value = 2;
	if (value > INT_MAX)
		value = INT_MAX;
	return (int)value;
}

static int
PendingBufferCount(const struct mbuffer *l) {
	int count;

	if ((l == NULL) || (l->capacity <= 0))
		return 0;

	count = l->last - l->first;
	if (count < 0)
		count += l->capacity;
	return count;
}

static long
PendingBufferTotalCapacity(void) {
	int h;
	long total = 0;

	for (h = 0; h < MINPRIORITY; h++)
		total += incoming[h].capacity;
	return total;
}

static long
PendingBufferTotalMaxCapacity(void) {
	int h;
	long total = 0;

	for (h = 0; h < MINPRIORITY; h++)
		total += incoming[h].max_capacity;
	return total;
}

static long
PendingBufferTotalGrowCount(void) {
	int h;
	long total = 0;

	for (h = 0; h < MINPRIORITY; h++)
		total += incoming[h].grow_count;
	return total;
}

static long
PendingBufferTotalShrinkCount(void) {
	int h;
	long total = 0;

	for (h = 0; h < MINPRIORITY; h++)
		total += incoming[h].shrink_count;
	return total;
}

static void
RecordPendingBufferCapacity(void) {
	long capacity = PendingBufferTotalCapacity();

	if (capacity > pending_buffer_capacity_hwm)
		pending_buffer_capacity_hwm = capacity;
}

static void
ResizePendingBuffer(struct mbuffer *l, int new_capacity) {
	struct messaggio *new_stack;
	int count;
	int i;

	count = PendingBufferCount(l);
	if (new_capacity <= count)
		new_capacity = count + 1;
	if (new_capacity < l->min_capacity)
		new_capacity = l->min_capacity;
	if (new_capacity > l->max_capacity)
		new_capacity = l->max_capacity;
	if (new_capacity <= count) {
		printf("Pending buffer cannot resize: count=%d requested=%d max=%d\n", count, new_capacity, l->max_capacity);
		exit(-1);
	}

	new_stack = (struct messaggio *)malloc((size_t)new_capacity * sizeof(struct messaggio));
	if (new_stack == NULL) {
		printf("Pending buffer allocation failed: capacity=%d message_size=%lu\n", new_capacity, (unsigned long)sizeof(struct messaggio));
		exit(-1);
	}

	for (i = 0; i < count; i++)
		memcpy(&new_stack[i], &l->stack[(l->first + i) % l->capacity], sizeof(struct messaggio));

	free(l->stack);
	l->stack = new_stack;
	l->capacity = new_capacity;
	l->first = 0;
	l->last = count;
	if (l->capacity > l->capacity_hwm)
		l->capacity_hwm = l->capacity;
	RecordPendingBufferCapacity();
}

static void
GrowPendingBuffer(struct mbuffer *l) {
	int count;
	int new_capacity;

	count = PendingBufferCount(l);
	if (count < l->capacity - 1)
		return;
	if (l->capacity >= l->max_capacity) {
		printf("Exceeded size of incoming buffer: count=%d capacity=%d max=%d\n", count, l->capacity, l->max_capacity);
		exit(-1);
	}

	new_capacity = l->capacity * 2;
	if (new_capacity < l->capacity)
		new_capacity = l->max_capacity;
	if (new_capacity > l->max_capacity)
		new_capacity = l->max_capacity;

	ResizePendingBuffer(l, new_capacity);
	l->grow_count++;
	l->shrink_countdown = PELCR_PENDING_SHRINK_GRACE;
}

static void
MaybeShrinkPendingBuffer(struct mbuffer *l) {
	int count;
	int new_capacity;

	if ((l == NULL) || (l->stack == NULL) || (l->capacity <= l->min_capacity))
		return;

	count = PendingBufferCount(l);
	if (count >= (l->capacity / 8)) {
		l->shrink_countdown = PELCR_PENDING_SHRINK_GRACE;
		return;
	}

	if (l->shrink_countdown > 0) {
		l->shrink_countdown--;
		return;
	}

	new_capacity = l->capacity / 2;
	if (new_capacity < l->min_capacity)
		new_capacity = l->min_capacity;
	if (new_capacity <= count)
		new_capacity = count + 1;
	if (new_capacity >= l->capacity)
		return;

	ResizePendingBuffer(l, new_capacity);
	l->shrink_count++;
	l->shrink_countdown = PELCR_PENDING_SHRINK_GRACE;
}

static void
MaybeShrinkPendingBuffers(void) {
	int h;

	for (h = 0; h < MINPRIORITY; h++)
		MaybeShrinkPendingBuffer(&incoming[h]);
}

void
InitPendingBuffers(void) {
	int h;
	int hard_max;
	int min_capacity;
	int initial_capacity;
	int ram_percent;
	unsigned long long ram_bytes;
	unsigned long long budget_bytes;
	unsigned long long per_buffer_budget;
	long ram_capacity;

	hard_max = ClampPendingCapacity(EnvLongValue("PELCR_PENDING_MAX", MAXPENDING, 2, INT_MAX));
	min_capacity = ClampPendingCapacity(EnvLongValue("PELCR_PENDING_MIN", PELCR_PENDING_MIN_CAPACITY, 2, hard_max));
	ram_percent = (int)EnvLongValue("PELCR_PENDING_RAM_PERCENT", PELCR_PENDING_RAM_PERCENT, 0, 100);

	ram_bytes = MachineRamBytes();
	if ((ram_bytes > 0) && (ram_percent > 0) && (size > 0)) {
		budget_bytes = (ram_bytes / 100ULL) * (unsigned long long)ram_percent;
		per_buffer_budget = budget_bytes / (unsigned long long)size / (unsigned long long)MINPRIORITY;
		ram_capacity = (long)(per_buffer_budget / (unsigned long long)sizeof(struct messaggio));
		if (ram_capacity < min_capacity)
			ram_capacity = min_capacity;
		if (ram_capacity < hard_max)
			hard_max = ClampPendingCapacity(ram_capacity);
	}

	initial_capacity = ClampPendingCapacity(EnvLongValue("PELCR_PENDING_INITIAL", PELCR_PENDING_INITIAL_CAPACITY, min_capacity, hard_max));
	if (initial_capacity < min_capacity)
		initial_capacity = min_capacity;
	if (initial_capacity > hard_max)
		initial_capacity = hard_max;

	for (h = 0; h < MINPRIORITY; h++) {
		incoming[h].first = 0;
		incoming[h].last = 0;
		incoming[h].capacity = initial_capacity;
		incoming[h].min_capacity = min_capacity;
		incoming[h].max_capacity = hard_max;
		incoming[h].capacity_hwm = initial_capacity;
		incoming[h].shrink_countdown = PELCR_PENDING_SHRINK_GRACE;
		incoming[h].grow_count = 0;
		incoming[h].shrink_count = 0;
		incoming[h].stack = (struct messaggio *)malloc((size_t)initial_capacity * sizeof(struct messaggio));
		if (incoming[h].stack == NULL) {
			printf("Pending buffer allocation failed: capacity=%d message_size=%lu\n", initial_capacity, (unsigned long)sizeof(struct messaggio));
			exit(-1);
		}
	}
	RecordPendingBufferCapacity();

	if (rank == 0) {
		printf("Pending buffer: initial=%d min=%d max=%d hard_max=%d ram_percent=%d message_size=%lu\n",
		       initial_capacity, min_capacity, hard_max, MAXPENDING, ram_percent, (unsigned long)sizeof(struct messaggio));
	}
}

/* the allocated weights of the messages left in a queue (h/message.h) */
static void
FreeQueuedWeights(struct mbuffer *l) {
	int i;

	if (l->stack == NULL)
		return;
	for (i = l->first; i != l->last; i = (i + 1) % l->capacity)
		MessageFreeWeight(&l->stack[i]);
}

void
ResetPendingBuffers(void) {
	int h;

	for (h = 0; h < MINPRIORITY; h++) {
		FreeQueuedWeights(&incoming[h]);
		incoming[h].first = 0;
		incoming[h].last = 0;
		if ((incoming[h].stack != NULL) && (incoming[h].capacity > incoming[h].min_capacity)) {
			ResizePendingBuffer(&incoming[h], incoming[h].min_capacity);
			incoming[h].shrink_count++;
		}
		incoming[h].shrink_countdown = PELCR_PENDING_SHRINK_GRACE;
	}
}

void
FreePendingBuffers(void) {
	int h;

	for (h = 0; h < MINPRIORITY; h++) {
		FreeQueuedWeights(&incoming[h]);
		free(incoming[h].stack);
		incoming[h].stack = NULL;
		incoming[h].capacity = 0;
		incoming[h].first = 0;
		incoming[h].last = 0;
	}
}

static void
ResetDieProtocol() {
	int h;

	const char *v = getenv("PELCR_DIE_HOLDOFF");

	die_idle_notice_sent = 0;
	die_stop = 0;
	die_max_pending_load = 0;
	die_holdoff = (v != NULL && atof(v) > 0.0) ? atof(v) * 1e-6 : 0.0;
	die_idle_since = -1.0;
	v = getenv("PELCR_DIE_POLL");
	die_poll_every = (v != NULL && atol(v) > 1) ? atol(v) : 1;
	die_poll_count = 0;
	if ((rank == 0) && (die_poll_every > 1))
		printf("(0) termination: notices looked for every %ld iterations while working (PELCR_DIE_POLL)\n", die_poll_every);
	if ((rank == 0) && (die_holdoff > 0.0))
		printf("(0) termination: a process says it is idle after %.0f us of idleness (PELCR_DIE_HOLDOFF)\n", die_holdoff * 1e6);
	for (h = 0; h < MAXNPROCESS; h++)
		die_idle_rank[h] = 0;
	for (h = 0; h < MAXNPROCESS; h++) {
		die_last_out_counter[h] = -1;
		die_last_in_counter[h] = -1;
	}
}

static int
OutgoingPendingCount() {
	int h;
	int count = local_pending + (int)hold_used; /* the edges kept by PELCR_HOLD are pending work */

	for (h = 0; h < size; h++)
		count += outcontrol[h];

	return count;
}

static int
IncomingPendingCount() {
	int h;
	int count = 0;

#if MINPRIORITY > 1
	for (h = 0; h < MINPRIORITY; h++)
		count += BDumpS(&incoming[h]);
#else
	(void)h;
	count = BDumpS(&incoming[0]);
#endif

	return count;
}

static void
IncomingPendingStats(long *total_slots, long *max_slots) {
	int h;

	*total_slots = 0;
	*max_slots = 0;
	for (h = 0; h < MINPRIORITY; h++) {
		long slots = BDumpS(&incoming[h]);

		*total_slots += slots;
		if (slots > *max_slots)
			*max_slots = slots;
	}
}

void
ResetPendingBufferStats(void) {
	pending_buffer_slots_hwm = 0;
	pending_buffer_max_slots_hwm = 0;
	pending_buffer_capacity_hwm = PendingBufferTotalCapacity();
}

void
RecordPendingBufferLoad(void) {
	long total_slots;
	long max_slots;

	IncomingPendingStats(&total_slots, &max_slots);
	if (total_slots > pending_buffer_slots_hwm)
		pending_buffer_slots_hwm = total_slots;
	if (max_slots > pending_buffer_max_slots_hwm)
		pending_buffer_max_slots_hwm = max_slots;
	RecordPendingBufferCapacity();
}

static int
CurrentPendingLoad() {
	return pending_actions + IncomingPendingCount() + OutgoingPendingCount();
}

static void
UpdateDiePendingLoad() {
	int load = CurrentPendingLoad();

	if (load > die_max_pending_load)
		die_max_pending_load = load;
}

static int
DieProtocolIsArmed() {
	return die_max_pending_load >= DRAIN_LOAD_THRESHOLD;
}

static int
LocalWorkIsDrained() {
	return CurrentPendingLoad() == 0;
}

static void
PackDieMessage(int *dbuf, int state) {
	int h;

	dbuf[0] = rank;
	dbuf[1] = state;
	for (h = 0; h < size; h++) {
		dbuf[2 + h] = OutCounter[h];
		dbuf[2 + size + h] = InCounter[h];
	}
}

static void
RememberDieCounters(int source, int *dbuf) {
	int h;

	for (h = 0; h < size; h++) {
		OutTerminationStatus[source][h] = dbuf[2 + h];
		InTerminationStatus[source][h] = dbuf[2 + size + h];
	}
}

static void
RememberLastSentDieCounters() {
	int h;

	for (h = 0; h < size; h++) {
		die_last_out_counter[h] = OutCounter[h];
		die_last_in_counter[h] = InCounter[h];
	}
}

static int
DieCountersChangedSinceNotice() {
	int h;

	for (h = 0; h < size; h++)
		if ((die_last_out_counter[h] != OutCounter[h]) || (die_last_in_counter[h] != InCounter[h]))
			return TRUE;

	return FALSE;
}

static void
SendDieMessage(int dest, int state) {
	double t0 = MPI_Wtime();

	PackDieMessage(die_sendbuf, state);
	MPI_Send(die_sendbuf, 2 + 2 * size, MPI_INT, dest, DIE_TAG, MPI_COMM_WORLD);
	die_send_time += MPI_Wtime() - t0;
	if (state == DIE_NOTICE_IDLE)
		die_sent_idle++;
	else if (state == DIE_NOTICE_ACTIVE)
		die_sent_active++;
	else
		die_sent_other++;
	if (dest == 0)
		RememberLastSentDieCounters();
}

/* -fires on several processes: the limit counts the compositions of each process, and the first
   one that reaches it stops all of them (before, it went on to the end of the run alone and the
   others, waiting for its messages, never stopped).  Rank 0 sends the stop to the others; then
   every process drops its queued messages without processing them, as a run on one process
   leaves them in its queue, and the protocol of termination ends the run when all the channels
   are drained (DropMessage counts them as received) */
static void
StopComputation(void) {
	int h;

	if (die_stop)
		return;
	die_stop = 1;
	if (rank == 0) {
		for (h = 1; h < size; h++)
			SendDieMessage(h, DIE_NOTICE_STOP);
	} else
		SendDieMessage(0, DIE_NOTICE_STOP);
}

static void
DropPendingMessages(void) {
	int h;

	for (h = 0; h < MINPRIORITY; h++)
		while (incoming[h].first != incoming[h].last)
			DropMessage(&incoming[h]);
}

static void
PollDieMessages() {
	MPI_Status die_status;
	double t0;

	if (size == 1)
		return;

	t0 = MPI_Wtime();
	MPI_Iprobe(MPI_ANY_SOURCE, DIE_TAG, MPI_COMM_WORLD, &dieflag, &die_status);
	while (dieflag) {
		MPI_Recv(die_recvbuf, 2 + 2 * size, MPI_INT, die_status.MPI_SOURCE, DIE_TAG, MPI_COMM_WORLD, &die_status);
		die_received++;

		if (rank == 0) {
			if ((die_status.MPI_SOURCE > 0) && (die_status.MPI_SOURCE < size)) {
				RememberDieCounters(die_status.MPI_SOURCE, die_recvbuf);
				die_idle_rank[die_status.MPI_SOURCE] = (die_recvbuf[1] == DIE_NOTICE_IDLE);
			}
			if (die_recvbuf[1] == DIE_NOTICE_STOP)
				StopComputation();
		} else if ((die_status.MPI_SOURCE == 0) && (die_recvbuf[1] == DIE_NOTICE_FINAL)) {
			end_computation = 1;
		} else if ((die_status.MPI_SOURCE == 0) && (die_recvbuf[1] == DIE_NOTICE_STOP)) {
			die_stop = 1;
		}

		MPI_Iprobe(MPI_ANY_SOURCE, DIE_TAG, MPI_COMM_WORLD, &dieflag, &die_status);
	}
	die_poll_time += MPI_Wtime() - t0;
}

static int
AllRanksIdleAtRankZero() {
	int h;

	for (h = 1; h < size; h++)
		if (!die_idle_rank[h])
			return FALSE;

	return TRUE;
}

static int
DieOutCounter(int source, int dest) {
	if (source == rank)
		return OutCounter[dest];

	return OutTerminationStatus[source][dest];
}

static int
DieInCounter(int dest, int source) {
	if (dest == rank)
		return InCounter[source];

	return InTerminationStatus[dest][source];
}

static int
AllChannelsDrainedAtRankZero() {
	int source, dest;

	for (source = 0; source < size; source++)
		for (dest = 0; dest < size; dest++)
			if (DieOutCounter(source, dest) != DieInCounter(dest, source))
				return FALSE;

	return TRUE;
}

static void
BroadcastFinalDie() {
	int h;

	for (h = 1; h < size; h++)
		SendDieMessage(h, DIE_NOTICE_FINAL);
}

static void
UpdateDieProtocol() {
	int local_idle;

	UpdateDiePendingLoad();
	local_idle = LocalWorkIsDrained();
	if (local_idle || (die_poll_every <= 1) || ((++die_poll_count % die_poll_every) == 0))
		PollDieMessages(); /* the notices carry no work: the load does not change */
	if (!local_idle)
		die_idle_since = -1.0;
	if (size == 1) {
		if (local_idle)
			end_computation = 1;
		return;
	}

	if (rank == 0) {
		die_idle_rank[0] = local_idle;
		if (local_idle && AllRanksIdleAtRankZero() && AllChannelsDrainedAtRankZero()) {
			BroadcastFinalDie();
			end_computation = 1;
		}
		return;
	}

	if (!DieProtocolIsArmed() && !local_idle && !die_idle_notice_sent)
		return;

	if (local_idle) {
		if (!die_idle_notice_sent || DieCountersChangedSinceNotice()) {
			if (die_holdoff > 0.0) { /* PELCR_DIE_HOLDOFF: idle long enough before saying so */
				double now = MPI_Wtime();

				if (die_idle_since < 0.0)
					die_idle_since = now;
				if (now - die_idle_since < die_holdoff)
					return;
			}
			SendDieMessage(0, DIE_NOTICE_IDLE);
			die_idle_notice_sent = 1;
		}
	} else if (die_idle_notice_sent) {
		SendDieMessage(0, DIE_NOTICE_ACTIVE);
		die_idle_notice_sent = 0;
	}
}

edge *
InitReference(edge *aux) {
	if (aux == NULL)
		aux = NewReference();
	aux->vector = NULL;
	aux->source = NULL;
	aux->sto = IN;
	aux->side = LEFT;
	aux->sign = PLUS;
	aux->rankpuit = rank;
	WeightSetOne(&aux->weight);

	return aux;
}

static void
OpenStatsFile(void) {
	char basename[MAXNAMELEN];
	char statsname[MAXNAMELEN];
	const char *start;
	const char *dot;
	size_t len;
	size_t i;

	if (statsfile != NULL)
		return;

	if (StatsLogsDisabled())
		return;

	start = strrchr(infile, '/');
	start = (start == NULL) ? infile : start + 1;
	if (*start == '\0')
		start = "pelcr";

	dot = strrchr(start, '.');
	len = (dot == NULL) ? strlen(start) : (size_t)(dot - start);
	if (len >= sizeof(basename))
		len = sizeof(basename) - 1;
	memcpy(basename, start, len);
	basename[len] = '\0';

	for (i = 0; basename[i] != '\0'; i++)
		if (!isalnum((unsigned char)basename[i]) && basename[i] != '-' && basename[i] != '_')
			basename[i] = '_';

	if (basename[0] == '\0')
		strcpy(basename, "pelcr");

	if (size == 1)
		snprintf(statsname, sizeof(statsname), "LOGS/%s-np=%d-stats.log", basename, size);
	else
		snprintf(statsname, sizeof(statsname), "LOGS/%s-np=%d-rank=%d-stats.log", basename, size, rank);

	statsfile = fopen(statsname, "w");
	if (statsfile != NULL) {
		/* The old fra_hot pre-pop load snapshot is now incoming_actions_snapshot. */
		fprintf(statsfile,
		        "# wall_epoch time rank loops processed_actions edge_compositions fires one_optimizations failed_compositions graph_nodes hot_nodes cold_nodes nhot pending_actions "
		        "graph_edges local_pending incoming_pending incoming_buffer_capacity incoming_buffer_pct incoming_buffer_hwm incoming_buffer_hwm_pct "
		        "incoming_buffer_max_slots incoming_buffer_max_hwm outgoing_pending global_physical_msgs nTickSend nFullSend "
		        "incoming_buffer_capacity_hwm incoming_buffer_grow_count incoming_buffer_shrink_count incoming_buffer_max_capacity "
		        "addrev_compositions\n");
		fflush(statsfile);
	}
}

void
WriteStats() {
	int h;
	long incoming_pending;
	long incoming_buffer_capacity;
	long incoming_buffer_max_slots;
	long incoming_buffer_max_capacity;
	long incoming_buffer_grow_count;
	long incoming_buffer_shrink_count;
	double incoming_buffer_pct;
	double incoming_buffer_hwm_pct;
	long outgoing_pending = local_pending;

	if (processed_actions % FREQ)
		return;

	IncomingPendingStats(&incoming_pending, &incoming_buffer_max_slots);
	RecordPendingBufferLoad();
	MaybeShrinkPendingBuffers();
	incoming_buffer_capacity = PendingBufferTotalCapacity();
	incoming_buffer_max_capacity = PendingBufferTotalMaxCapacity();
	incoming_buffer_grow_count = PendingBufferTotalGrowCount();
	incoming_buffer_shrink_count = PendingBufferTotalShrinkCount();
	if (incoming_buffer_capacity > 0) {
		incoming_buffer_pct = (double)incoming_pending / (double)incoming_buffer_capacity;
		incoming_buffer_hwm_pct = (double)pending_buffer_slots_hwm / (double)incoming_buffer_capacity;
	} else {
		incoming_buffer_pct = 0.0;
		incoming_buffer_hwm_pct = 0.0;
	}

	for (h = 0; h < size; h++)
		outgoing_pending += outcontrol[h];

	OpenStatsFile();

	if ((tempfile != NULL) || (statsfile != NULL)) {
		double now;
		time_t wall_epoch;

		wall_epoch = time(NULL);
		/* Match the elapsed time printed in PrintResult: wall-clock seconds since evaluation start. */
		now = (inittime == 0) ? 0.0 : difftime(wall_epoch, inittime);

		if (tempfile != NULL) {
			fprintf(firfile, "%f %ld\n", now, fires);
			fprintf(tempfile, "%f %d\n", now, graph_nodes);
			/*fprintf(coldfile,"%f %d\n",now,received_action_count); */
			fprintf(hotfile, "%f %d\n", now, nhot);
			fprintf(trivfile, "%f %ld\n", now, one_optimizations);
			fprintf(nofile, "%f %ld\n", now, failed_compositions);
			fflush(firfile);
			fflush(hotfile);
			fflush(tempfile);
		}

		if (statsfile != NULL) {
			fprintf(statsfile, "%ld %f %d %ld %ld %ld %ld %ld %ld %d %ld %ld %d %d %ld %d %ld %ld %.6f %ld %.6f %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld\n",
			        (long)wall_epoch, now, rank, loops, processed_actions, edge_compositions, fires, one_optimizations, failed_compositions, graph_nodes, hot_nodes, cold_nodes, nhot, pending_actions,
			        graph_edges, local_pending, incoming_pending, incoming_buffer_capacity, incoming_buffer_pct, pending_buffer_slots_hwm, incoming_buffer_hwm_pct,
			        incoming_buffer_max_slots, pending_buffer_max_slots_hwm, outgoing_pending, global_physical_msgs, nTickSend, nFullSend,
			        pending_buffer_capacity_hwm, incoming_buffer_grow_count, incoming_buffer_shrink_count, incoming_buffer_max_capacity,
			        addrev_compositions);
			fflush(statsfile);
		}
	}
}
/*END WRITE STATS*/

/* ---- the EOT of the edges ----
   An edge PLUS of a node owes an EOT to its source seminode (the side of its source it leaves
   from): no more edges will arrive there from this node.  It owes it as soon as it can no longer
   be composed, that is when the other side of its node is complete (its EOT has arrived): then
   it is discharged (MINUS).  The EOT travels with the last edge sent to that seminode
   (EOTADD_TAG), else as a message of its own (EOT_TAG).
   - An edge that arrives with EOTADD_TAG closes its side: after its composition with an edge XI
     of the other side, XI is discharged, and the residual sent to the source of XI carries
     its EOT (an edge EOTADD generates residuals EOTADD).
   - An edge that arrives when the other side of its node is already complete is composed once
     with all the edges there and is discharged at the end: the messages of its combustion are
     kept, and the last one to its source carries its EOT.
   - An EOT_TAG that completes a side discharges the edges of the other side.
   A cold node is never removed and sends no EOT (as before). */

static struct messaggio *kept_messages = NULL;
static int kept_count = 0, kept_capacity = 0;

/* a message of a combustion: sent, or kept until the end of the combustion */
static void
CombustionSend(struct messaggio *m, int keep) {
	if (!keep) {
		PushMessage(m);
		return;
	}
	if (kept_count == kept_capacity) {
		int c = (kept_capacity == 0) ? 64 : 2 * kept_capacity;
		struct messaggio *p = (struct messaggio *)realloc(kept_messages, (size_t)c * sizeof(struct messaggio));
		if (p == NULL) {
			fprintf(stderr, "(%d) PELCR: no memory for the messages of a combustion\n", rank);
			exit(-1);
		}
		kept_messages = p;
		kept_capacity = c;
	}
	memcpy(&kept_messages[kept_count++], m, sizeof(struct messaggio)); /* it takes its weight (h/message.h) */
}

/* the message goes to the source seminode of the edge P */
static int
ToSourceOf(const struct messaggio *m, const edge *P) {
	return (m->vtarget.rankpuit == P->rankpuit) && (m->vtarget.creator == P->creator)
	       && (m->vtarget.source == P->source) && (m->side == P->side);
}

/* P is discharged: its EOT goes with m (the last message to its source seminode) if there is one */
static void
Discharge(edge *P, struct messaggio *m, int keep) {
	if (m != NULL && m->tpy == ADD_TAG && ToSourceOf(m, P)) {
		m->tpy = EOTADD_TAG;
		eot_with_edge++;
	} else {
		struct messaggio e;
		StoreEot(&e, P);
		CombustionSend(&e, keep);
	}
	P->sign = MINUS;
}

/* the edges PLUS of a side are discharged by an EOT_TAG on the other side */
static void
DischargeSide(edge *P) {
	struct messaggio e;

	for (; P != NULL; P = P->vector)
		if (P->sign == PLUS) {
			StoreEot(&e, P);
			PushMessage(&e);
			P->sign = MINUS;
		}
}

/* The orientation of the node created by a fire (PELCR_MIRROR).  The product is symmetric (b^* a is
   the adjoint of a^* b): the two sides of the new node can be exchanged and the reduction is the same,
   but ADDREV contracts only the unary edges that leave their node on the LEFT (rev.c), so the side on
   which each residual leaves decides which of them can be contracted.  Until 20 December 2026 the edge
   toward the source of XJ (the edge just arrived) left the new node on the LEFT and the one toward the
   source of XI on the RIGHT: the orientation depended on the order of arrival.  On one rank (the order
   of the queue) dd5.plcr took 252.7 M compositions, with every new node mirrored 45.1 M; on several ranks
   the order mixes the two orientations and the work fell on one of a few levels.  By default now
   (mode 3) the orientation depends only on the sides of the node of the fire, a rule local to the step:
   the edge toward the source of the edge on the RIGHT of n leaves on the LEFT.  On one rank dd2.plcr
   takes 490 compositions instead of 553, dd3.plcr 4994 instead of 9213, dd5.plcr 45.2 M instead of
   252.7 M, with the same families.  Without
   ADDREV the orientation changes nothing.
     PELCR_MIRROR=3  by the sides of the node of the fire (default)
     PELCR_MIRROR=0  as before 20 December: the edge toward the source of XJ leaves on the LEFT
     PELCR_MIRROR=1  every hot new node mirrored: the edge toward the source of XI leaves on the LEFT
     PELCR_MIRROR=2  mirrored at random (seed PELCR_MIRROR_SEED, default 1): the levels on one rank
   Cold new nodes are never mirrored (ADDREV does not act on cold nodes).
   The same choice appears in the optimization of one when both residuals are one (the two weights
   are equal): the edge XI is removed and the source of XJ gets the edge, or the other way round, and
   which one is removed depends on the order of arrival again.
     PELCR_ONEPREF=0  as before: XI is removed (default)
     PELCR_ONEPREF=1  XJ is removed
     PELCR_ONEPREF=2  whatever the order of arrival: the edge on the RIGHT of n is removed */
static int mirror_mode = -1;
static unsigned long long mirror_state;

static int
MirrorNewNode(int sto, int polarity) {
	if (mirror_mode < 0) {
		const char *e = getenv("PELCR_MIRROR"), *sd = getenv("PELCR_MIRROR_SEED");
		mirror_mode = (e != NULL) ? atoi(e) : 3;
		mirror_state = ((sd != NULL) ? strtoull(sd, NULL, 10) : 1ULL) * 6364136223846793005ULL
		               + 1442695040888963407ULL + (unsigned long long)rank * 7919ULL;
		if (mirror_mode != 3 && rank == 0)
			printf("(%d) orientation of the new nodes: PELCR_MIRROR=%d\n", rank, mirror_mode);
	}
	if ((mirror_mode == 0) || (sto == OUT))
		return 0;
	if (mirror_mode == 2) {
		mirror_state = mirror_state * 6364136223846793005ULL + 1442695040888963407ULL;
		return (int)((mirror_state >> 33) & 1);
	}
	if (mirror_mode == 3)
		return (polarity == LEFT);
	return 1;
}

/* both residuals are one: 1 if XJ is the edge to remove (see above) */
static int
OneRemovesXJ(int polarity) {
	static int pref = -1;
	if (pref < 0) {
		const char *e = getenv("PELCR_ONEPREF");
		pref = (e != NULL) ? atoi(e) : 0;
		if (pref != 0 && rank == 0)
			printf("(%d) optimization of one with both residuals one: PELCR_ONEPREF=%d\n", rank, pref);
	}
	if (pref == 2)
		return (polarity == RIGHT);
	return (pref == 1);
}

/* the combustion of the newest edge XJ of the side polarity of n with the edges XI of the other
   side.  closing: XJ is the last edge of its side (EOTADD_TAG), every XI is discharged; done: the
   other side is complete, XJ is discharged at the end (see above) */
void
NodeCombustion(node *n, int polarity, int closing, int done) {
	seminode v, vstar;
	edge *XI, *XJ;
	int counter;
	wbuf pos, neg;
	char ws1[MAXLENWEIGHT], ws2[MAXLENWEIGHT];
	int proc, sto, outp, mirror;
	static edge *aux;
	struct messaggio m;

	aux = InitReference(aux);
	if (polarity == LEFT) {
		v = n->left;
		vstar = n->right;
	} else {
		v = n->right;
		vstar = n->left;
	}
	XJ = v.vector;
	XI = vstar.vector;
	counter = 0;
	if (XJ != NULL && XJ->sign == REVSIGN) /* (B, ADDREV): it acts in RevArrive (rev.c) */
		XI = NULL;
	while (XI != NULL) {
		int to_xi = 0; /* a message to the source of XI is in m */
		if (XI->sign == REVSIGN) { /* it has already changed the weight of XJ (RevFilterAdd) */
			XI = XI->vector;
			continue;
		}
		counter++;

		/*
		 printf("----------> test XJ->weight = %s\n",XJ->weight);
		 printf("---- %d -->",counter);fflush(stdout);
		 printf(" test XI->weight = %s\n",XI->weight);
		*/

		TRACING {
			fprintf(logfile, "(%d) FIRING: %d-th pair\n", rank, counter);
			fprintf(logfile, "(%d) COMPUTE(", rank);
			fprintf(logfile, "%s,%s", WeightToString(&XJ->weight, ws1, sizeof(ws1)),
			        WeightToString(&XI->weight, ws2, sizeof(ws2)));
			fprintf(logfile, ") Result:");
		}

		WeightSetOne(&pos.h);
		WeightSetOne(&neg.h);
		edge_compositions++;

		local_family_reductions = 0;
		outp = product(&XJ->weight, &XI->weight, &pos.h, &neg.h);
		if (outp) {
			WeightCheck(W_NLETTERS(&pos.h), "NodeCombustion");
			WeightCheck(W_NLETTERS(&neg.h), "NodeCombustion");
		}
		//    DEBUG    printf("(%d) number of family reductions %ld (node families %d)\n", rank,
		//    local_family_reductions,n->families);
		if (local_family_reductions > n->families)
			n->families = local_family_reductions;

		if (!outp) {
			TRACING fprintf(logfile, "NULL(%d)\n", outp);
			failed_compositions++;
		} else if (isone(&pos.h) && !((XJ->sto == OUT) && (XI->sto != OUT)) && !XI->revkeep
		           && !(isone(&neg.h) && !((XI->sto == OUT) && (XJ->sto != OUT)) && !XJ->revkeep
		                && OneRemovesXJ(polarity))) {
			/* the optimization of one would give the source of XI, hot, an edge toward the source of XJ,
			   cold: not done (a fire creates a cold node instead), so that no node becomes cold after its
			   creation; from a cold source it is done */
			TRACING {
				Print(G, incoming, edge_compositions);
				fprintf(logfile, "(%d) verify one-optimization \n", rank);
				fprintf(logfile, "     OPT=%s STO=%d CHKONE=%d\n", WeightToString(&pos.h, ws1, sizeof(ws1)), XJ->sto,
				        isone(&pos.h));
				fprintf(logfile, "     OPT=%s STO=%d CHKONE=%d\n", WeightToString(&neg.h, ws2, sizeof(ws2)), XI->sto,
				        isone(&neg.h));
				fprintf(logfile, "OPT %s\n", ws2);
				fprintf(logfile, "(%d)-", rank);
			}

			one_optimizations++;
			if ((outp == 40) || (outp == 42)) {
				TRACING fprintf(logfile, "\n\t\t CAMBIO DI POLARITA' da %d ", XJ->side);
				XJ->side = !XJ->side;
				TRACING fprintf(logfile, "a %d\n\n", XJ->side);
				StoreMessage(&m, XJ, XI, &neg.h, XI->sto, XI->side);
				XJ->side = !XJ->side;
			} else
				StoreMessage(&m, XJ, XI, &neg.h, XI->sto, XI->side);
			CombustionSend(&m, done);
			XI->sign = MINUS;
		} else if (isone(&neg.h) && !((XI->sto == OUT) && (XJ->sto != OUT)) && !XJ->revkeep) {
			// DEBUG Print(G,edge_compositions);
			TRACING {
				fprintf(logfile, "OPT %s\n", WeightToString(&pos.h, ws1, sizeof(ws1)));
				fprintf(logfile, "(%d)+", rank);
			}
			one_optimizations++;
			if ((outp == 40) || (outp == 42)) {
				TRACING fprintf(logfile, "\n\t\t CAMBIO DI POLARITA' da %d", XI->side);
				XI->side = !XI->side;
				TRACING fprintf(logfile, "a %d\n\n", XI->side);
				StoreMessage(&m, XI, XJ, &pos.h, XJ->sto, XJ->side);
				XI->side = !XI->side;
			} else
				StoreMessage(&m, XI, XJ, &pos.h, XJ->sto, XJ->side);
			XJ->sign = MINUS;
			to_xi = 1;
		} else {
			fires++;
			if ((XI->sto == OUT) || ((XJ->sto == OUT))) {
				proc = ColdNodeRank(XI, XJ); /* this process, or the frontend of the cold edge (h/channel.h) */
				sto = OUT;
				TRACING {
					fprintf(logfile, "%d%d%d+%s, %d%d%d-%s\n", sto, RIGHT, XI->side,
					        WeightToString(&pos.h, ws1, sizeof(ws1)), sto, LEFT, XJ->side,
					        WeightToString(&neg.h, ws2, sizeof(ws2)));
					fprintf(logfile, " ISONE+ %d ISONE- %d\n", isone(&pos.h), isone(&neg.h));
					fprintf(logfile, "(%d) SENDCOLD", rank);
				}
			} else {
				//	        proc= LightProcess3(rank);
				proc = LightProcess9(rank, XI, XJ);
				sto = IN;
				TRACING {
					fprintf(logfile, "%d%d%d+%s, %d%d%d-%s\n", sto, RIGHT, XI->side,
					        WeightToString(&pos.h, ws1, sizeof(ws1)), sto, LEFT, XJ->side,
					        WeightToString(&neg.h, ws2, sizeof(ws2)));
					fprintf(logfile, " ISONE+ %d ISONE- %d\n", isone(&pos.h), isone(&neg.h));
					fprintf(logfile, "(%d) SENDHOT(%d,", rank, proc);
				}
			}
			TRACING fflush(logfile);
			/*DEBUG Print(G,edge_compositions);*/
			SendCreateNewNode(proc, sto, aux);
			mirror = MirrorNewNode(sto, polarity);
			TRACING fprintf(logfile, "(%d)- sto:%d pol:%d side:%d\n", rank, sto, mirror ? RIGHT : LEFT, XJ->side);
			StoreMessage(&m, XJ, aux, &neg.h, sto, mirror ? RIGHT : LEFT);
			ChannelMarkCreated(&m, XI); /* the other edge of the new node goes to the source of XI */
			CombustionSend(&m, done);
			TRACING fprintf(logfile, "(%d)+ sto:%d pol:%d side:%d", rank, sto, mirror ? LEFT : RIGHT, XI->side);
			StoreMessage(&m, XI, aux, &pos.h, sto, mirror ? LEFT : RIGHT);
			ChannelMarkCreated(&m, XJ);
			to_xi = 1;
		}
		/* XI is composed for the last time: its EOT goes with the residual to its source */
		if (closing && XI->sign == PLUS)
			Discharge(XI, to_xi ? &m : NULL, done);
		if (to_xi)
			CombustionSend(&m, done);
		XI = XI->vector;
	}
	if (done) {
		/* XJ is composed for the last time: its EOT goes with the last message to its source */
		int i, last = -1;
		if (XJ != NULL && XJ->sign == PLUS) {
			for (i = kept_count - 1; i >= 0 && last < 0; i--)
				if (ToSourceOf(&kept_messages[i], XJ))
					last = i;
			if (last >= 0 && kept_messages[last].tpy == ADD_TAG)
				Discharge(XJ, &kept_messages[last], 1);
			else
				Discharge(XJ, NULL, 1);
		}
		for (i = 0; i < kept_count; i++)
			PushMessage(&kept_messages[i]);
		kept_count = 0;
	}
}

/* an edge arrives at n (ADD_TAG, EOTADD_TAG): its combustion, and the EOT it may carry */
void
EdgeArrival(node *n, struct messaggio *msg) {
	seminode *here = (msg->side == LEFT) ? &n->left : &n->right;
	seminode *there = (msg->side == LEFT) ? &n->right : &n->left;
	int hot = (n->sto != OUT);

	NodeCombustion(n, msg->side, hot && (msg->tpy == EOTADD_TAG), hot && (there->eot == 1));
	if (msg->tpy == EOTADD_TAG) {
		here->eot++;
		if ((n->sto != OUT) && (n->left.eot == 1) && (n->right.eot == 1))
			SinkRemove(n);
	}
}

/* an EOT_TAG on the side side of n */
void
EotArrival(node *n, int side) {
	RevNoteEot(n, side); /* statistics: a unary edge that missed ADDREV (rev.c) */
	if (side == LEFT)
		n->left.eot++;
	else
		n->right.eot++;

	/* a cold node is never removed (it belongs to the final graph) and sends no EOT */
	if (n->sto != OUT) {
		DischargeSide((side == LEFT) ? n->right.vector : n->left.vector);
		if ((n->left.eot == 1) && (n->right.eot == 1))
			SinkRemove(n);
	}
}

void
PushIncomingMessage(int priority, struct messaggio *m) {
	struct mbuffer *l;
	/*char c;*/

	// l= &incoming[priority];
	/*
	 printf("priority=%d\n",priority);fflush(stdout);
	 read(0,&c,1);
	 */

	l = &incoming[priority];

	GrowPendingBuffer(l);
	memcpy((char *)(&l->stack[l->last]), (char *)m, sizeof(struct messaggio));
	l->last = (l->last + 1) % l->capacity;

	pending_actions++;
	RecordPendingBufferLoad();
	return;
}

void
ShowMessage(struct messaggio *m) {
	char ws[MAXLENWEIGHT];
	fprintf(logfile, "(%d) %20s : %d[(%d).(%d)%p]->%d[(%d).(%d)%p]\n", rank,
	        WeightToString(MessageWeight(m), ws, sizeof(ws)), m->vsource.side,
	        m->vsource.rankpuit, m->vsource.creator, (void *)m->vsource.source, m->side, m->vtarget.rankpuit,
	        m->vtarget.creator, (void *)m->vtarget.source);
	return;
}

void
StoreMessage(struct messaggio *m, edge *target, edge *source, const weight *w, int storeclass, int pol) {
	int i, k;

	m->tpy = ADD_TAG;
	m->funWhich = 0;
	m->funWait = 0;
	m->funNarg = 0;
	m->funType = 0;
	pelcr_wire_clear(m->funValue);
	for (i = 0; i < MAXNUMARG; i++)
		pelcr_wire_clear(m->funArgs[i]);
	if (target->sto == OUT)
		storeclass = OUT;
	/* m->sender_load = fra_hot; */
	m->sender_load = incoming_actions_snapshot;
	/*m->sender_load= nhot; graph_nodes;*/
	m->side = target->side;

	m->vsource.rankpuit = source->rankpuit;
	m->vsource.creator = source->creator;
	m->vsource.source = source->source;
	m->vsource.sto = storeclass;
	m->vsource.side = pol;

	m->vtarget.rankpuit = target->rankpuit;
	m->vtarget.creator = target->creator;
	m->vtarget.source = target->source;

	m->vtarget.sto = target->sto;
	m->vtarget.sign = 0; /* the flags of a message to a frontend (h/channel.h) */
	if ((pol != LEFT) && (pol != RIGHT)) {
		/*printf("(%d) SIDE NON LEGALE\n");*/
		fflush(stdout);
	};
	m->vtarget.side = pol;

	m->wlong = NULL; /* a new message (h/message.h) */
	MessageSetWeight(m, w);
	if ((k = WeightFindX(MessageWeight(m), FUNC)) >= 0) {
		long indice = XL_VALUE(WLETTERS(MessageWeight(m))[k]);

		/* the arity and the type travel with the function: PopMessage copies them into f[] */
		if (fcounter > -1) {
			m->funWhich = f[indice].which; // Va eliminata successivamente
			m->funNarg = f[indice].narg;
			m->funType = f[indice].type;

			WeightSetXAndTruncate(MessageWeight(m), k, f[indice].fun_id);
			m->funWait = f[indice].wait;
			for (i = 0; i < f[indice].wait - 1; i++)
				pelcr_value_to_wire(&f[indice].s[i], m->funArgs[i]);
		} else {
			/* a predefined function: its entry of f_db, written by the parser, exists only in the
			   process that parsed the term; the other processes have the copy in f[] that PopMessage
			   wrote when the function arrived */
			const functionstack *src = (f_db[indice].fun != NULL) ? &f_db[indice] : &f[indice];

			m->funWhich = src->which;
			m->funWait = src->wait;
			m->funNarg = src->narg;
			m->funType = src->type;
			for (i = 0; i < src->wait - 1; i++)
				pelcr_value_to_wire(&src->s[i], m->funArgs[i]);
		}

	} else if ((k = WeightFindX(MessageWeight(m), KONST)) >= 0) {
		long indice = XL_VALUE(WLETTERS(MessageWeight(m))[k]);

		pelcr_value_to_wire(&k_value[indice], m->funValue);
		m->funType = k_type[indice];
	}
}

int
BDump(struct mbuffer *b) {
	int i;

	TRACING {
		/* the dump walks the whole buffer: only when tracing (it is called for every message) */
		i = b->first;
		fprintf(logfile, "\nSTACK DUMP(%d-%d) VVVV: ", b->first, b->last);
		while (i != b->last) {
			char ws[MAXLENWEIGHT];
			fprintf(logfile, "%s ", WeightToString(MessageWeight(&b->stack[i]), ws, sizeof(ws)));
			i = (i + 1) % b->capacity;
		}
		fprintf(logfile, "\n");
	}

	return PendingBufferCount(b);
}

int
BDumpS(struct mbuffer *b) {
	return PendingBufferCount(b);
}

/* a packet of received_action_count records, from another process: its messages enter the queue of actions */
static void
ReceivePacket(char *packet) {
	int received_action_count, i;
	char *position = packet + sizeof(int);
#if MINPRIORITY > 1
	int priority;
	int ub;
#endif

	memcpy((char *)&received_action_count, (char *)packet, sizeof(int));
	aggregation_cumulate += received_action_count;
	num_receives++;
	if (loopstat_on) {
		ls[LS_PACKETS_IN]++;
		ls[LS_ACTIONS_IN] += received_action_count;
	}

	/***************************************************
	 questo pezzo di codice deve realizzare lo scheduling,
	 l'aggregato e puntato da "position", va ora disaggregato
	 inserendo nel buffer incoming ogni messaggio, in relazione alla
	 euristica.
	 ********************************/

#ifdef _DEBUG
	DEBUG_AGGREGATION {
		printf("(%d) incoming message (of size %d)\n", rank, received_action_count);
		fflush(stdout);
	}
#endif
	for (i = 0; i < received_action_count; i++) {
		struct messaggio rm;

		position = position + MessageUnpack(&rm, position);
		if (latency_on)
			rm.lat_recv = LatencyNow();
		if (ChannelForward(&rm))
			continue;
#if MINPRIORITY > 1
		ub = UpperBound(&rm);

		priority = floor((MINPRIORITY - 1) * (1 - (float)ub / (float)maxubound));

#ifdef _DEBUG
		DEBUG_AGGREGATION {
			printf("(%d) ub = %d maxub = %d - priority = %d\n", rank, ub, maxubound, priority);
			fflush(stdout);
		}
#endif

		PushIncomingMessage(priority, &rm);
#else
		PushIncomingMessage(0, &rm);
#endif
	}
}

void
FunReceiveMessages() {
	if (recv_post < 0)
		RecvPostSetup();
	if (size != 1 && recv_post > 0) {
		/* PELCR_RECV_POST: the receives posted in advance, in the order they were posted */
		for (;;) {
			int flag = 0;

			MPI_Test(&recv_req[recv_head], &flag, &status);
			if (loopstat_on)
				ls[LS_TESTS]++;
			if (!flag)
				break;
			ReceivePacket(recv_buf[recv_head]);
			MPI_Start(&recv_req[recv_head]);
			recv_head = (recv_head + 1) % recv_post;
		}
	} else if (size != 1) {
		/* the message received is the one the probe found (a matched probe): an MPI_Recv from
		   MPI_ANY_SOURCE could take another one, arrived in between (dd6 on iulia: the probe found
		   a message of 1948 bytes and the receive waited forever for a big one) */
		MPI_Message probed;

		dataflag = 1;
		MPI_Improbe(MPI_ANY_SOURCE, DATA_TAG, MPI_COMM_WORLD, &dataflag, &probed, &status);
		if (loopstat_on)
			ls[LS_TESTS]++;
		while (dataflag) {
			MPI_Mrecv(rbuf, MESSAGE_BUFFER, MPI_CHAR, &probed, &status);
			ReceivePacket(rbuf);
			MPI_Improbe(MPI_ANY_SOURCE, DATA_TAG, MPI_COMM_WORLD, &dataflag, &probed, &status);
			if (loopstat_on)
				ls[LS_TESTS]++;
		}
	}

	buf_flush();

	batch_processed_actions = 0;
	schedule = 0;

	TRACING {
		//    printf("(%d) exiting receive phase (loops= %ld)\n",rank,loops);
		fflush(stdout);
	}
}

/* the queue of actions seen by each processed action (idle time and queue: see IdleClock) */
static long queue_samples = 0, queue_sum = 0, queue_max = 0;

static void
QueueSample(int queued) {
	queue_samples++;
	queue_sum += queued;
	if (queued > queue_max)
		queue_max = queued;
}

static double
QueueMean(void) {
	return queue_samples ? (double)queue_sum / (double)queue_samples : 0.0;
}

/* the buffer toward h leaves at the end of a batch (FunInteraction) */
static void
EndOfBatchSend(int h) {
	int nc1 = sizeof(int) + outbytes[h];
	int packet_action_count = outcontrol[h];

	memcpy((char *)buf[h], (char *)&packet_action_count, sizeof(int));
	/***************** Carlo ***************************************/
	nTickSend++;

	/* MARCO */
	cumulate_timeout[h] += maxTick[h];
	applicative_msgs[h] += outcontrol[h];
	physical_msgs[h]++;
	global_physical_msgs++;

	/*********** SendNum 4 : SEND per TIMEOUT ************************/
	/*FunReceiveMessages() ;*/

	if (latency_on)
		LatencySent((char *)buf[h], packet_action_count);
	{
		double t0 = MPI_Wtime();
		long long tb = LOOPNOW();

		MPI_Bsend(buf[h], nc1, MPI_CHAR, h, DATA_TAG, MPI_COMM_WORLD);
		mpi_send_time += MPI_Wtime() - t0;
		if (loopstat_on)
			LoopStatPacket(2, h, packet_action_count, LoopNow() - tb);
	}

	outcontrol[h] = 0;
	OUTDIRTY_CLEAR(h);
	outbytes[h] = 0;
	tickcontrol[h] = 0;
}

void
FunInteraction() {
	int batch_processed_actions = 0;
	int nc1, packet_action_count;
	int h;
	long long lt0 = LOOPNOW(), lt1; /* PELCR_LOOPSTAT: the actions, then the sends at the end */
#if MINPRIORITY > 1
	int z;
#endif

	TRACING { // printf("(%d) before while (pending_actions = %d)\n",rank,pending_actions);
		fflush(stdout);
	};

	if (die_stop) /* stopped by -fires: nothing is processed any more, the buffers are still sent below */
		DropPendingMessages();

	while ((pending_actions > 0) && (batch_processed_actions < check_ticks)) {

		lidle = idle;
		idle += loops - 1;

		loops = 0;

		TRACING fprintf(logfile, "(%d) ...seeking a non-empty incoming buffer\n", rank);
		//      DEBUG	printf("(%d) *",rank);

		/* fra_hot = 0; */
#if MINPRIORITY > 1
		incoming_actions_snapshot = 0;
		/* for (z = 0; z < MINPRIORITY; z++) */
		for (z = 0; z < MINPRIORITY; z++)
		/* 	fra_hot += BDumpS(&incoming[z]); */
			incoming_actions_snapshot += BDumpS(&incoming[z]);
#else
		incoming_actions_snapshot = BDumpS(&incoming[0]);
#endif
		QueueSample(incoming_actions_snapshot);

#if MINPRIORITY > 1
		while (((schedule < MINPRIORITY) && (!(nhot = BDump(&incoming[schedule]))))) {
			TRACING fprintf(logfile, "(%d) BUFFER %d ", rank, schedule);
			schedule++;
			TRACING {
				//	    printf(".");
				fflush(stdout);
			};
		};
#else
		schedule = 0;
		nhot = BDump(&incoming[0]);
		if (!nhot)
			schedule = MINPRIORITY;
#endif

		//      DEBUG printf("\n*\n");
		TRACING {
			fflush(stdout);
			fprintf(logfile, "(%d) %d is the first non empty \n", rank, schedule);
			if (schedule >= MINPRIORITY) {
				printf("(%d) no work\n", rank);
				fflush(stdout);
			}
		}

		if (schedule < MINPRIORITY) {
			processed_actions++;
			batch_processed_actions++;
			TRACING fprintf(logfile, "(%d) POP(%d) \n", rank, schedule);
			PopMessage(&msg, &incoming[schedule]);
			if (latency_on)
				LatencyProcessed(&msg);

			TRACING {
				char ws[MAXLENWEIGHT];
				fprintf(logfile, "-> %s store:", WeightToString(MessageWeight(&msg), ws, sizeof(ws)));
				fprintf(logfile, "%d sign:%d side:%d\n", msg.vsource.sto, msg.vsource.side, msg.side);
				//  printf("(%d) before switch\n",rank);
				fflush(stdout);
			}

			/* processing the message */
			switch (msg.tpy) {
				case EOT_TAG: {
					node *sourceaddress;
					edge e;
					e = msg.vsource;
					if (cold_sink && (e.sto == OUT)) { /* a cold node sends no EOT (h/coldsink.h) */
						ColdSinkEot();
						break;
					}
					sourceaddress = StoreBookedAddress(e.creator, (long)e.source, e.sto);
					EotArrival(sourceaddress, msg.side);
				} break;

				case ADD_REV_TAG:
					RevArrive(&msg);
					break;

				case COLD_TAG:
					/* the node is the source of an edge that points to a cold node (SendColdNotice) */
					if (!cold_sink)
						StoreBookedAddress((msg.vtarget).creator, (long)(msg.vtarget).source, OUT);
					break;

				case ADD_TAG:
				case EOTADD_TAG: {
					node *targetaddress;
					edge e;

					/* the first edge on the rank 0 process correspond to
					 the principal conclusion of the proof net, so it is the
					 starting point of the read_back procedure */

					if (cold_sink && (msg.vtarget.sto == OUT)) { /* the final graph, out of memory */
						if (rank == principal_rank)
							ColdSinkPrincipal(&msg);
						ColdSinkEdge(&msg);
						break;
					}
					targetaddress
					    = StoreBookedAddress((msg.vtarget).creator, (long)(msg.vtarget).source, msg.vtarget.sto);
					if ((rank == principal_rank) && (principal == 0)) {
						principal = targetaddress;
						TRACING printf("(%d) ********** principal port address %p\n", rank, principal);
					};

					int revkeep = RevFilterAdd(&msg, targetaddress);
					e = msg.vsource;

					AddEdge(targetaddress, e.rankpuit, e.source, e.sto, MessageWeight(&msg), e.creator, msg.side, e.side);
					if (revkeep) /* the edge just stored, first of its side (AddEdge) */
						((msg.side == LEFT) ? targetaddress->left.vector : targetaddress->right.vector)->revkeep = 1;

					//		DEBUG       printf("(%d) before combustion\n",rank);
					//		DEBUG       fflush(stdout);
					EdgeArrival(targetaddress, &msg);
					//		DEBUG       printf("(%d) after combustion\n",rank);
					//		DEBUG       fflush(stdout);
					/*		DEBUG Print(G,incoming,edge_compositions);*/
					/*  time(&finaltime); */
				} break;
			} /* END OF SWITCH */
			MessageFreeWeight(&msg);

			WriteStats();

			//  DEBUG  printf("(%d) after switch\n",rank);
			//	  DEBUG  fflush(stdout);

			/*   schedule=0;
			 while (((schedule<MINPRIORITY)&&(!(nhot=BDumpS(&incoming[schedule]))))) schedule++;
			 schedule++;
			 */

			time(&finaltime);

			if (++agg_count >= agg_scan)
			for (h = 0; h < size; h++) {

				/*	            if(outcontrol[h] > 0)  tickcontrol[h]++; */

				tickcontrol[h] += agg_count;
				if (h == size - 1)
					agg_count = 0;

				if ((outcontrol[h] > 0) && (tickcontrol[h] >= maxTick[h])) {
					nc1 = sizeof(int) + outbytes[h];
					packet_action_count = outcontrol[h];

					memcpy((char *)buf[h], (char *)&packet_action_count, sizeof(int));
					/***************** Carlo *******************************/
					nTickSend++;

					/* VAB */

					/*
					 current_rate = (float)outcontrol[h]/(float)maxTick[h];
					 if(last_rate[h] >= current_rate){
					 maxTick[h] -= TICK_MOVE;
					 }
					 else{
					 maxTick[h] += TICK_MOVE;
					 }

					 if(maxTick[h] <= 0) maxTick[h] =1;

					 last_rate[h] = current_rate;

					 */

					current_rate = (float)outcontrol[h] / (float)maxTick[h];

					if ((1.1 * last_rate[h]) <= current_rate) {
						maxTick[h] += TICK_MOVE;
					} else {
						if ((0.9 * last_rate[h]) >= current_rate) {
							maxTick[h] -= TICK_MOVE;
						}
					}

					if (maxTick[h] <= 0)
						maxTick[h] = 1;

					last_rate[h] = current_rate;

					/*MARCO*/
					cumulate_timeout[h] += maxTick[h];
					applicative_msgs[h] += outcontrol[h];
					physical_msgs[h]++;
					global_physical_msgs++;

					/*** SendNum 3 : SEND per TIMEOUT **********************************/
#ifdef _DEBUG
					DEBUG_DISTRIBUTION {
						printf("(%d) before send to %d (messages %d - taglia %d) \n", rank, h, outcontrol[h], nc1);
						fflush(stdout);
					}
#endif

					/* tentative: force a receive step before starting a send */
					/*FunReceiveMessages() ;*/
					if (latency_on)
						LatencySent((char *)buf[h], packet_action_count);
					{
						long long tb = LOOPNOW();

						MPI_Bsend(buf[h], nc1, MPI_CHAR, h, DATA_TAG, MPI_COMM_WORLD);
						if (loopstat_on)
							LoopStatPacket(1, h, packet_action_count, LoopNow() - tb);
					}

#ifdef _DEBUG
					DEBUG_DISTRIBUTION {
						printf("(%d) after send\n", rank);
						fflush(stdout);
					};
#endif
					outcontrol[h] = 0;
					OUTDIRTY_CLEAR(h);
					outbytes[h] = 0;
					tickcontrol[h] = 0;
				}
				/*
				 if(outcontrol[h] == 0) tickcontrol[h]=0;
				 */

			} /* end for */
		} /* END IF SCHEDULE */
	} /*  END of WHILE */

	//  DEBUG  printf("(%d) after while\n",rank);
#ifdef _DEBUG
	fflush(stdout);
#endif
	lt1 = LOOPNOW();

	/* PELCR_LEAN: only the buffers that are not empty, in the same order (at 127 ranks, scanning all of them took
	   0.135 us of every empty iteration, 14.6 s per rank on dd7: agents/MEMORY.md, 2027-01-02) */
	if (lean_on) {
		int w;

		for (w = 0; w < (size + 63) / 64; w++) {
			unsigned long long bits = outdirty[w];

			while (bits) {
				h = w * 64 + __builtin_ctzll(bits);
				bits &= bits - 1;
				if (outcontrol[h] == 0)
					OUTDIRTY_CLEAR(h);
				else if (agg_flush || pending_actions == 0 || die_stop)
					EndOfBatchSend(h);
			}
		}
	} else
	for (h = 0; h < size; h++) {
		/* tickcontrol[h]++;
		 if((outcontrol[h]>0) && (tickcontrol[h]>=maxTick[h])) */

		if (outcontrol[h] > 0 && (agg_flush || pending_actions == 0 || die_stop))
			EndOfBatchSend(h);
	}
	if (loopstat_on)
		ls_batch(batch_processed_actions, lt1 - lt0, LoopNow() - lt1);

	loops++;
}

static void
AggregationSetup(void) {
	const char *v;
	int h, t = TICK;

	if ((v = getenv("PELCR_AGG_SCAN")) != NULL && atoi(v) > 0)
		agg_scan = atoi(v);
	if ((v = getenv("PELCR_AGG_FLUSH")) != NULL)
		agg_flush = atoi(v);
	if ((v = getenv("PELCR_AGG_TICK")) != NULL && atoi(v) > 0)
		t = atoi(v);
	if ((v = getenv("PELCR_AGG_TICK_PER_RANK")) != NULL && atoi(v) && (size > 1))
		t *= (size - 1);
	for (h = 0; h < size; h++)
		maxTick[h] = t;
	agg_count = 0;
	/* PELCR_AGG_WINDOW=n (default AGGREGATIONWINDOW): a buffer toward a process leaves as soon as it holds n
	   messages; 1 sends every message at once, through the same MPI_Bsend (2026-12-30: at 127 ranks a hop of
	   the critical chain waits about half a batch in the buffer, and the packets already hold one or two
	   messages).  To decide whether the aggregation is worth keeping. */
	if ((v = getenv("PELCR_AGG_WINDOW")) != NULL && atoi(v) > 0) {
		for (h = 0; h < size; h++)
			aggregationWindow[h] = atoi(v);
		if (rank == 0)
			printf("(0) a buffer leaves with %d messages (PELCR_AGG_WINDOW)\n", atoi(v));
	}
	if ((v = getenv("PELCR_BATCH")) != NULL && atoi(v) > 0)
		check_ticks = atoi(v);
	latency_on = ((v = getenv("PELCR_LATENCY")) != NULL) && (atoi(v) != 0);
	LoopStatSetup();
	lean_on = ((v = getenv("PELCR_LEAN")) != NULL) && (atoi(v) != 0);
	if (lean_on && rank == 0)
		printf("(0) PELCR_LEAN: a lighter empty iteration of the loop\n");
	if ((rank == 0) && (check_ticks != CHECKTICKS))
		printf("(0) at most %d actions between two looks for messages (PELCR_BATCH)\n", check_ticks);
	if (rank == 0 && (agg_scan != 16 || agg_flush != 1 || t != TICK))
		printf("(0) aggregation: timeouts checked every %d actions, initial timeout %d, buffers sent at the end "
		       "of a batch %s\n", agg_scan, t, agg_flush ? "always" : "only without local work");
	PlacementSetup();
}

/* the settings of the aggregation and of the placement (PELCR_AGG_*, PELCR_PLACE*): a plain run takes them in
   ComputeResult, a backend in ServeLoop (channel.c); before 2026-12-27 the backend never read them */
void
CombustionSetup(void) {
	AggregationSetup();
}

static double compute_start = 0.0, compute_end = 0.0; /* MPI_Wtime around the computation (PrintResult) */

/* Idle time of the process: the iterations of ComputeResult that find no action to process after
   receiving, from the first of them to the next one with work (MPI_Wtime only when the state changes).
   With the queue seen by the processed actions (QueueSample) it tells how much work there was to share
   (2026-12-27: with PELCR_HOLD dd5 and dd6 have a few hundred actions ready at a time at one rank). */
static double idle_time = 0.0, idle_since = 0.0;
static int idle_now = 0;

static void
WorkEndClock(void) {
	int drained = LocalWorkIsDrained();

	if (drained && !work_drained) {
		work_end = MPI_Wtime() - compute_start;
		work_end_protocol = die_send_time + die_poll_time;
		work_end_mpi = mpi_recv_time + mpi_send_time;
	}
	work_drained = drained;
}

static void
IdleClock(void) {
	int idle = (pending_actions == 0) && (local_pending == 0);

	if (idle && !idle_now) {
		idle_since = MPI_Wtime();
		idle_now = 1;
		idle_periods++;
	} else if (!idle && idle_now) {
		idle_time += MPI_Wtime() - idle_since;
		idle_now = 0;
	}
}

void
ComputeResult() {
	printf("(%d) running...\n", rank);
	AggregationSetup();
	ResetDieProtocol();
	compute_start = MPI_Wtime();
	while (!end_computation) {
		if ((maxfires != 0) && (edge_compositions >= maxfires)) {
			if (size == 1)
				break;
			StopComputation();
		}
		maxubound = 1;
		if (!THREAD) {
			double t0;
			long before = processed_actions;
			long long i0 = LOOPNOW(), i1, i2, i3; /* PELCR_LOOPSTAT */

			loop_iterations++;
			UpdateDiePendingLoad();
			t0 = MPI_Wtime();
			FunReceiveMessages();
			mpi_recv_time += MPI_Wtime() - t0;
			i1 = LOOPNOW();
			UpdateDiePendingLoad();
			IdleClock();
			if (pending_actions > 0)
				work_iterations++;
			FunInteraction();
			if (loopstat_on)
				LoopStatMark();
			i2 = LOOPNOW();
			if ((hold_used > 0) && (pending_actions == 0) && (local_pending == 0))
				HoldFlush(); /* PELCR_HOLD: nothing else to do, the kept edges leave */
			i3 = LOOPNOW();
			UpdateDieProtocol();
			WorkEndClock();
			if (loopstat_on)
				LoopStatIteration(processed_actions != before, i0, i0, i1, i2, i3, LoopNow());
		}
		if (THREAD) {
			exit(-1);
			/*
			 pthread_t threadID1, threadID2;
			 pthread_setconcurrency(2);
			 pthread_create(&threadID1, NULL, ThreadReceiveMsgs, NULL);
			 pthread_create(&threadID2, NULL, ThreadInteraction, NULL);

			 pthread_join(threadID1, NULL);
			 pthread_join(threadID2, NULL);
			 */
		}
	};

	compute_end = MPI_Wtime();
	if (idle_now) {
		idle_time += compute_end - idle_since;
		idle_now = 0;
	}
	RecvPostClose(); /* PELCR_RECV_POST: the receives posted in advance, before MPI_Finalize */
	printf("(%d) ...ending\n", rank);
	printf("(%d) read back procedure call \n", rank);
	read_back(principal);
	/* Temporarily skip the final graph dump while validating multi-rank runs. */
	/* OUTPUTFILE Print(G, incoming, 1000000); */
	printf("(%d) starting finalize \n", rank);
}

void
PrintResult() {
	long hot_node_count;
	long cold_node_count;
#if !defined(SOLARIS) && !defined(LINUX)
	int h; /* declared in the blocks of SOLARIS and LINUX below */
#endif

	AttachSingleEotHotNodesToCold();

	hot_node_count = hot_nodes;
	cold_node_count = cold_nodes;

#ifdef SOLARIS
	int lh;
	char *hostname[256], domainname[256];
	char *uid;
	time_t day;
	int h;

	uid = getlogin();
	lh = 30;
	gethostname(hostname, lh);
	lh = 60;
	getdomainname(domainname, lh);
	day = time(NULL);
	printf("user   : %s\n", uid);
	printf("host   : %s\n", hostname);
	printf("domain : %s\n", domainname);
	printf("date   : %s\n", ctime(&day));

#ifdef _DEBUG
	TRACING {
		fprintf(logfile, "user   : %s\n", uid);
		fprintf(logfile, "host   : %s\n", hostname);
		fprintf(logfile, "domain : %s\n", domainname);
		fprintf(logfile, "date   : %s\n", ctime(&day));
#endif
#endif

#ifdef LINUX
		int lh;
		char *hostname[256], domainname[256];
		char *uid;
		time_t day;
		int h;
		uid = getlogin();

		lh = 30;
		gethostname(hostname, (size_t)lh);
		lh = 60;
		getdomainname(domainname, lh);
		day = time(NULL);
		printf("user   : %s\n", uid);
		printf("host   : %s\n", hostname);
		printf("domain : %s\n", domainname);
		printf("date   : %s\n", ctime(&day));

		TRACING {
			fprintf(logfile, "user   : %s\n", uid);
			fprintf(logfile, "host   : %s\n", hostname);
			fprintf(logfile, "domain : %s\n", domainname);
			fprintf(logfile, "date   : %s\n", ctime(&day));
		}
#endif

		printf("(%d) elapsed time        :  %d\n", rank, ((int)finaltime - (int)inittime));
		/* from the start of the distributed computation to its end on this process, as the elapsed time
		   of a frontend measures a term (h/channel.h): the same boundaries, to the millisecond */
		printf("(%d) computation time    :  %.3f s\n", rank, compute_end - compute_start);
		printf("(%d) idle time           :  %.3f s (%.1f %% of the computation)\n", rank, idle_time,
		       (compute_end > compute_start) ? 100.0 * idle_time / (compute_end - compute_start) : 0.0);
		printf("(%d) queue of actions    :  %.1f on average, %ld at most (seen by the processed actions)\n", rank,
		       QueueMean(), queue_max);
		printf("(%d) termination notices :  %ld sent (%ld idle, %ld active), %ld received, %.3f s sending, %.3f s polling; "
		       "%ld idle periods\n", rank, die_sent_idle + die_sent_active + die_sent_other, die_sent_idle, die_sent_active,
		       die_received, die_send_time, die_poll_time, idle_periods);
		printf("(%d) work end            :  %.3f s (last drained after work, %.3f ms before the end; before it %.3f s in the "
		       "termination protocol, %.3f s receiving and sending)\n", rank, work_end,
		       (work_end > 0.0) ? 1e3 * (compute_end - compute_start - work_end) : 0.0, work_end_protocol, work_end_mpi);
		printf("(%d) loop iterations     :  %ld, %ld with actions; %.3f s receiving (FunReceiveMessages), %.3f s sending "
		       "(MPI_Bsend)\n", rank, loop_iterations, work_iterations, mpi_recv_time, mpi_send_time);
		if (loopstat_on) {
			long lc[LOOPSTAT_COUNTERS];
			char who[32];

			LoopStatCounters(lc);
			snprintf(who, sizeof(who), "(%d)", rank);
			LoopStatPrint(who, lc, 1);
		}
		if (latency_on) {
			long lc[LATENCY_COUNTERS];
			char who[32];

			LatencyCounters(lc);
			snprintf(who, sizeof(who), "(%d)", rank);
			LatencyPrint(who, lc);
		}
		printf("(%d) final nodes         :  %d\n", rank, graph_nodes);
		printf("(%d) hot nodes           :  %ld\n", rank, hot_node_count);
		printf("(%d) cold nodes          :  %ld\n", rank, cold_node_count);
		printf("(%d) edge compositions   :  %ld\n", rank, edge_compositions);
		printf("(%d) ADDREV compositions :  %ld\n", rank, addrev_compositions);
		printf("(%d) fires               :  %ld\n", rank, fires);
		printf("(%d) trivial             :  %ld optimized\n", rank, one_optimizations);
		printf("(%d) family reductions   :  %ld\n", rank, family_reductions);
		RevPrintStats();
		PrintMessageStats();
		PrintBookTableStats();
		printf("(%d) EOT                 :  %ld alone, %ld with an edge (EOTADD)\n", rank, eot_alone, eot_with_edge);
		PlacementStats();
		if (HoldOn())
			printf("(%d) PELCR_HOLD          :  %ld edges kept, %ld EOT joined to a kept edge, %ld sends when idle\n",
			       rank, hold_kept, hold_merged, hold_idle);
		printf("(%d) max weight length   :  %ld letters (MAXLETTERS %d), %ld written out\n", rank, max_weight_length, MAXLETTERS, max_weight_expanded);
		printf("(%d) product steps       :  %ld", rank, spec_steps);
		if (SpecOn())
			printf(" (PELCR_SPEC: %ld blocks of w crossed in one step, %ld w in them, %ld blocks stopped by a bang, %ld tried)",
			       spec_blocks, spec_crossed, spec_opened, spec_probes);
		printf("\n");
		if (SafeOn())
			FusedPrintStats();
		printf("(%d) loops               :  %ld\n", rank, lastloop);
		printf("(%d) computing loops     :  %ld\n", rank, computing_loops);
		printf("(%d) idle loops          :  %ld (%ld)\n", rank, lidle, idle);
		printf("(%d) listen loops        :  %ld\n", rank, lbip2);
		printf("(%d) received messages   :  %ld\n", rank, num_receives);
		printf("(%d) unsuccessful tests  :  (eot %d), (add %d)\n", rank, leottest, laddtest);
		printf("(%d) dieflag             :  %d\n", rank, dieflag);

		/* print to stdout all main values on aggragation */

		printf(" (%d) AVERAGE AGGREGATION in RECEIVED MESSAGES: %06.1f\n", rank,
		       (float)((float)aggregation_cumulate / (float)num_receives));
		printf(" (%d) TIMEOUT(max,min,delta) : %06d %06d %06.1f %06.1f\n", rank, MAXTICK, MINTICK, BETATICK, ALPHATICK);
		printf(" (%d) WINDOW(max,min,delta)  : %06d %06d %06.1f %06.1f\n", rank, MAXAWIN, MINAWIN, BETA, ALPHA);
		printf(" (%d) THRESHOLD(left,right)  : %06.1f %06.1f\n", rank, TRHLEFT, TRHRIGHT);
		printf(" (%d) FULLNESS COEFFICIENT   : %06.1f (full physical messages %ld)\n", rank,
		       (float)(nFullSend / (float)global_physical_msgs), nFullSend);

		for (h = 0; h < size; h++) {
			if (h != rank) {
				printf("SEND TO %d : average timeout = %06.1f, average window = %06.1f ,", h,
				       (float)((float)cumulate_timeout[h] / (float)physical_msgs[h]),
				       (float)((float)applicative_msgs[h] / (float)physical_msgs[h]));
				printf("n. physical messages = %ld, n. applicative messages = %ld \n", physical_msgs[h],
				       applicative_msgs[h]);
			};
		};

		TRACING {
			fprintf(logfile, "AVERAGE AGGREGATION in RECEIVED MESSAGES: %f\n\n",
			        (float)((float)aggregation_cumulate / (float)num_receives));

			fprintf(logfile, "TIMEOUT(max,min,delta) : %d %d %f %f\n", MAXTICK, MINTICK, BETATICK, ALPHATICK);
			fprintf(logfile, "WINDOW(max,min,delta) : %d %d %f %f\n", MAXAWIN, MINAWIN, BETA, ALPHA);
			fprintf(logfile, "THRESHOLD(left,right) : %f %f\n", TRHLEFT, TRHRIGHT);
			fprintf(logfile, "FULLNESS COEFFICIENT : %f (full physical messages %ld)\n\n",
			        (float)(nFullSend / (float)global_physical_msgs), nFullSend);

			for (h = 0; h < size; h++) {
				if (h != rank) {
					fprintf(logfile, "SEND TO %d : average timeout = %f, average window = %f ,", h,
					        (float)((float)cumulate_timeout[h] / (float)physical_msgs[h]),
					        (float)((float)applicative_msgs[h] / (float)physical_msgs[h]));
					fprintf(logfile, "n. physical messages = %ld, n. applicative messages = %ld \n", physical_msgs[h],
					        applicative_msgs[h]);
				}
			}

			fprintf(logfile, "(%d) elapsed time         :  %d\n", rank, ((int)finaltime - (int)inittime));
			fprintf(logfile, "(%d) final nodes         :  %d\n", rank, graph_nodes);
			fprintf(logfile, "(%d) hot nodes           :  %ld\n", rank, hot_node_count);
			fprintf(logfile, "(%d) cold nodes          :  %ld\n", rank, cold_node_count);
			fprintf(logfile, "(%d) edge compositions   :  %ld\n", rank, edge_compositions);
			fprintf(logfile, "(%d) ADDREV compositions :  %ld\n", rank, addrev_compositions);
			fprintf(logfile, "(%d) fires                :  %ld\n", rank, fires);
			fprintf(logfile, "(%d) loops                :  %ld\n", rank, lastloop);
			fprintf(logfile, "(%d) computing Loops      :  %ld\n", rank, computing_loops);
			fprintf(logfile, "(%d) idle Loops           :  %ld (%ld)\n", rank, lidle, idle);
			fprintf(logfile, "(%d) listen Loops         :  %ld\n", rank, lbip2);
			fprintf(logfile, "(%d) received messages    :  %d\n", rank, h);
			fprintf(logfile, "(%d) unsuccessful Tests   :  (eot %d), (add %d)\n\n", rank, leottest, laddtest);

			fprintf(logfile, "(%d) logging out -> enter mpi_finalize\n", rank);
			fprintf(logfile, "termination task: rank %d\n", rank);
		}
	}

	void Finally() {

		printf("(%d) logging out -> enter mpi_finalize\n", rank);
		MPI_Finalize();
		printf("(%d) [OK] out from MPI\n", rank);
#ifdef MAIL
		if (rank == 0) {
			system("cat LOGS/run.*.log > LOGS/run.log");
			{
				char command[200];
#ifdef LINUX
				sprintfx(command, "mail -s %s.np%d@%s marco@localhost < LOGS/run.log", infile, size, hostname);
#endif
#ifdef SOLARIS
				sprintf(command, "mailx -s %s.np%d@%s marco@iac.rm.cnr.it < LOGS/run.log", infile, size, hostname);
#endif
				system(command);
				printf("Sent Aknowledgement: %s\n", command);
			};
		};
#endif
		printf("EXIT ...\n\n");
	}

#if MINPRIORITY > 1
	/**************** Scheduler 6/10/2001 *****************************/
	int UpperBound(struct messaggio * m) {
		/* questa funzione calcola una approssimazione del carico esterno
		 prodotto da un certo arco, il valore associato ad un arco e' dato
		 dal numero di archi incidenti con sorgente esterna se l'arco stesso
		 ha sorgente interna ed e' pari al doppio del numero di archi con
		 sorgente esterna se la sorgente dell'arco in arrivo e' esterna */

		int euristic = 0;
		node *targetaddress = NULL;
		edge e;

		targetaddress = StoreBookedAddress((m->vtarget).creator, (long)(m->vtarget).source, m->vtarget.sto);
		e = m->vsource;

		TRACING {
			fprintf(logfile, "(%d) ****** target address = %ld [%p]\n", rank, (long int)targetaddress,
			        (void *)targetaddress);

			//    printf("(%d) target address = %ld [%p]\n", rank,(long int)targetaddress,targetaddress);
			fflush(stdout);
			fflush(logfile);
		}
		if (m->tpy == EOT_TAG) {
			euristic = 0;
			/*printf("eot\n");*/
			/* poiche' il risultato di questa funzione e' normalizzato
			 questo corrisponde ad assegnare la minima priorita',
			 garantisce  l'ordine di processamento tra archi ed eot */
		} else {
			int coeff_locality;

			coeff_locality = !((e.rankpuit) == rank);

			/* l'arco da inserire ha sorgente locale */

			euristic = targetaddress->mu_remote + coeff_locality * targetaddress->mu_local;
			/* calcolo dell'euristica  descritta in Pedicini - Quaglia 2001 */
			/* euristica = (2 r + l) se remoto ed = (r) se locale */

			if (coeff_locality) {

				targetaddress->mu_remote++;
			}

			else
				targetaddress->mu_local++;
			/* incremento delle misure sul nodo target, in questo modo */
			/* vengono conteggiati anche gli archi che sono nelle code e */
			/* che arriveranno prima dell'arco */
		};

		if (maxubound < euristic)
			maxubound = euristic;

		return euristic;
	}
#endif
