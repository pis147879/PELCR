/* Manager for distribution of workload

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
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int KnownProcessLoad[MAXNPROCESS];

void
ResetLightProcessPolicy(void) {
	int h;

	for (h = 0; h < MAXNPROCESS; h++) {
		KnownProcessLoad[h] = 0;
		TempProcess[h] = 0;
	}
}

static int
CurrentProcessLoad() {
	return incoming_actions_snapshot;
}

static void
RememberProcessLoad(int process, int load) {
	if ((process < 0) || (process >= size))
		return;

	TempProcess[process] = load;
	KnownProcessLoad[process] = 1;
}

static int
DrainModeIsGeneralized(int local_load) {
	int h;
	int known = 0;
	int low = 0;

	for (h = 0; h < size; h++) {
		int load;
		int known_process = KnownProcessLoad[h];

		if (h == rank) {
			known_process = 1;
			load = local_load;
		} else {
			load = TempProcess[h];
		}

		if (!known_process)
			continue;

		known++;
		if (load < DRAIN_LOAD_THRESHOLD)
			low++;
	}

	return (known * 2 >= size) && (low * 2 >= size)
	    && (low * DRAIN_LOW_FRACTION_DEN >= known * DRAIN_LOW_FRACTION_NUM);
}

static int
RankZeroCanDrain(int local_load) {
	if (rank == 0)
		return local_load < DRAIN_LOAD_THRESHOLD;

	return KnownProcessLoad[0] && (TempProcess[0] < DRAIN_LOAD_THRESHOLD);
}

int
NouvelleReservation(int dest) {
	TableProcess[dest] = TableProcess[dest] + 1;
	return TableProcess[dest];
}

void
SendCreateNewNode(int dest, int sto, edge *nS) {
	if ((dest == rank) && (sto == IN)) {
		nS->source = CreateNewNode(G.hot);
		G.hot = nS->source;
		hot_nodes++;
		nS->source->sto = IN;
		nS->rankpuit = rank;
		nS->creator = rank;
		nS->sto = IN;
#ifdef _DEBUG
		DEBUG_DISTRIBUTION fprintf(logfile, "IN) AutoREF: [%p] created\n", nS->source);
#endif
	} else if ((dest == rank) && (sto == OUT) && cold_sink) {
		/* the cold graph is out of memory (h/coldsink.h): a key, never dereferenced */
		nS->source = (node *)ColdSinkNewKey();
		nS->rankpuit = rank;
		nS->creator = rank;
		nS->sto = OUT;
	} else if ((dest == rank) && (sto == OUT)) {
		nS->source = CreateNewNode(G.cold);
		G.cold = nS->source;
		cold_nodes++;
		nS->source->sto = OUT;
		nS->rankpuit = rank;
		nS->creator = rank;
		nS->sto = OUT;
#ifdef _DEBUG
		DEBUG_DISTRIBUTION fprintf(logfile, "OUT) AutoREF: [%p] created\n", nS->source);
#endif
	} else {
		nS->rankpuit = dest;
		nS->creator = rank;
		nS->sto = sto;
		nS->source = (node *)(long)NouvelleReservation(dest);
#ifdef _DEBUG
		DEBUG_DISTRIBUTION {
			if (sto == OUT)
				fprintf(logfile, "OUT)");
			else
				fprintf(logfile, "IN)");
			fprintf(logfile, " BOOK((%d),(%d", dest, rank);
			fprintf(logfile, " %ld[%p]))\n", (long)nS->source, nS->source);
		}
#endif
	}
	return;
}

/*
int
SendLightProcess() {
	return LightProcess(rank);
}

int
LightProcess(int dest) {
	static int min = 1;

	min++;
	if (TempProcess[min % size] >= graph_nodes) {
		return rank;
	} else {
		return min % size;
	}
}

int
LightProcess2(int dest) {
	static int min = 1;

	min++;

	if (TempProcess[min % size] >= graph_nodes) {
		return rank;
	} else {
		return min % size;
	};
}

int
LightProcess3(int dest) {
	static int min = 1;

	min++;

	if (TempProcess[min % size] >= nhot) {
		return rank;
	} else {
		return min % size;
	};
}
*/

/*
  int LightProcess4(dest)
  int dest;
  {
  if(TempProcess[lightprocess]>=nhot)
  {return rank;}
  else
  {
  return lightprocess;
  };
  }
*/

/*
int
LightProcess5(int dest) {
	static int index = 0;
	int lightprocess;

	lightprocess = index;
	if ((++index) >= size)
		index = 0;

	return lightprocess;
}

int
LightProcess6(int dest) {
	static int min = 1;

	min++;

	return min % size;
}
*/

int
LightProcess7(int dest) {
	static int min = 1;
	int candidate;
	int local_load;
	int drain_mode;

	min++;
	candidate = min % size;
	local_load = CurrentProcessLoad();
	RememberProcessLoad(rank, local_load);
	drain_mode = DrainModeIsGeneralized(local_load);

	if (drain_mode && RankZeroCanDrain(local_load)) {
		if (rank == 0) {
			if (local_load < DRAIN_LOAD_THRESHOLD)
				return rank;
		} else if (local_load < DRAIN_LOAD_THRESHOLD) {
			return 0;
		}
	}

	/*  if(((float)TempProcess[min%size])>=((float)1.1*nhot)) */

	/* if (TempProcess[min % size] >= (fra_hot - 20)) { */
	if (TempProcess[candidate] >= (local_load - DRAIN_LOAD_MARGIN)) {
		return rank;
	} else {
		return candidate;
	};
}

