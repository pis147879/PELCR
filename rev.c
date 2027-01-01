/* ADDREV: the contraction of the chains of unary edges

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

/* An edge B (v -> n) that arrives at n and is unary is not combusted with its weight: it stays at n
   with weight 1, and (B, ADDREV) is sent to its source v.  The edge of weight 1 composes at n with
   the counter-edges C of B, and the optimization of one moves them to v (c -> v, weight C), on the
   side where the residuals of B would arrive; the true residuals of B do not exist, since B is not
   combusted.  At v, the composition of (B, ADDREV) with an edge A of the other side (present or
   future) only changes the weight of A into BA (first B, then A), and A goes on normally: if it is
   unary too, it stays at v with weight 1 and (BA, ADDREV) goes on to its source.  The counter-edges
   moved to v compose there with BA.  ADDREV reaches v before the counter-edges moved by the edge of
   weight 1 (the messages from a process to another keep their order, as for the EOT).  For this the
   edge of weight 1 is never moved itself by the one-optimization (revkeep, h/graph.h): moved to the
   source c of a counter-edge, its residuals and its EOT would reach v from the process of c, and on
   several processes they could arrive before ADDREV (v removed, or A composed without B).

   The mechanism is not applied when the source or the target of B is cold (the source is then a
   node of the final graph, where the paths between its two out-edges must keep the weight B), to
   the edges whose source is a node of the graph builder, to the residuals that leave their node on
   the RIGHT side (a node holds at most one ADDREV), and to weights longer than PELCR_REV_CAP
   letters (at most MAXLETTERS/2, so that BA fits): the reduction stays the same without it. With the fused
   runs (PELCR_SAFE, h/fused.h) the length is that of the weight written out, so ADDREV decides as without
   them, and the limit can exceed MAXLETTERS/2: only the fused weight has to fit.  Unary:
   B is the only edge of its side of n, which it closes (EOTADD_TAG: no other edge will arrive).
   (B, ADDREV) is kept at v as an edge of its seminode with sign REVSIGN: it sends no EOT, it is
   freed with v, and the read-back, the prints and the cold pass skip it.  On by default since 2026-12-30
   (before, PELCR_REV=1 enabled it); PELCR_REV=0 turns it off. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "h/var.h"

long rev_sent = 0;       /* ADDREV sent */
long rev_applied = 0;    /* weights changed into BA */
long rev_forwarded = 0;  /* edges A that went on with (BA, ADDREV) */
long rev_cold = 0;       /* ADDREV that found its node already cold */
long rev_late_cold = 0;  /* nodes holding an ADDREV that become cold afterwards */
long rev_maxletters = 0; /* the longest weight carried by an ADDREV */
long rev_maxsemi = 0;    /* the most ADDREV held by a seminode */
long rev_toolong = 0;    /* unary edges not optimized: their weight is longer than the limit */
long rev_missed = 0;     /* unary edges known as unary only by a later EOT_TAG: combusted, no ADDREV */

static int rev_enabled = -1;
static int rev_cap = 0;

int
RevEnabled(void) {
	if (rev_enabled < 0) {
		const char *e = getenv("PELCR_REV");
		const char *c = getenv("PELCR_REV_CAP");
		rev_enabled = (e == NULL) ? 1 : (e[0] != '\0' && e[0] != '0'); /* on unless PELCR_REV=0 (or empty) */
		/* the limit to the accumulation of the unary edges: a weight already longer than
		   REVLETTERS letters is no longer optimized (BA must also fit in MAXLETTERS) */
		rev_cap = (c != NULL) ? atoi(c) : REVLETTERS;
		if (rev_cap > MAXLETTERS / 2 && !SafeOn())
			rev_cap = MAXLETTERS / 2; /* with the fused runs only the fused weight has to fit (WeightConcat) */
	}
	return rev_enabled;
}

/* the edges PLUS of a seminode, not counting the ADDREV it holds */
static int
rev_edges(const edge *e) {
	int k = 0;
	for (; e != NULL; e = e->vector)
		k += (e->sign != REVSIGN);
	return k;
}

/* the length of B for rev_cap: its letters, a chain of a repeated unary counting as two (symbolic.c);
   PELCR_RUN_CAP_EXPANDED=1 counts the chain written out, as before the chains (a check of the product:
   the reduction is then the same as without them) */
static int
rev_length(const weight *w) {
	static int expanded = -1;
	if (expanded < 0) {
		const char *e = getenv("PELCR_RUN_CAP_EXPANDED");
		expanded = (e != NULL && e[0] != '\0' && e[0] != '0');
	}
	if (SafeOn() && WeightHasFused(w) && !W_IS_PAIR(w)) {
		/* the length of the weight without fusion (agents/safe-fresh.md, Corollary 1): the runs written
		   out, with the chains a product would have made of them */
		static letter *x = NULL;
		static int xcap = 0;
		int n = WeightXLetters(w);
		if (n > xcap) {
			xcap = n + n / 2 + 8;
			x = realloc(x, (size_t)xcap * sizeof(letter));
			if (x == NULL) {
				fprintf(stderr, "(%d) PELCR: no memory for the length of a fused weight\n", rank);
				exit(-1);
			}
		}
		n = ExpandFused(WLETTERS_C(w), w->n1, x, xcap);
		n = CompressWord(x, n);
		return expanded ? WordExpandedLength(x, n) : n;
	}
	return expanded ? WeightExpandedLength(w) : W_NLETTERS(w);
}

