/* Fused runs of w letters: the fresh generators of the safe operators (h/fused.h, agents/safe-fresh.md)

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

/* The fusion table, from Safe-PELCR (code/speculative/fusion.patch, fourth version): an open-addressing
   hash of immutable entries, the letters of the entries in one pool.  The rules of the product that use
   it are in symbolic.c (fused_step). */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "h/var.h"
#include "h/fused.h"

typedef struct fz_entry {
	long off;   /* first letter in fz_pool */
	int len;    /* letters of the run */
	wexp span, D, T;
	unsigned long long key;
	long suffix; /* entry of x_2 .. x_r (len >= 3), -2 until it is needed */
} fz_entry;

static fz_entry *fz_e = NULL;
static long fz_n = 0, fz_ecap = 0;
static letter *fz_pool = NULL;
static long fz_pn = 0, fz_pcap = 0;
static long *fz_slot = NULL; /* entry + 1, 0 = empty */
static long fz_scap = 0;
static long fz_safe_entries = 0;

#define FZ_MAXENTRIES ((1L << 21) - 2) /* the entry + 1 fits the 21 bits of the payload */

long fz_runs = 0;            /* runs fused (ADDREV and arrivals) */
long fz_blocks = 0;          /* R1: a fused letter crossed from above in one step */
long fz_anns = 0;            /* R3: two copies annihilated in one step */
long fz_prefixes = 0;        /* R3': a run annihilated against a longer run that begins with it */
long fz_opened = 0;          /* R4: dissolutions */
long fz_closed = 0;          /* R4': zeros of a safe run closed forever (PELCR_SAFE_CLOSED) */
long fz_closed_lift1 = 0;    /* of those, the runs of lift 1: where erasing them would change the product */
long fz_erased = 0, fz_erased_letters = 0; /* safe runs of lift 1 erased (PELCR_SAFE_ERASE), their letters */
long fz_mixed = 0;           /* mixed annihilations in successful products (agents/safe-fresh.md, 5) */
long fz_mixed_pending = 0;   /* those of the product under way (symbolic.c) */
long fz_checked = 0;         /* products checked on the expanded words (PELCR_SAFE_CHECK) */
long fz_check_skipped = 0;   /* products too long to be checked */
long fz_letters_saved = 0;   /* letters saved by the fusion in the weights made */
long fz_kept = 0;            /* safe runs kept atomic in a concatenation (FuseWordKeep) */
long fz_keep_toolong = 0;    /* concatenations where the atomic runs would not fit: the maximal runs */
long fz_refused = 0, fz_refused_letters = 0; /* weights fused again on arrival, letters saved */
long fz_expanded_sent = 0;   /* fused weights written out for another process */

static int safe_on = -1, safe_check = -1, safe_closed = -1, safe_erase = -1;

/* PELCR_SAFE: 0 (default) no fusion; 1 the maximal runs; 2 the safe runs atomic (SafeKeep) */
int
SafeOn(void) {
	if (safe_on < 0) {
		const char *e = getenv("PELCR_SAFE");
		safe_on = (e == NULL || e[0] == '\0' || e[0] == '0') ? 0 : ((e[0] == '2') ? 2 : 1);
	}
	return safe_on;
}

int
SafeKeep(void) {
	return SafeOn() == 2;
}

/* PELCR_SAFE_ERASE (experimental, needs PELCR_SAFE): 1 the safe runs of lift 1 (D = 0, as SR1 and SR2) are erased
   when a weight is made; 2 also the same runs written out (maximal runs of plain w letters) in the residuals of the
   products.  It implies R4' (SafeClosed): an erased run is the wire, which only the closed semantics allows */
int
SafeErase(void) {
	if (safe_erase < 0) {
		const char *e = getenv("PELCR_SAFE_ERASE");
		safe_erase = (!SafeOn() || e == NULL || e[0] == '\0' || e[0] == '0') ? 0 : ((e[0] == '2') ? 2 : 1);
	}
	return safe_erase;
}

int
SafeClosed(void) {
	if (safe_closed < 0) {
		const char *e = getenv("PELCR_SAFE_CLOSED");
		safe_closed = SafeOn() && ((e != NULL && e[0] != '\0' && e[0] != '0') || SafeErase());
	}
	return safe_closed;
}

int
SafeCheckOn(void) {
	if (safe_check < 0) {
		const char *e = getenv("PELCR_SAFE_CHECK");
		safe_check = (e != NULL && e[0] != '\0' && e[0] != '0');
	}
	return safe_check;
}