/* Placement of the nodes created by a combustion (2026-12-19).
   The two edges of the new node go anyway to the ranks of the sources of the two composed edges; the
   rank of the node decides where the residuals that point to it will travel later. LightProcess7 takes
   a round-robin rank whenever it looks less loaded, so almost every new edge crosses the ranks (about
   1.8 remote actions per composition from 16 ranks up). LightProcess9 puts the node on the rank of one
   of the two sources (here, if one of them is here), and on the round-robin rank only when that rank is
   known to have less than place_ratio percent of the local load: the work moves only toward ranks that
   are clearly less loaded. Keeping every node here would put all the work on one rank.
   iulia: dd5 without ADDREV at 128 ranks 84.7 -> 37.8 s; dd6 with ADDREV at 128 ranks 5529 -> 3529 s,
   at 256 hardware threads 2143 s.
   PELCR_PLACE=0 gives back LightProcess7 (with its drain mode); PELCR_PLACE_RATIO sets place_ratio. */
static int place_policy = 1, place_ratio = 50;

/* PELCR_PLACE=2, systolic placement (experimental, 2026-12-27): each rank alternates, on its own clock
   (the new nodes it places, no global phase), a keep phase of systole_keep nodes, all near one of their
   sources as in LightProcess9 without its round-robin branch, and a spread phase of systole_spread nodes,
   all to one rank: the least loaded rank at the start of the phase (a rank not heard from counts as idle),
   if it is known to have less than place_ratio percent of the local load (otherwise the spread phase keeps them near their sources too).
   The nodes of a spread phase go together.  PELCR_SYSTOLE=keep:spread[:h] (default 1000:100; with h the keep
   phase places the node here).  Cloud, dd6 with PELCR_HOLD (remote records per composition / most loaded
   rank over the mean) at NP 2, 4, 8: LightProcess9 0.43/1.00, 0.64/1.02, 0.69/1.09; 1000:1000 0.28/1.11,
   0.43/1.22, 0.49/1.79; 1000:100 0.11/1.87, 0.08/3.81, 0.10/7.43: a moved node is fed by the combustions
   at its sources, which stay where they are, so rare spread phases leave the work on its rank. */
static long systole_keep = 1000, systole_spread = 100, systole_clock = 0, systole_moved = 0, systole_bursts = 0;
static int systole_target = -1, systole_here = 0;

/* PELCR_PLACE=3, placement by phases (experimental, 2026-12-27, Marco's design).  Each rank follows its own
   queue of pending actions with a moving average (exponential, weight phase_ema percent), sampled every
   phase_window nodes that it places; the growth of a window is compared with the previous one, relative
   to the average (plus PHASE_FLOOR actions).  No global phase: each rank decides by its own queue.
   EXPAND  the average grows by more than phase_up percent: the new nodes go round robin.
   KEEP    the average is stable: the new nodes stay near one of their sources, as in LightProcess9 without
           its round-robin branch (PELCR_PHASE_KEEP=here: on this rank; it gives more remote messages, since
           the edges toward a new node come from the combustions at its sources).
           It grows again by more than phase_up percent: EXPAND.  It falls by more than phase_down percent
           (the work slows down): PROBE.
   PROBE   phase_probe windows in round robin; then, if the average is above its value at the start of
           the probe, KEEP (and EXPAND at the next window if it grows fast); if not, FINAL when the average
           is below phase_final percent of the highest average of this rank (the tail of the term),
           otherwise KEEP again.  (A probe alone almost always fails: round robin sends the new nodes away,
           so the local queue does not grow even when the term is still expanding.)
   FINAL   every new node stays here until the end of the term.
   PELCR_PHASES=window:ema:up:down:probe[:final] (default 1000:25:10:10:2:25); PELCR_PHASE_TRACE=k prints the
   average every k windows.  Cloud, dd6 with PELCR_HOLD at NP 2-8 (one effective core: counts, not times):
   every rank enters FINAL after 2-15% of its nodes; with PELCR_HOLD the queue is small (tens to hundreds
   of actions) and jumps within a window, so it does not show the growth of the nodes. */
enum { PH_EXPAND, PH_KEEP, PH_PROBE, PH_FINAL, PH_N };
static const char *phase_name[PH_N] = {"expand", "keep", "probe", "final"};
#define PHASE_FLOOR 100.0
static long phase_window = 1000, phase_ema = 25, phase_up = 10, phase_down = 10, phase_probe = 2, phase_final = 25;
static int phase_keep_source = 1, phase = PH_KEEP, phase_rr = 0, phase_trace = 0;
static long phase_clock = 0, phase_probe_left = 0, phase_nodes[PH_N], phase_windows[PH_N], phase_changes = 0,
            phase_final_at = -1;
static double phase_avg = 0.0, phase_avg_prev = 0.0, phase_probe_base = 0.0, phase_avg_max = 0.0;

void
PlacementSetup(void) {
	const char *v;

	if ((v = getenv("PELCR_PLACE")) != NULL)
		place_policy = atoi(v);
	if ((v = getenv("PELCR_PLACE_RATIO")) != NULL && atoi(v) > 0)
		place_ratio = atoi(v);
	if ((v = getenv("PELCR_SYSTOLE")) != NULL) {
		long k = 0, sp = 0;
		char mode = 0;
		if (((sscanf(v, "%ld:%ld:%c", &k, &sp, &mode) >= 2) || (sscanf(v, "%ld,%ld", &k, &sp) == 2)) && (k >= 0) && (sp >= 0) && (k + sp > 0)) {
			systole_keep = k;
			systole_spread = sp;
			systole_here = (mode == 'h'); /* keep:spread:h, the keep phase places the node here */
		}
	}
	if ((v = getenv("PELCR_PHASES")) != NULL) {
		long w = 0, e = 0, u = 0, d = 0, pr = 0, f = phase_final;
		if ((sscanf(v, "%ld:%ld:%ld:%ld:%ld:%ld", &w, &e, &u, &d, &pr, &f) >= 5) && (w > 0) && (e > 0) && (e <= 100) &&
		    (u >= 0) && (d >= 0) && (pr > 0) && (f >= 0) && (f <= 100)) {
			phase_final = f;
			phase_window = w;
			phase_ema = e;
			phase_up = u;
			phase_down = d;
			phase_probe = pr;
		}
	}
	if ((v = getenv("PELCR_PHASE_TRACE")) != NULL)
		phase_trace = atoi(v); /* print the moving average every phase_trace windows */
	if ((v = getenv("PELCR_PHASE_KEEP")) != NULL)
		phase_keep_source = (strcmp(v, "here") != 0);
	if (rank == 0 && (place_policy == 0 || place_policy >= 2 || place_ratio != 50))
		printf("(0) placement of the new nodes: %s, ratio %d %%\n",
		       (place_policy == 3) ? "phases" : ((place_policy == 2) ? "systolic" :
		       (place_policy ? "LightProcess9" : "LightProcess7")), place_ratio);
	if (rank == 0 && place_policy == 3)
		printf("(0) placement by phases: window %ld nodes, average %ld %%, up %ld %%, down %ld %%, probe %ld windows, final below %ld %% of the peak, keep %s\n",
		       phase_window, phase_ema, phase_up, phase_down, phase_probe, phase_final, phase_keep_source ? "near a source" : "here");
	if (rank == 0 && place_policy == 2)
		printf("(0) systolic placement: keep %ld nodes near a source, then spread %ld to the least loaded rank\n",
		       systole_keep, systole_spread);
}