static int
rev_eligible(int creator, int sourceside, int sourcesto, const node *n, const weight *w, int unary) {
	if (!(unary && (creator != size) && (sourceside == LEFT) && (sourcesto != OUT) && (n->sto != OUT)
	      && !WeightIsOne(w)))
		return 0;
	if (rev_length(w) > rev_cap) { /* the weight is already too long: no more optimization */
		rev_toolong++;
		return 0;
	}
	return 1;
}

/* the ADDREV of an edge (source given by its fields, target n on side tside) with weight w: to
   the source of the edge, where it arrives on the side the edge leaves from */
static void
rev_send(int rk, int creator, node *source, int sto, int sside, const struct messaggio *mt, const node *n,
         int tside, const weight *w) {
	struct messaggio r;

	memset(&r, 0, sizeof(r));
	r.tpy = ADD_REV_TAG;
	r.sender_load = incoming_actions_snapshot;
	r.vtarget.rankpuit = rk;
	r.vtarget.creator = creator;
	r.vtarget.source = source;
	r.vtarget.sto = sto;
	r.side = sside;
	r.vsource.rankpuit = rank;
	r.vsource.creator = mt->vtarget.creator;
	r.vsource.source = mt->vtarget.source;
	r.vsource.sto = n->sto;
	r.vsource.side = tside;
	MessageSetWeight(&r, w); /* r.wlong is NULL (memset) */
	PushMessage(&r);
	rev_sent++;
	if (W_NLETTERS(w) > rev_maxletters)
		rev_maxletters = W_NLETTERS(w);
}

/* an edge arrives at n (ADD_TAG), before it is stored: the ADDREV of n on the other side change its
   weight (in their order of arrival: the list keeps the last one first), then a unary edge stays
   with weight 1 and its ADDREV goes to its source.  The result is 1 when the edge stays: the caller
   marks it (revkeep), and the one-optimization never moves it to another node, because its EOT and
   its residuals must reach the source after the ADDREV, from this process (messages between two
   processes keep their order; moved, they would leave from the process of another node). */
int
RevFilterAdd(struct messaggio *m, node *n) {
	edge *revs[64], *e;
	int k, nr = 0;
	wbuf t;

	if (!RevEnabled())
		return 0;
	for (e = (m->side == LEFT) ? n->right.vector : n->left.vector; e != NULL; e = e->vector)
		if (e->sign == REVSIGN) {
			if (nr == 64) {
				fprintf(stderr, "(%d) PELCR: more than 64 ADDREV on a seminode\n", rank);
				exit(-1);
			}
			revs[nr++] = e;
		}
	for (k = nr - 1; k >= 0; k--) {
		WeightConcat(&revs[k]->weight, MessageWeight(m), &t.h);
		MessageSetWeight(m, &t.h);
		rev_applied++;
		addrev_compositions++;
	}
	/* the present storage of the source, when it is a node of this process created here (its
	   address is then a pointer: StoreBookedAddress), else the one the message carries */
	/* unary: the edge is the last one of its side (EOTADD_TAG) and the side has no other edge */
	if (rev_eligible(m->vsource.creator, m->vsource.side,
	                 (m->vsource.sto != OUT && m->vsource.creator == rank && m->vsource.rankpuit == rank)
	                     ? ((node *)m->vsource.source)->sto
	                     : m->vsource.sto, /* a cold source stays cold (and may be a key, h/coldsink.h) */
	                 n, MessageWeight(m),
	                 (m->tpy == EOTADD_TAG) && (rev_edges((m->side == LEFT) ? n->left.vector : n->right.vector) == 0))) {
		rev_send(m->vsource.rankpuit, m->vsource.creator, m->vsource.source, m->vsource.sto, m->vsource.side, m, n,
		         m->side, MessageWeight(m));
		WeightSetOne(&t.h);
		MessageSetWeight(m, &t.h);
		return 1;
	}
	return 0;
}

/* the edge p of the list *pp gets the weight w (its letters follow the edge: a new edge) */
static edge *
rev_reweight(edge **pp, edge *p, const weight *w) {
	edge *q;
	for (; *pp != NULL && *pp != p; pp = &(*pp)->vector)
		;
	if (*pp == NULL)
		return p;
	q = NewReferenceLetters(W_NLETTERS(w));
	q->vector = p->vector;
	q->source = p->source;
	q->sto = p->sto;
	q->sign = p->sign;
	q->side = p->side;
	q->rankpuit = p->rankpuit;
	q->creator = p->creator;
	q->revkeep = p->revkeep;
	WeightCopy(&q->weight, w);
	*pp = q;
	free(p);
	return q;
}