static void
fz_nomem(void) {
	fprintf(stderr, "(%d) PELCR: no memory for the fusion table\n", rank);
	exit(-1);
}

letter
MakeFused(long entry, wexp m) {
	WeightExpCheck(m);
	return (letter)L_F | ((letter)m << 3) | ((letter)(entry + 1) << 43);
}

static const fz_entry *
fz_of(letter f) {
	return &fz_e[FUSED_ENTRY(f)];
}

int
FusedLength(letter f) {
	return fz_of(f)->len;
}

wexp
FusedSpan(letter f) {
	return fz_of(f)->span;
}

wexp
FusedD(letter f) {
	return fz_of(f)->D;
}

wexp
FusedT(letter f) {
	return fz_of(f)->T;
}

int
FusedSafe(letter f) {
	return fz_of(f)->T == 0;
}

int
FusedErasable(letter f) {
	return fz_of(f)->T == 0 && fz_of(f)->D == 0;
}

/* a run of plain w letters (absolute indices) is safe with D = 0 */
static int
fz_run_erasable(const letter *x, int r) {
	wexp base = LETTER_EXP(x[0]), D = 0;
	int i;
	for (i = 0; i < r; i++) {
		if (LETTER_EXP(x[i]) - base - D > 0)
			return 0; /* T > 0 */
		D += GEN_LIFT(x[i]) - 1;
	}
	return D == 0;
}

/* PELCR_SAFE_ERASE: the safe runs of lift 1 of a word erased in place (see SafeErase); the new length.  The
   indices of the other letters do not change: a run of lift 1 moves no letter that crosses it */
int
EraseSafeRuns(letter *l, int n) {
	int i = 0, j = 0, k;
	while (i < n) {
		if (LETTER_KIND(l[i]) == L_F && FusedErasable(l[i])) {
			fz_erased++;
			fz_erased_letters += FusedLength(l[i]);
			i++;
			continue;
		}
		if (SafeErase() == 2 && LETTER_KIND(l[i]) == L_W) {
			k = i;
			while (k < n && LETTER_KIND(l[k]) == L_W && !(k + 1 < n && LETTER_KIND(l[k + 1]) == L_RUN))
				k++;
			if (k - i >= 2 && fz_run_erasable(l + i, k - i)) {
				fz_erased++;
				fz_erased_letters += k - i;
				i = k;
				continue;
			}
			if (k == i)
				k = i + 1;
			while (i < k)
				l[j++] = l[i++];
			continue;
		}
		l[j++] = l[i++];
	}
	return j;
}

letter
FusedLetter(letter f, int i) {
	return fz_pool[fz_of(f)->off + i];
}

int
FusedExpand(letter f, letter *out) {
	const fz_entry *e = fz_of(f);
	wexp base = LETTER_EXP(f);
	int i;
	for (i = 0; i < e->len; i++)
		out[i] = LETTER_WITH_EXP(fz_pool[e->off + i], base + LETTER_EXP(fz_pool[e->off + i]));
	return e->len;
}

static unsigned long long
fz_hash(const letter *x, int r) {
	unsigned long long h = 1469598103934665603ull;
	wexp base = LETTER_EXP(x[0]);
	int i;
	for (i = 0; i < r; i++) {
		h = (h ^ (unsigned long long)LETTER_WITH_EXP(x[i], 0)) * 1099511628211ull;
		h = (h ^ (unsigned long long)(LETTER_EXP(x[i]) - base)) * 1099511628211ull;
	}
	return h ? h : 1;
}

static int
fz_same(const fz_entry *e, const letter *x, int r) {
	wexp base = LETTER_EXP(x[0]);
	int i;
	if (e->len != r)
		return 0;
	for (i = 0; i < r; i++)
		if (fz_pool[e->off + i] != LETTER_WITH_EXP(x[i], LETTER_EXP(x[i]) - base))
			return 0;
	return 1;
}

static void
fz_grow_slots(void) {
	long ncap = fz_scap ? 2 * fz_scap : 1024, i, j;
	long *ns = calloc((size_t)ncap, sizeof(long));
	if (ns == NULL)
		fz_nomem();
	for (i = 0; i < fz_n; i++) {
		for (j = (long)(fz_e[i].key & (unsigned long long)(ncap - 1)); ns[j]; j = (j + 1) & (ncap - 1))
			;
		ns[j] = i + 1;
	}
	free(fz_slot);
	fz_slot = ns;
	fz_scap = ncap;
}