void
PlacementStats(void) {
	int h;

	if (place_policy == 2)
		printf("(%d) systolic placement :  %ld nodes moved in %ld spread phases\n", rank, systole_moved, systole_bursts);
	if (place_policy == 3) {
		printf("(%d) placement by phases:", rank);
		for (h = 0; h < PH_N; h++)
			printf(" %s %ld nodes %ld windows,", phase_name[h], phase_nodes[h], phase_windows[h]);
		printf(" %ld changes, final from node %ld, last phase %s\n", phase_changes, phase_final_at, phase_name[phase]);
	}
}

static void
phase_set(int p) {
	if (p != phase)
		phase_changes++;
	if ((p == PH_FINAL) && (phase != PH_FINAL))
		phase_final_at = phase_clock;
	phase = p;
}

/* every phase_window nodes: the moving average of the pending actions and the change of phase */
static void
phase_sample(void) {
	double g;

	phase_avg += (CurrentProcessLoad() - phase_avg) * (double)phase_ema / 100.0;
	if (phase_avg > phase_avg_max)
		phase_avg_max = phase_avg;
	g = 100.0 * (phase_avg - phase_avg_prev) / (phase_avg_prev + PHASE_FLOOR);
	phase_windows[phase]++;
	switch (phase) {
	case PH_EXPAND:
		if (g <= phase_up)
			phase_set(PH_KEEP);
		break;
	case PH_KEEP:
		if (g > phase_up)
			phase_set(PH_EXPAND);
		else if (g < -phase_down) {
			phase_set(PH_PROBE);
			phase_probe_left = phase_probe;
			phase_probe_base = phase_avg;
		}
		break;
	case PH_PROBE:
		if (--phase_probe_left <= 0)
			phase_set(((phase_avg > phase_probe_base) || (phase_avg * 100.0 >= phase_avg_max * (double)phase_final))
			          ? PH_KEEP : PH_FINAL);
		break;
	default:
		break;
	}
	phase_avg_prev = phase_avg;
	if (phase_trace && ((phase_clock / phase_window) % phase_trace == 0)) {
		static long last_c = 0;
		static double last_t = 0.0;
		double t = MPI_Wtime();
		printf("(%d) PHASETRACE node %ld load %d avg %.1f peak %.1f growth %.1f phase %s pending %d nodes %d comp %ld dt %.4f held %ld\n",
		       rank, phase_clock, CurrentProcessLoad(), phase_avg, phase_avg_max, g, phase_name[phase], pending_actions,
		       graph_nodes, edge_compositions - last_c, t - last_t, hold_used);
		last_c = edge_compositions;
		last_t = t;
	}
}

static int near_a_source(edge *XI, edge *XJ);

static int
LightProcessPhases(edge *XI, edge *XJ) {
	int p;

	if ((++phase_clock % phase_window) == 0)
		phase_sample();
	p = phase;
	phase_nodes[p]++;
	if ((p == PH_EXPAND) || (p == PH_PROBE)) {
		phase_rr = (phase_rr + 1) % size;
		return phase_rr;
	}
	return phase_keep_source ? near_a_source(XI, XJ) : rank;
}

static int
near_a_source(edge *XI, edge *XJ) {
	int c;

	if ((XI->rankpuit == rank) || (XJ->rankpuit == rank))
		return rank;
	c = (edge_compositions & 1) ? XI->rankpuit : XJ->rankpuit;
	return ((c >= 0) && (c < size)) ? c : rank;
}

static int
LightProcessSystolic(edge *XI, edge *XJ) {
	long t = systole_clock++ % (systole_keep + systole_spread);
	int h, k, local_load;

	if (t < systole_keep)
		return systole_here ? rank : near_a_source(XI, XJ);
	if (t == systole_keep) { /* start of a spread phase: choose its rank */
		local_load = CurrentProcessLoad();
		systole_target = -1; /* a rank not heard from yet counts as idle (load 0), as in LightProcess9 */
		for (k = 1; k < size; k++) {
			h = (rank + systole_bursts + k) % size; /* rotating start: ties go round */
			if ((systole_target < 0) || (TempProcess[h] < TempProcess[systole_target]))
				systole_target = h;
		}
		if ((systole_target >= 0) && !((local_load > DRAIN_LOAD_MARGIN) &&
		    ((long)TempProcess[systole_target] * 100 < (long)local_load * place_ratio)))
			systole_target = -1;
		if (systole_target >= 0)
			systole_bursts++;
	}
	if (systole_target < 0)
		return systole_here ? rank : near_a_source(XI, XJ);
	systole_moved++;
	return systole_target;
}

int
LightProcess9(int dest, edge *XI, edge *XJ) {
	static int min = 1;
	int candidate;
	int local_load;
	int c;

	if (place_policy == 0)
		return LightProcess7(dest);
	if (place_policy == 2)
		return LightProcessSystolic(XI, XJ);
	if (place_policy == 3)
		return LightProcessPhases(XI, XJ);

	min++;
	candidate = min % size;
	local_load = CurrentProcessLoad();
	if ((candidate != rank) && (local_load > DRAIN_LOAD_MARGIN) &&
	    ((long)TempProcess[candidate] * 100 < (long)local_load * place_ratio))
		return candidate;

	if ((XI->rankpuit == rank) || (XJ->rankpuit == rank))
		return rank;
	c = (edge_compositions & 1) ? XI->rankpuit : XJ->rankpuit;
	return ((c >= 0) && (c < size)) ? c : rank;
}