/* (B, ADDREV) arrives at v: it becomes an edge of v (sign REVSIGN) on the side B leaves from, the
   side of the residuals of B; its composition with the edges A of the other side changes their
   weight into BA, and A goes on: if it is unary it stays with weight 1 and (BA, ADDREV) goes on */
void
RevArrive(struct messaggio *m) {
	node *v = StoreBookedAddress(m->vtarget.creator, (long)m->vtarget.source, m->vtarget.sto);
	seminode *sv = (m->side == LEFT) ? &v->left : &v->right;
	seminode *so = (m->side == LEFT) ? &v->right : &v->left;
	edge *r, *p;

	if (v->sto == OUT)
		rev_cold++;
	r = NewReferenceLetters(W_NLETTERS(MessageWeight(m)));
	WeightCopy(&r->weight, MessageWeight(m));
	r->source = m->vsource.source;
	r->creator = m->vsource.creator;
	r->rankpuit = m->vsource.rankpuit;
	r->sto = m->vsource.sto;
	r->side = m->vsource.side;
	r->sign = REVSIGN;
	r->vector = sv->vector;
	sv->vector = r;
	graph_edges++;
	{
		long k = 0;
		for (p = sv->vector; p != NULL; p = p->vector)
			k += (p->sign == REVSIGN);
		if (k > rev_maxsemi)
			rev_maxsemi = k;
	}

	for (p = so->vector; p != NULL; p = p->vector) {
		wbuf t;
		int keep = 0;
		if (p->sign == REVSIGN)
			continue;
		WeightConcat(&r->weight, &p->weight, &t.h);
		rev_applied++;
		addrev_compositions++;
		/* unary: the side of p is complete and has only p; p not discharged yet (it can still be
		   composed: its EOT has not been sent) */
		if (rev_eligible(p->creator, p->side, p->sto, v, &t.h,
		                 (p->sign == PLUS) && (so->eot == 1) && (rev_edges(so->vector) == 1))) {
			struct messaggio a;
			memset(&a, 0, sizeof(a));
			a.vtarget.creator = rank;
			a.vtarget.source = v;
			rev_send(p->rankpuit, p->creator, p->source, p->sto, p->side, &a, v, (m->side == LEFT) ? RIGHT : LEFT, &t.h);
			rev_forwarded++;
			WeightSetOne(&t.h);
			keep = 1;
		}
		p = rev_reweight(&so->vector, p, &t.h);
		if (keep) /* its source waits for (BA, ADDREV): see RevFilterAdd */
			p->revkeep = 1;
	}
}

/* An EOT_TAG arrives on the side side of the hot node n (statistics, called before the EOT is
   counted).  If the side holds one edge only and that edge would have been eligible, it was unary
   but it came as ADD_TAG, its EOT not yet known at its source: it was combusted with its weight, and
   the ADDREV that an EOTADD_TAG would have allowed did not happen (rev_missed).  Whether the EOT
   travels with the last edge (Discharge in combustion.c) depends on the order in which the source
   received its own edges, so this counts how much ADDREV depends on that order. */
void
RevNoteEot(const node *n, int side) {
	const seminode *s = (side == LEFT) ? &n->left : &n->right;
	const edge *e, *only = NULL;
	int k = 0;

	if (!RevEnabled() || (n->sto == OUT) || (s->eot != 0))
		return;
	for (e = s->vector; e != NULL; e = e->vector)
		if (e->sign != REVSIGN) {
			only = e;
			k++;
		}
	if ((k == 1) && !only->revkeep && (only->creator != size) && (only->side == LEFT) && (only->sto != OUT)
	    && !WeightIsOne(&only->weight) && (rev_length(&only->weight) <= rev_cap))
		rev_missed++;
}

/* the counters of ADDREV of a term in the backend (channel.c), then zero */
void
RevTermCounters(long *c) {
	c[0] = rev_sent;
	c[1] = rev_forwarded;
	c[2] = rev_missed;
	c[3] = rev_toolong;
	rev_sent = rev_applied = rev_forwarded = rev_cold = rev_late_cold = rev_toolong = rev_missed = 0;
}

/* AttachNodeToCold: a node that holds an ADDREV becomes cold (statistics) */
void
RevNoteCold(node *v) {
	edge *e;
	for (e = v->left.vector; e != NULL; e = e->vector)
		if (e->sign == REVSIGN) {
			rev_late_cold++;
			return;
		}
	for (e = v->right.vector; e != NULL; e = e->vector)
		if (e->sign == REVSIGN) {
			rev_late_cold++;
			return;
		}
}

void
RevPrintStats(void) {
	if (RevEnabled())
		printf("(%d) ADDREV              :  %ld sent, %ld weights changed, %ld forwarded, %ld at cold nodes, "
		       "%ld become cold later, longest %ld letters, at most %ld on a seminode, %ld not done (weight longer "
		       "than %d letters), %ld missed (unary known only by a later EOT)\n",
		       rank, rev_sent, rev_applied, rev_forwarded, rev_cold, rev_late_cold, rev_maxletters, rev_maxsemi,
		       rev_toolong, rev_cap, rev_missed);
}