/* the entry of a run of w letters x_1 .. x_r (r >= 2, absolute indices), -1 if the table is full */
static long
fz_intern(const letter *x, int r) {
	unsigned long long k = fz_hash(x, r);
	long j, i;
	wexp base = LETTER_EXP(x[0]), D = 0, T = 0;

	if (2 * (fz_n + 1) > fz_scap)
		fz_grow_slots();
	for (j = (long)(k & (unsigned long long)(fz_scap - 1)); fz_slot[j]; j = (j + 1) & (fz_scap - 1)) {
		const fz_entry *e = &fz_e[fz_slot[j] - 1];
		if (e->key == k && fz_same(e, x, r))
			return fz_slot[j] - 1;
	}
	if (fz_n >= FZ_MAXENTRIES)
		return -1;
	if (fz_n == fz_ecap) {
		fz_ecap = fz_ecap ? 2 * fz_ecap : 1024;
		fz_e = realloc(fz_e, (size_t)fz_ecap * sizeof(fz_entry));
	}
	while (fz_pn + r > fz_pcap) {
		fz_pcap = fz_pcap ? 2 * fz_pcap : 8192;
		fz_pool = realloc(fz_pool, (size_t)fz_pcap * sizeof(letter));
	}
	if (fz_e == NULL || fz_pool == NULL)
		fz_nomem();
	for (i = 0; i < r; i++) {
		wexp n = LETTER_EXP(x[i]) - base;
		if (i == 0 || n - D > T)
			T = n - D;
		D += GEN_LIFT(x[i]) - 1;
		fz_pool[fz_pn + i] = LETTER_WITH_EXP(x[i], n);
	}
	fz_e[fz_n].off = fz_pn;
	fz_e[fz_n].len = r;
	fz_e[fz_n].span = LETTER_EXP(x[r - 1]) - base;
	fz_e[fz_n].D = D;
	fz_e[fz_n].T = T;
	fz_e[fz_n].key = k;
	fz_e[fz_n].suffix = -2;
	fz_pn += r;
	if (T == 0)
		fz_safe_entries++;
	fz_slot[j] = fz_n + 1;
	return fz_n++;
}

/* the entry of x_{k+1} .. x_r (r - k >= 2), -1 if the table is full; k = 1 is kept in the entry */
long
FusedSuffixFrom(letter f, int k) {
	static letter *buf = NULL;
	static long cap = 0;
	long entry = FUSED_ENTRY(f);
	int r = fz_e[entry].len - k;
	if (k == 1)
		return FusedSuffix(f);
	if (r > cap) {
		cap = r + 64;
		buf = realloc(buf, (size_t)cap * sizeof(letter));
		if (buf == NULL)
			fz_nomem();
	}
	memcpy(buf, fz_pool + fz_e[entry].off + k, (size_t)r * sizeof(letter));
	return fz_intern(buf, r);
}

/* the run of s is a proper prefix of the run of l (the same letters at the same relative indices) */
int
FusedIsPrefix(letter s, letter l) {
	const fz_entry *es = fz_of(s), *el = fz_of(l);
	return es->len < el->len && !memcmp(fz_pool + es->off, fz_pool + el->off, (size_t)es->len * sizeof(letter));
}

long
FusedSuffix(letter f) {
	static letter *buf = NULL;
	static long cap = 0;
	long entry = FUSED_ENTRY(f);

	if (fz_e[entry].suffix == -2) {
		int r = fz_e[entry].len - 1;
		if (r > cap) {
			cap = r + 64;
			buf = realloc(buf, (size_t)cap * sizeof(letter));
			if (buf == NULL)
				fz_nomem();
		}
		memcpy(buf, fz_pool + fz_e[entry].off + 1, (size_t)r * sizeof(letter));
		fz_e[entry].suffix = fz_intern(buf, r); /* fz_e may move: index it again */
	}
	return fz_e[entry].suffix;
}

/* the letters l[p ..] begin with the run of the fused letter f */
static int
fz_matches(const letter *l, int room, letter f) {
	const fz_entry *e = fz_of(f);
	wexp base = LETTER_EXP(l[0]);
	int t;
	if (e->len > room)
		return 0;
	for (t = 0; t < e->len; t++)
		if (l[t] != LETTER_WITH_EXP(fz_pool[e->off + t], base + LETTER_EXP(fz_pool[e->off + t])))
			return 0;
	return 1;
}