/*
int
LightProcess8(int dest) {
	static int min = 1;
	static int flag = 0;
	int selected;

	if (flag < BURST) {
		flag++;
		return min % size;
	} else {
		flag = 0;
		selected = min;
		min++;
		return selected % size;
	};
}
*/

void
buf_flush() {
	/* qui viene replicata l'analisi sulla priorita' del messaggio*/
	int i;
#if MINPRIORITY > 1
	int priority, ub;
#endif
	struct messaggio *m;

	for (i = 0; i < local_pending; i++) {
		m = (struct messaggio *)(buf[rank] + (i * sizeof(struct messaggio)));
#if MINPRIORITY > 1
		ub = UpperBound(m);
		priority = floor((MINPRIORITY - 1) * (1 - (float)ub / (float)maxubound));

		//      DEBUG      printf("(%d) upperbound function %d ; max =%d ",rank ,ub,maxubound);
		//      DEBUG      printf("(%d):: priority %d\n", rank, priority);

		PushIncomingMessage(priority, m);
#else
		PushIncomingMessage(0, m);
#endif

		/*
	  printf("STACK DUMP(%d-%d)\n",l->first,l->last);
	  fflush(stdout);
		*/

#ifdef _DEBUG
		DEBUG_DISTRIBUTION {
			//    printf("\nSTACK DUMP(%d-%d)\n",l->first,l->last);
			fflush(stdout);
		};
#endif
	}

	local_pending = 0;
}

/* the first message of a queue, taken out without being processed: a run stopped by -fires on
   several processes drains its channels before the end (StopComputation in combustion.c), and
   its queued messages stay unprocessed as in a run on one process */
void
DropMessage(struct mbuffer *l) {
	if (l->first == l->last)
		return;
	InCounter[(l->stack[l->first]).sender]++;
	MessageFreeWeight(&l->stack[l->first]);
	l->first = (l->first + 1) % l->capacity;
	pending_actions--;
}

void
PopMessage(struct messaggio *m, struct mbuffer *l) {
	int i, k;

	if (l->first == l->last) {
		printf("Pop from empty buffer\n Abort\n");
		exit(-1);
	}
	i = l->first;
	memcpy((char *)m, (char *)(&(l->stack[i])), sizeof(struct messaggio));
	/*
	  if(m->timestamp!= (timestamp+1)) {
	  printf("sequence error\n");
	  exit(-1);
	  }
	*/
	InCounter[m->sender]++;
	if (m->sender != rank) {
		RememberProcessLoad(m->sender, m->sender_load);
		if (m->sender_load < TempProcess[lightprocess])
			lightprocess = m->sender;
	}
	l->first = (l->first + 1) % l->capacity;

	/* the external letters: the string form wrote the new index with sprintf(&X[4], "%d)", ..),
	   which also cut the weight after the letter (WeightSetXAndTruncate) */
	if ((k = WeightFindX(MessageWeight(m), FUNC)) >= 0) {
		int indice = (int)XL_VALUE(WLETTERS(MessageWeight(m))[k]), i;

		if (m->funWhich == EXT) {
			WeightSetXAndTruncate(MessageWeight(m), k, XAddFun(indice, m->funWait));

			for (i = 0; i < m->funWait - 1; i++)
				pelcr_value_from_wire(&f[fcounter].s[i], m->funArgs[i]);
		} else {
			if (indice > findex)
				findex = indice;
			f[indice].wait = m->funWait;
			f[indice].narg = m->funNarg;
			f[indice].type = m->funType;
			f[indice].which = m->funWhich;
			for (i = 0; i < m->funWait - 1; i++)
				pelcr_value_from_wire(&f[indice].s[i], m->funArgs[i]);
			switch (m->funWhich) {
				case SUCC:
					f[indice].fun = pelcr_succ;
					break;
				case ADD:
					f[indice].fun = pelcr_add;
					break;
				case PRED:
					f[indice].fun = pelcr_pred;
					break;
				case MULT:
					f[indice].fun = pelcr_mult;
					break;
				case AND:
					f[indice].fun = pelcr_and;
					break;
				case NOT:
					f[indice].fun = pelcr_not;
					break;
				case ISZERO:
					f[indice].fun = pelcr_iszero;
					break;
				case GREATER:
					f[indice].fun = pelcr_great;
					break;
			}
		}
	} else if ((k = WeightFindX(MessageWeight(m), KONST)) >= 0) {
		SetNextKIndex();
		WeightSetXAndTruncate(MessageWeight(m), k, kindex);
		k_type[kindex] = m->funType;
		pelcr_value_from_wire(&k_value[kindex], m->funValue);
		k_refs[kindex]++;
	}

	pending_actions--;
	return;
}

/* PushMessage: the message goes to its process (push_now below), unless PELCR_HOLD keeps it a while.
   push_now: to the queue of this process, or as a record (h/message.h) in the aggregation buffer of
   another one.  A message whose weight is allocated is pushed once: the copy in the queue, the
   record, or the kept copy (PELCR_HOLD) takes its weight. */

/* PELCR_HOLD: hold the last edge toward each seminode (2026-12-27; on by default since 2026-12-30, after the general
   test on iulia and test_classes on godel; PELCR_HOLD=0 turns it off).
   A unary edge B (v -> n) is contracted by ADDREV only when it arrives at n as EOTADD_TAG, its EOT
   with it (rev.c, RevFilterAdd).  Its source attaches the EOT to an edge only within the combustion
   that discharges it (Discharge in combustion.c); an edge sent by an earlier combustion, or an EOT
   that comes from the other side (DischargeSide), travels alone, and the unary edge is combusted with
   its weight: on dd5 at one rank 8.2 M unary edges are known only by such a later EOT, against 1.5 M
   ADDREV (rev_missed).  Which of the two happens depends on the order in which the source received
   its edges.  With this policy a process keeps back the last ADD_TAG toward each seminode (target
   node and side) that is hot and in this backend: the next ADD toward the same seminode sends it
   (and is kept in its place), an EOT_TAG toward it rides on it (EOTADD_TAG, the EOT of the last edge
   sent toward a seminode, as in Discharge), any other message toward it sends it first.  So the
   messages toward each seminode leave in the same order as before; only the moment changes, and an
   EOT joins the edge just before it.  Nothing else is reordered: ADDREV, EOT and edges toward the
   same seminode keep their order (rev.c needs it), and messages toward the frontend (h/channel.h) or
   toward cold nodes are never kept.  A process sends all it keeps when it has nothing else to do
   (HoldFlush, called by the loops when idle), so no edge waits for an EOT that depends on it; the
   end of a plain run counts the kept edges as pending work (OutgoingPendingCount). */
static int hold_on = -1;
typedef struct hold_slot {
	struct messaggio m;
	int used;
} hold_slot;
static hold_slot *hold_tab = NULL;
static long hold_cap = 0;
long hold_used = 0;
/* the slots that took an edge since the last HoldFlush (2026-12-30): HoldFlush visits them and not the whole
   table, which grows with the most edges ever kept and never shrinks.  At 127 ranks on iulia (dd7, perf) the
   scan of the table took 18-19 % of the cycles of a rank, since the ranks are often idle.  A slot can appear
   twice (an edge moved back by hold_take): the second visit finds it empty. */
static long *hold_list = NULL, hold_list_n = 0, hold_list_cap = 0;

static void
hold_touch(long i) {
	if (hold_list_n == hold_list_cap) {
		hold_list_cap = (hold_list_cap == 0) ? 4096 : 2 * hold_list_cap;
		hold_list = (long *)realloc(hold_list, (size_t)hold_list_cap * sizeof(long));
		if (hold_list == NULL) {
			fprintf(stderr, "(%d) PELCR: no memory for the kept edges (PELCR_HOLD)\n", rank);
			exit(-1);
		}
	}
	hold_list[hold_list_n++] = i;
}
long hold_kept = 0, hold_merged = 0, hold_idle = 0; /* edges kept, EOT joined to a kept edge, idle sends */

static void push_now(struct messaggio *m);

int
HoldOn(void) {
	if (hold_on < 0) {
		const char *v = getenv("PELCR_HOLD");
		hold_on = (v == NULL) ? 1 : (v[0] != '\0' && v[0] != '0'); /* on unless PELCR_HOLD=0 (or empty) */
		if (rank == 0)
			printf("(%d) PELCR_HOLD=%d: %s\n", rank, hold_on,
			       hold_on ? "the last edge toward each seminode waits for its EOT (the default)"
			               : "every edge leaves at once (PELCR_HOLD=0)");
	}
	return hold_on;
}

static unsigned long
hold_hash(const struct messaggio *m) {
	unsigned long x = (unsigned long)m->vtarget.rankpuit * 0x9E3779B97F4A7C15UL;
	x ^= (unsigned long)m->vtarget.creator * 0xC2B2AE3D27D4EB4FUL;
	x ^= (unsigned long)(size_t)m->vtarget.source * 0x165667B19E3779F9UL;
	x ^= (unsigned long)m->side;
	x ^= x >> 29;
	x *= 0xBF58476D1CE4E5B9UL;
	x ^= x >> 32;
	return x;
}

static int
hold_same(const struct messaggio *a, const struct messaggio *b) {
	return (a->vtarget.rankpuit == b->vtarget.rankpuit) && (a->vtarget.creator == b->vtarget.creator)
	       && (a->vtarget.source == b->vtarget.source) && (a->side == b->side);
}

/* the slot that holds an edge toward the seminode of m, or -1 */
static long
hold_find(const struct messaggio *m) {
	unsigned long i;

	if (hold_used == 0)
		return -1;
	for (i = hold_hash(m) % (unsigned long)hold_cap; hold_tab[i].used; i = (i + 1) % (unsigned long)hold_cap)
		if (hold_same(&hold_tab[i].m, m))
			return (long)i;
	return -1;
}

static void
hold_insert(const struct messaggio *m) {
	unsigned long i;

	if (2 * (hold_used + 1) > hold_cap) {
		hold_slot *old = hold_tab;
		long oldcap = hold_cap, j;
		hold_cap = (hold_cap == 0) ? 4096 : 2 * hold_cap;
		hold_tab = (hold_slot *)calloc((size_t)hold_cap, sizeof(hold_slot));
		if (hold_tab == NULL) {
			fprintf(stderr, "(%d) PELCR: no memory for the kept edges (PELCR_HOLD)\n", rank);
			exit(-1);
		}
		hold_used = 0;
		hold_list_n = 0; /* the new places, as the edges go back in */
		for (j = 0; j < oldcap; j++)
			if (old[j].used)
				hold_insert(&old[j].m);
		free(old);
	}
	for (i = hold_hash(m) % (unsigned long)hold_cap; hold_tab[i].used; i = (i + 1) % (unsigned long)hold_cap)
		;
	memcpy(&hold_tab[i].m, m, sizeof(struct messaggio)); /* it takes its weight (h/message.h) */
	hold_tab[i].used = 1;
	hold_used++;
	hold_touch((long)i);
}

/* the kept edge of slot i leaves the table (linear probing: the slots after it move back) */
static void
hold_take(long i0, struct messaggio *out) {
	unsigned long i = (unsigned long)i0, j = i, h, cap = (unsigned long)hold_cap;

	memcpy(out, &hold_tab[i].m, sizeof(struct messaggio));
	for (;;) {
		j = (j + 1) % cap;
		if (!hold_tab[j].used)
			break;
		h = hold_hash(&hold_tab[j].m) % cap;
		if ((i <= j) ? ((h <= i) || (h > j)) : ((h <= i) && (h > j))) {
			hold_tab[i] = hold_tab[j];
			hold_touch((long)i);
			i = j;
		}
	}
	hold_tab[i].used = 0;
	hold_used--;
}