/* letters i .. k-1 (w letters) written at j: one fused letter if there are at least two (and the table has
   room), else as they are; the new j */
static int
fz_emit(letter *l, int i, int k, int j) {
	if (k - i >= 2) {
		long e = fz_intern(l + i, k - i);
		if (e >= 0) {
			fz_runs++;
			fz_letters_saved += k - i - 1;
			l[j] = MakeFused(e, LETTER_EXP(l[i]));
			return j + 1;
		}
	}
	while (i < k)
		l[j++] = l[i++];
	return j;
}

/* the maximal runs of at least two w letters of a canonical word replaced by fused letters, in place; the
   head of a chain L_RUN (a w followed by its tail) is not in a run.  The safe runs of keep (fused letters)
   stay atomic: where the letters of one of them appear whole inside a run, they become that fused letter
   again, and the letters around it form their own runs (agents/safe-fresh.md: the recomposed weight as a
   sequence of generators, so the copies that ADDREV lengthens keep their name) */
int
FuseWordKeep(letter *l, int n, const letter *keep, int nkeep) {
	int i = 0, j = 0, k, p, seg, q;
	while (i < n) {
		k = i;
		while (k < n && LETTER_KIND(l[k]) == L_W && !(k + 1 < n && LETTER_KIND(l[k + 1]) == L_RUN))
			k++;
		if (k == i) {
			l[j++] = l[i++];
			continue;
		}
		p = seg = i;
		while (p < k) {
			for (q = 0; q < nkeep; q++)
				if (fz_matches(l + p, k - p, keep[q]))
					break;
			if (q == nkeep) {
				p++;
				continue;
			}
			{
				letter f = MakeFused(FUSED_ENTRY(keep[q]), LETTER_EXP(l[p]));
				int len = FusedLength(keep[q]);
				j = fz_emit(l, seg, p, j);
				l[j++] = f;
				fz_kept++;
				p += len;
				seg = p;
			}
		}
		j = fz_emit(l, seg, k, j);
		i = k;
	}
	return j;
}

int
FuseWord(letter *l, int n) {
	return FuseWordKeep(l, n, NULL, 0);
}

/* the letters of a word with its fused runs written out (room letters at most) */
int
ExpandFused(const letter *l, int n, letter *out, int room) {
	int j = 0, k;
	for (k = 0; k < n; k++) {
		if (LETTER_KIND(l[k]) == L_F) {
			if (j + FusedLength(l[k]) > room)
				WeightCheck(room + 1, "ExpandFused");
			j += FusedExpand(l[k], out + j);
		} else {
			if (j >= room)
				WeightCheck(room + 1, "ExpandFused");
			out[j++] = l[k];
		}
	}
	return j;
}

int
WordXLetters(const letter *l, int n) {
	int k, x = 0;
	for (k = 0; k < n; k++)
		x += (LETTER_KIND(l[k]) == L_F) ? FusedLength(l[k]) : 1;
	return x;
}

int
WeightXLetters(const weight *w) {
	return WordXLetters(WLETTERS_C(w), W_NLETTERS(w));
}

int
WeightHasFused(const weight *w) {
	const letter *l = WLETTERS_C(w);
	int k;
	for (k = 0; k < W_NLETTERS(w); k++)
		if (LETTER_KIND(l[k]) == L_F)
			return 1;
	return 0;
}

/* a marker of the written-out form of a weight that leaves the process: the next len letters were one fused
   run (kind L_F, payload 0: never a fused letter) */
#define FZ_MARKER(len) ((letter)L_F | ((letter)(len) << 3))
#define FZ_IS_MARKER(x) (LETTER_KIND(x) == L_F && LETTER_PAYLOAD(x) == 0)

static int
fz_fused_letters(const letter *l, int n) {
	int k, c = 0;
	for (k = 0; k < n; k++)
		c += (LETTER_KIND(l[k]) == L_F);
	return c;
}

/* the letters of a weight that leaves the process: the fused runs written out, each after a marker with its
   length when the markers fit in MAXLETTERS letters (the receiver fuses the same runs again, WeightRefuse) */
int
WeightSentLetters(const weight *w) {
	int xn = WeightXLetters(w), m = W_IS_PAIR(w) ? 0 : fz_fused_letters(WLETTERS_C(w), w->n1);
	return (xn + m <= MAXLETTERS) ? xn + m : xn;
}