/* nothing else to do: every kept edge leaves, as it is (an ADD_TAG) */
void
HoldFlush(void) {
	long i, k;

	if (hold_used == 0) {
		hold_list_n = 0;
		return;
	}
	hold_idle++;
	for (k = 0; k < hold_list_n; k++) {
		i = hold_list[k];
		if (hold_tab[i].used) {
			struct messaggio m;
			memcpy(&m, &hold_tab[i].m, sizeof(struct messaggio));
			hold_tab[i].used = 0;
			push_now(&m);
		}
	}
	hold_list_n = 0;
	hold_used = 0;
}

void
PushMessage(struct messaggio *m) {
	long i;
	struct messaggio held;

	if (latency_on)
		m->lat_made = LatencyNow(); /* PELCR_LATENCY */

	if (!HoldOn()) {
		push_now(m);
		return;
	}
	i = hold_find(m);
	if ((m->tpy == ADD_TAG) && (m->vtarget.sto != OUT) && (m->vtarget.rankpuit >= 0) && (m->vtarget.rankpuit < size)) {
		if (i >= 0) { /* the edge kept before it leaves, this one is kept */
			hold_take(i, &held);
			push_now(&held);
		}
		hold_insert(m);
		hold_kept++;
		return;
	}
	if (i >= 0) {
		hold_take(i, &held);
		if (m->tpy == EOT_TAG) { /* the EOT rides on the last edge toward its seminode */
			held.tpy = EOTADD_TAG;
			eot_alone--;
			eot_with_edge++;
			hold_merged++;
			push_now(&held);
			return;
		}
		push_now(&held); /* any other message toward the seminode: the kept edge goes first */
	}
	push_now(m);
}

static void
push_now(struct messaggio *m) {
	char *lout;
	// int h,packet_action_count;
	int packet_action_count; /* the receiver reads an int (FunReceiveMessages) */
	int dest;
	int nc;

	dest = m->vtarget.rankpuit;
	if (pelcr_role != PELCR_ALONE) {
		/* frontend and backend (h/channel.h) */
		dest = ChannelRoute(m, dest);
		if (dest < 0)
			return;
	}

	m->sender = rank;
	OutCounter[dest]++;
	if (latency_on)
		m->lat_out = LatencyNow(); /* PELCR_LATENCY: it enters a buffer (or the local queue) */

	/*
	    if (dest!=rank)
	    {
	    printf("\n dest=%d <------ rank=%d",dest,rank);
	    read(0,&c,1);
	    }
	 */

	if (dest == rank) {
		int offset;

		offset = local_pending * sizeof(struct messaggio);
		lout = buf[rank];
		lout = lout + offset;

		memcpy((char *)lout, (char *)m, sizeof(struct messaggio));
		local_pending++;
		/*******************************
		              se local_pending supera la taglia di buf[rank] allora bisogna svuotare il buffer
		              buf_flush()
		**********************/

		/* PELCR_LOCAL_NOW=1 (2026-12-29, off by default): the message enters the queue of the actions at once,
		   in the same order, instead of waiting in buf[rank] until the next FunReceiveMessages.  dd7 with hold
		   at 64 ranks on iulia: a message to the process itself waited 27 us, about the cost of a level of the
		   critical chain, of which about half the levels stay on a rank. */
		{
			static int local_now = -1;

			if (local_now < 0) {
				const char *e = getenv("PELCR_LOCAL_NOW");

				local_now = (e != NULL) && (atoi(e) != 0);
				if (local_now && (rank == 0))
					printf("(0) messages to the process itself enter the queue at once (PELCR_LOCAL_NOW)\n");
			}
			if (local_now) {
				buf_flush();
#ifdef WITHTHREAD
				if (THREAD)
					pthread_mutex_unlock(&mutex);
#endif
				return;
			}
		}

		if (local_pending == MAXAWIN) {
#ifdef _DEBUG
			DEBUG_DISTRIBUTION {
				printf("(%d) local pending= %d\n", rank, local_pending);
				fflush(stdout);
			};
#endif
			buf_flush();
		}
#ifdef WITHTHREAD
		if (THREAD)
			pthread_mutex_unlock(&mutex);
#endif
		return;
	} else {
		/* the record of the message, as long as its weight (h/message.h) */
		lout = buf[dest] + sizeof(int) + outbytes[dest];
		outbytes[dest] += MessagePack(lout, m);
		outcontrol[dest]++;
		if (outcontrol[dest] == 1) {
			OUTDIRTY_SET(dest); /* the buffer is not empty (PELCR_LEAN) */
			if (loopstat_on) /* PELCR_LOOPSTAT: how long the first record waits */
				LoopStatFirst(dest);
		}

		/*
		  packet_action_count = outcontrol[dest];

		  memcpy((char*)buf[dest],(char*)&packet_action_count,sizeof(int));
		*/

		/* the window closes after aggregationWindow messages, or when the buffer has no room
		   for one more record with the longest weight */
		if ((outcontrol[dest] >= aggregationWindow[dest])
		    || (sizeof(int) + (size_t)outbytes[dest] + MESSAGE_MAXRECORD > MESSAGE_BUFFER)) {

			/*
		  int nc;
			*/

			packet_action_count = outcontrol[dest];
			memcpy((char *)buf[dest], (char *)&packet_action_count, sizeof(int));

			nc = sizeof(int) + outbytes[dest];
			/***************** Carlo ***************************************/
			nFullSend++;

			/*MARCO*/
			cumulate_timeout[dest] += maxTick[dest];
			applicative_msgs[dest] += outcontrol[dest];
			physical_msgs[dest]++;
			global_physical_msgs++;

			/****** SendNum 1 : SEND su FULLBUFFER **************************/

#ifdef _DEBUG
			DEBUG_AGGREGATION {
				printf("(%d) FULL BUFFER SEND - destination = %d - ncc = %d\n", rank, dest, nc);
				fflush(stdout);
			};
#endif

			if (latency_on)
				LatencySent((char *)buf[dest], packet_action_count);
			{
				long long tb = LOOPNOW();

				MPI_Bsend(buf[dest], nc, MPI_CHAR, dest, DATA_TAG, MPI_COMM_WORLD);
				if (loopstat_on)
					LoopStatPacket(0, dest, packet_action_count, LoopNow() - tb);
			}

			/*
		  FunReceiveMessages() ;
		  MPI_Wait(&ireq,&stsq);
			*/

			/*
		  {
		  float now;
		  times(&smtime);

		  now = (smtime.tms_utime+smtime.tms_stime)/60.0;

		  OUTPUT {
		  printf("___<______________________><________________");
		  fflush(stdout);
		  fprintf(maxwinfile[dest],"%f %d\n",now,aggregationWindow[dest]);
		  fprintf(mawfile[dest],"%f %f\n",now,(float)((float)nrApplMsg[dest]/(float)nrFisicMsg[dest]));
		  fflush(maxwinfile[dest]);
		  fflush(mawfile[dest]);
		  }

		  }
			*/
			outcontrol[dest] = 0;
			OUTDIRTY_CLEAR(dest);
			outbytes[dest] = 0;
			tickcontrol[dest] = 0;
		}
	}

	/*
   {  if((0)){
	for(h = 0; h < size; h++) tickcontrol[h]++;
	for(h = 0; h < size; h++)
	  if( (outcontrol[h]>0) && (tickcontrol[h]>=maxTick[h]) ) {
	int ncc;

	ncc = sizeof(int) + outcontrol[h]*sizeof(struct messaggio);


	//  printf("(%d) TIMEOUT SEND - destination = %d  - ncc = %d\n",rank,h,ncc);
	//  fflush(stdout);


	packet_action_count = outcontrol[h];

	memcpy((char*)buf[h],(char*)&packet_action_count,sizeof(int));
	nTickSend++;
	nrApplMsg[h]+=outcontrol[h];
	nrFisicMsg[h]++;
	cumulate_timeout[h] +=  maxTick[h] ;
	applicative_msgs[dest] += outcontrol[dest];
	physical_msgs[dest]++ ;
	global_physical_msgs++ ;

	DEBUG{
	  printf("(%d) TIMEOUT SEND - destination = %d - ncc = %d\n",rank,h,ncc);
	  fflush(stdout);
	};

	MPI_Bsend(buf[h],ncc,MPI_CHAR,h,DATA_TAG,MPI_COMM_WORLD);

	outcontrol[h]= 0;
	tickcontrol[h] = 0;
	  }
	}}
*/
}

#ifdef WITHTHREAD
void *
ThreadReceiveMsgs() {

	int received_action_count, i;
	if (size != 1) {
		dataflag = 1;
		MPI_Iprobe(MPI_ANY_SOURCE, DATA_TAG, MPI_COMM_WORLD, &dataflag, &status);
		while (dataflag) {
			int maxdim = MESSAGE_BUFFER;
			char *position;

			MPI_Recv(rbuf, maxdim, MPI_CHAR, MPI_ANY_SOURCE, DATA_TAG, MPI_COMM_WORLD, &status);
			position = rbuf + sizeof(int);

			memcpy((char *)&received_action_count, (char *)rbuf, sizeof(int));
			aggregation_cumulate += received_action_count;
			num_receives++;

			if ((tempfile != NULL) && (!(num_receives % 40))) {
				float now;
				times(&smtime);

				now = (smtime.tms_utime + smtime.tms_stime) / 60.0;
				OUTPUT {
					fprintf(coldfile, "%f %d\n", now, received_action_count);
					fprintf(anamfile, "%f %ld\n", now, aggregation_cumulate / num_receives);
					fflush(coldfile);
					fflush(anamfile);
				}
			}

			/***************************************************
			    questo pezzo di codice deve realizzare lo scheduling,
			       l'aggregato e puntato da "position", va ora disaggregato
			       inserendo nel buffer incoming ogni messaggio, in relazione alla
			       euristica.
			********************************/
			/*printf("(%d) RCVS %d, TOTAGG %d, AGGMSG %d\n",
		  rank,num_receives,aggregation_cumulate,received_action_count);
		  printf("arrivato messaggio (taglia %d)\n",received_action_count);
			*/
			/*  for(i= 0;i<AGGREGATIONWINDOW;i++)  */

			for (i = 0; i < received_action_count; i++) {
				struct messaggio rm;
#if MINPRIORITY > 1
				int priority;
				int ub;
#endif

				pthread_mutex_lock(&mutex);

				position = position + MessageUnpack(&rm, position);
#if MINPRIORITY > 1
				/*SCHEDULER*/
				ub = UpperBound(&rm);
				priority = floor((MINPRIORITY - 1) * (1 - (float)ub / (float)maxubound));
				/*
				  printf("ub = %d maxub = %d - priority = %d\n",ub,maxubound,priority);
				*/
				/* FINE SCHEDULER */

				PushIncomingMessage(priority, &rm);
#else
				PushIncomingMessage(0, &rm);
#endif
				pthread_mutex_unlock(&mutex);
			}
			MPI_Iprobe(MPI_ANY_SOURCE, DATA_TAG, MPI_COMM_WORLD, &dataflag, &status);
		}
	}

	/* scheduler*/
	buf_flush();
	batch_processed_actions = 0;
	schedule = 0;
	/* fine scheduler */

	pthread_exit(0);
}