/* a malloc'ed copy of w with the fused runs written out (with the markers, see above): the weight that
   leaves this process */
weight *
WeightExpanded(const weight *w) {
	int xn = WeightXLetters(w), sn = WeightSentLetters(w), k, j = 0;
	const letter *l = WLETTERS_C(w);
	weight *x;

	if (xn > MAXLETTERS) {
		fprintf(stderr, "(%d) PELCR: a fused weight of %d letters cannot be sent (MAXLETTERS = %d)\n", rank, xn,
		        MAXLETTERS);
		exit(-1);
	}
	x = malloc(sizeof(weight) + (size_t)sn * sizeof(letter));
	if (x == NULL)
		fz_nomem();
	*x = *w;
	if (sn > xn) { /* with the markers */
		letter *o = WLETTERS(x);
		for (k = 0; k < (int)w->n1; k++)
			if (LETTER_KIND(l[k]) == L_F) {
				o[j++] = FZ_MARKER(FusedLength(l[k]));
				j += FusedExpand(l[k], o + j);
			} else
				o[j++] = l[k];
		x->n1 = j;
		return x;
	}
	x->n1 = ExpandFused(l, w->n1, WLETTERS(x), xn);
	if (W_IS_PAIR(w))
		x->n0 = ExpandFused(l + w->n1, w->n0, WLETTERS(x) + x->n1, xn - (int)x->n1);
	return x;
}

/* a weight received from another process: its runs fused again in place (the sender wrote them out, and
   the residuals of a written-out word would stay written out); the letters saved */
int
WeightRefuse(weight *w) {
	letter *l = WLETTERS(w);
	int n, k, j = 0, marked = 0, fuse;
	if (W_IS_PAIR(w) || w->n1 < 1)
		return 0;
	for (k = 0; k < (int)w->n1; k++)
		marked |= FZ_IS_MARKER(l[k]);
	fuse = SafeOn() && pelcr_role != PELCR_FRONTEND;
	if (marked) { /* the runs of the sender again (in the frontend only the markers go away) */
		for (k = 0; k < (int)w->n1;)
			if (FZ_IS_MARKER(l[k])) {
				int len = (int)LETTER_EXP(l[k]);
				if (fuse)
					j = fz_emit(l, k + 1, k + 1 + len, j);
				else {
					memmove(l + j, l + k + 1, (size_t)len * sizeof(letter));
					j += len;
				}
				k += 1 + len;
			} else
				l[j++] = l[k++];
		if (fuse && SafeErase())
			j = EraseSafeRuns(l, j);
		n = (int)w->n1 - j;
		w->n1 = j;
		if (fuse) {
			fz_refused++;
			fz_refused_letters += n;
		}
		return n;
	}
	if (!fuse || w->n1 < 2)
		return 0;
	n = FuseWord(WLETTERS(w), w->n1);
	if (SafeErase())
		n = EraseSafeRuns(WLETTERS(w), n);
	if (n == (int)w->n1)
		return 0;
	n = (int)w->n1 - n;
	w->n1 -= n;
	fz_refused++;
	fz_refused_letters += n;
	return n;
}

void
FusedPrintStats(void) {
	printf("(%d) fused runs (PELCR_SAFE=%d%s): %ld runs, %ld entries (%ld safe), %ld letters in the table, %ld letters saved, "
	       "%ld safe runs kept whole (%ld weights too long for them)\n",
	       rank, SafeOn(), SafeClosed() ? ", closed" : "", fz_runs, fz_n, fz_safe_entries, fz_pn, fz_letters_saved, fz_kept,
	       fz_keep_toolong);
	printf("(%d) fused letters in products: %ld crossed in one step, %ld copies annihilated, %ld prefixes annihilated, "
	       "%ld dissolved, %ld mixed annihilations",
	       rank, fz_blocks, fz_anns, fz_prefixes, fz_opened, fz_mixed);
	if (SafeClosed())
		printf(", %ld zeros of closed runs (%ld of lift 1)", fz_closed, fz_closed_lift1);
	if (SafeErase())
		printf(", %ld runs of lift 1 erased (%ld letters)", fz_erased, fz_erased_letters);
	if (SafeCheckOn())
		printf(", %ld products checked on the expanded words (%ld too long, not checked)", fz_checked, fz_check_skipped);
	printf("\n(%d) fused weights between processes: %ld written out, %ld fused again on arrival (%ld letters saved)\n",
	       rank, fz_expanded_sent, fz_refused, fz_refused_letters);
}