void *
ThreadInteraction() {
	int batch_processed_actions = 0;
	int nc1, packet_action_count;
	int h;
	MPI_Request ireq;
	MPI_Status stsq;

	/*
	  while( (!EmptyBuffer(&incoming)) && (batch_processed_actions < CHECKTICKS) ) {
	  lidle = idle;
	  idle += loops-1;
	  loops = 0;
	  nhot=BDump(&incoming[schedule]);
	  processed_actions++;
	  batch_processed_actions++;
	  pthread_mutex_lock(&mutex);
	  PopMessage(&msg,&incoming);
	  pthread_mutex_unlock(&mutex);
	*/

	while ((pending_actions > 0) && (batch_processed_actions < CHECKTICKS)) {
		lidle = idle;
		idle += loops - 1;
		loops = 0;
#ifdef _DEBUG
		DEBUG_DISTRIBUTION fprintf(logfile, "(%d) ...seeking a non-empty incoming buffer\n", rank);
#endif

#if MINPRIORITY > 1
		while (((schedule < MINPRIORITY) && (!(nhot = BDumpS(&incoming[schedule]))))) {
#ifdef _DEBUG
			DEBUG_DISTRIBUTION fprintf(logfile, "(%d) BUFFER %d ", rank, schedule);
#endif
			schedule++;
		};
#else
		schedule = 0;
		nhot = BDumpS(&incoming[0]);
		if (!nhot)
			schedule = MINPRIORITY;
#endif
#ifdef _DEBUG
		DEBUG_DISTRIBUTION fprintf(logfile, "(%d) %d is the first non empty \n", rank, schedule);
#endif
		if (schedule < MINPRIORITY) {
			processed_actions++;
			batch_processed_actions++;
			DEBUG fprintf(logfile, "(%d) POP(%d) \n", rank, schedule);

			pthread_mutex_lock(&mutex);
			PopMessage(&msg, &incoming[schedule]);
			pthread_mutex_unlock(&mutex);

			DEBUG {
				char ws[MAXLENWEIGHT];
				fprintf(logfile, "-> %s store:", WeightToString(MessageWeight(&msg), ws, sizeof(ws)));
				fprintf(logfile, "%d sign:%d side:%d\n", msg.vsource.sto, msg.vsource.side, msg.side);
			}

			DEBUG {
				char ws[MAXLENWEIGHT];
				fprintf(logfile, "-> %s store:", WeightToString(MessageWeight(&msg), ws, sizeof(ws)));
				fprintf(logfile, "%d sign:%d side:%d\n", msg.vsource.sto, msg.vsource.side, msg.side);
			}

			switch (msg.tpy) {
				case EOT_TAG: {
					node *sourceaddress;
					edge e;

					e = msg.vsource;
					sourceaddress = StoreBookedAddress(e.creator, (long)e.source, e.sto);
					EotArrival(sourceaddress, msg.side);
				}

				break;
				case COLD_TAG:
					StoreBookedAddress((msg.vtarget).creator, (long)(msg.vtarget).source, OUT);
					break;
				case ADD_REV_TAG:
					RevArrive(&msg);
					break;
				case ADD_TAG:
				case EOTADD_TAG: {
					node *targetaddress;
					edge e;

					targetaddress
					    = StoreBookedAddress((msg.vtarget).creator, (long)(msg.vtarget).source, msg.vtarget.sto);
					int revkeep = RevFilterAdd(&msg, targetaddress);
					e = msg.vsource;
					AddEdge(targetaddress, e.rankpuit, e.source, e.sto, MessageWeight(&msg), e.creator, msg.side, e.side);
					if (revkeep) /* the edge just stored, first of its side (AddEdge): see RevFilterAdd */
						((msg.side == LEFT) ? targetaddress->left.vector : targetaddress->right.vector)->revkeep = 1;

					EdgeArrival(targetaddress, &msg);
					/*            DEBUG Print(G,&incoming,edge_compositions); */
					time(&finaltime);
				} break;
			} /* END OF SWITCH */
			MessageFreeWeight(&msg);

			OUTPUT WriteStats();

			/*   schedule=0;
		     while (((schedule<MINPRIORITY)&&(!(nhot=BDumpS(&incoming[schedule]))))) schedule++;
		     schedule++;*/

			for (h = 0; h < size; h++) {
				tickcontrol[h]++;
				if ((outcontrol[h] > 0) && (tickcontrol[h] >= maxTick[h])) {
					nc1 = sizeof(int) + outbytes[h];
					packet_action_count = outcontrol[h];

					memcpy((char *)buf[h], (char *)&packet_action_count, sizeof(int));
					/***************** Carlo *******************************/
					nTickSend++;

					/*MARCO*/
					cumulate_timeout[h] += maxTick[h];
					applicative_msgs[h] += outcontrol[h];
					physical_msgs[h]++;

					global_physical_msgs++;

					/*** SendNum 3 : SEND per TIMEOUT **********************************/

					MPI_Bsend(buf[h], nc1, MPI_CHAR, h, DATA_TAG, MPI_COMM_WORLD);

					/*
					  FunReceiveMessages() ;
					  MPI_Wait(&ireq,&stsq) ;
					*/
					outcontrol[h] = 0;
					outbytes[h] = 0;
					tickcontrol[h] = 0;
				}
			}
		} /* END WHILE SCHEDULER */
	} /*  END of WHILE */

	for (h = 0; h < size; h++) {
		tickcontrol[h]++;
		if ((outcontrol[h] > 0) && (tickcontrol[h] >= maxTick[h])) {
			nc1 = sizeof(int) + outbytes[h];
			packet_action_count = outcontrol[h];

			memcpy((char *)buf[h], (char *)&packet_action_count, sizeof(int));
			/***************** Carlo ***************************************/
			nTickSend++;

			/* MARCO */
			cumulate_timeout[h] += maxTick[h];
			applicative_msgs[h] += outcontrol[h];
			physical_msgs[h]++;
			global_physical_msgs++;

			/*********** Sendnum 4 : SEND per TIMEOUT ************************/
			MPI_Bsend(buf[h], nc1, MPI_CHAR, h, DATA_TAG, MPI_COMM_WORLD);

			/*
			  FunReceiveMessages() ;
			  MPI_Wait(&ireq,&stsq);
			*/
			outcontrol[h] = 0;
			outbytes[h] = 0;
			tickcontrol[h] = 0;
		}
	} /* END FOR */

	loops++;
	pthread_exit(0);
}
#endif
