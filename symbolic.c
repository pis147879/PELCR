/* The implementation of Girard's dynamic algebra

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

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef SOLARIS
#include <sys/systeminfo.h>
#endif
#include <sys/times.h>
#include <sys/types.h>
// #include "mpi.h"
#ifdef MPE_GRAPH
#include <mpe.h>
#endif
#include <time.h>

#include <string.h>

#include "h/var.h"

/* ---------------------------------------------------------------------------
   Girard's dynamic algebra on words of integer letters (h/weight.h).

   The product follows the rules of the string form of the weights, where "!n"
   raises by n the exponential of all the letters that follow it ("!2w(1,1)p"):
   product1 reads the two words as sequences of tokens, letters and "!n", exactly
   as the string form did, and writes the results in the same token form; the
   tokens are only internal (a word is stored as letters {x, m}, see weight.c).
   --------------------------------------------------------------------------- */

#define MAXTOK (2 * MAXLETTERS + 8)

/* ---- chains of a repeated unary w(i,l): the letter at m and a tail letter (L_RUN) at the index of
   the last copy; in the token form one token L_RUN with the number of copies (h/weight.h) ---- */
#define RUN_MIN 3
#define EXP_FIELD (((letter)WEXP_MAX) << 3)
long max_weight_expanded = 0;
static int runs_on = -1;
static int
RunsOn(void) {
	if (runs_on < 0) {
		const char *e = getenv("PELCR_RUNS");
		runs_on = (e == NULL || e[0] != '0');
	}
	return runs_on;
}
static letter
run_tail(letter w, wexp last) { /* same i and l as w */
	return ((w & ~(letter)7 & ~EXP_FIELD) | (letter)L_RUN | ((letter)last << 3));
}
static letter
run_tok(letter w, long k) {
	return ((w & ~(letter)7 & ~EXP_FIELD) | (letter)L_RUN | ((letter)k << 3));
}
static letter
run_letter(letter r, wexp m) { /* the letter w(i,l) of a chain, at m */
	return ((r & ~(letter)7 & ~EXP_FIELD) | (letter)L_W | ((letter)m << 3));
}
#define RUN_STEP(x) ((wexp)GEN_LIFT(x) - 1)
#define RUN_TOK_COUNT(x) ((long)LETTER_EXP(x))
static int
same_gen(letter x, letter y) {
	return (x >> 43) == (y >> 43);
}
/* the chains of a word, in place; the words keep their letters in order */
int
CompressWord(letter *l, int n) {
	int i = 0, j = 0, c;
	if (!RunsOn())
		return n;
	while (i < n) {
		letter x = l[i];
		if (LETTER_KIND(x) == L_W && GEN_LIFT(x) >= 2) {
			wexp s = RUN_STEP(x), first = LETTER_EXP(x), last = first, k;
			int idx = i + 1;
			while (idx < n) {
				letter y = l[idx];
				if (LETTER_KIND(y) == L_RUN && same_gen(x, y) && LETTER_EXP(y) >= last) {
					last = LETTER_EXP(y);
					idx++;
				} else if (LETTER_KIND(y) == L_W && same_gen(x, y) && LETTER_EXP(y) == last + s) {
					last = LETTER_EXP(y);
					idx++;
				} else
					break;
			}
			k = (last - first) / s + 1;
			if (k >= RUN_MIN) {
				l[j++] = x;
				l[j++] = run_tail(x, last);
			} else
				for (c = 0; c < k; c++)
					l[j++] = LETTER_WITH_EXP(x, first + c * s);
			i = idx;
		} else if (LETTER_KIND(x) == L_RUN) { /* a tail without its letter: cannot happen */
			fprintf(stderr, "(%d) PELCR: tail of a chain without its letter\n", rank);
			exit(-1);
		} else
			l[j++] = l[i++];
	}
	return j;
}
int
WordExpandedLength(const letter *l, int n) {
	int k, e = 0;
	for (k = 0; k < n; k++)
		if (LETTER_KIND(l[k]) == L_RUN && k > 0)
			e += (int)((LETTER_EXP(l[k]) - LETTER_EXP(l[k - 1])) / RUN_STEP(l[k]));
		else if (LETTER_KIND(l[k]) == L_F)
			e += FusedLength(l[k]);
		else
			e++;
	return e;
}
int
WeightExpandedLength(const weight *w) {
	const letter *l = WLETTERS_C(w);
	return WordExpandedLength(l, w->n1) + (W_IS_PAIR(w) ? WordExpandedLength(l + w->n1, w->n0) : 0);
}
/* the copies written out (room letters at most) */
static int
expand_word(const letter *l, int n, letter *out, int room) {
	int k, j = 0;
	for (k = 0; k < n; k++) {
		if (LETTER_KIND(l[k]) == L_RUN) {
			wexp s = RUN_STEP(l[k]), m = LETTER_EXP(l[k - 1]) + s;
			for (; m <= LETTER_EXP(l[k]); m += s) {
				if (j >= room)
					WeightCheck(MAXLETTERS + 1, "expand_word");
				out[j++] = run_letter(l[k], m);
			}
		} else {
			if (j >= room)
				WeightCheck(MAXLETTERS + 1, "expand_word");
			out[j++] = l[k];
		}
	}
	return j;
}
static int
has_run(const letter *l, int n) {
	int k;
	for (k = 0; k < n; k++)
		if (LETTER_KIND(l[k]) == L_RUN)
			return 1;
	return 0;
}
#define EXPANDED_ROOM (1 << 16)
static letter expanded[EXPANDED_ROOM];
static void
note_expanded(const letter *l, int n) {
	int e = WordExpandedLength(l, n);
	if (e > max_weight_expanded)
		max_weight_expanded = e;
}

/* a result of product1, written from the end (the rules add letters on the left) */
typedef struct tokbuf {
	int s; /* the result is t[s .. MAXTOK) */
	letter t[MAXTOK];
} tokbuf;

static void
StoreComputedValue(int type, USERTYPE result) {
	SetNextKIndex();
	k_refs[kindex]++;
	pelcr_value_set(&k_value[kindex], &result);
	pelcr_value_clear(&result);
	k_type[kindex] = type;
	newval = 1;
}

static void
tok_overflow(void) {
	WeightCheck(MAXLETTERS + 1, "product");
}

static void
tb_init(tokbuf *b) {
	b->s = MAXTOK;
}

/* x b, a letter or "!n"; "!n!m" is merged into "!(n+m)" as checkone did */
static void
tb_prefix(tokbuf *b, letter x) {
	if (LETTER_KIND(x) == L_BANG && b->s < MAXTOK && LETTER_KIND(b->t[b->s]) == L_BANG) {
		b->t[b->s] = MakeBang(BANG_VALUE(b->t[b->s]) + BANG_VALUE(x));
		return;
	}
	if (b->s == 0)
		tok_overflow();
	b->t[--b->s] = x;
}

/* b r */
static void
tb_append(tokbuf *b, const letter *r, int n) {
	int len = MAXTOK - b->s;
	if (n == 0)
		return;
	if (b->s < n)
		tok_overflow();
	memmove(b->t + b->s - n, b->t + b->s, (size_t)len * sizeof(letter));
	memcpy(b->t + MAXTOK - n, r, (size_t)n * sizeof(letter));
	b->s -= n;
}

/* the first X(KONST,.) of a result (-1 if none) */
static long
tb_konst(const tokbuf *b) {
	return WeightKonstIndex(b->t + b->s, MAXTOK - b->s);
}

/* x r: a token in front of the rest of an operand */
static int
with_head(letter x, const letter *r, int n, letter *out) {
	if (n + 1 > MAXTOK)
		tok_overflow();
	out[0] = x;
	memcpy(out + 1, r, (size_t)n * sizeof(letter));
	return n + 1;
}

#ifdef WDEBUG
/* the string form of tokens, from its character k (the debugging prints of the string form) */
static const char *
tok_string(const letter *tok, int n, int k) {
	static char buf[4][32 * MAXLETTERS + 64];
	static int i = 0;
	char *s;
	i = (i + 1) % 4;
	s = buf[i];
	WordToString(tok, n, 0, s, sizeof(buf[0]));
	return ((size_t)k <= strlen(s)) ? s + k : s + strlen(s);
}
#define TOKS(tok, n, k) tok_string((tok), (n), (k))
#define TBS(r) tok_string((r)->t + (r)->s, MAXTOK - (r)->s, 0)
#endif

static int product1(const letter *a, int na, const letter *b, int nb, tokbuf *a1, tokbuf *b1);

/* the value of a function on the constant k (it was evaluated when it had all its arguments) */
static void
EvaluateFunction(long fi, long k) {
	if (f[fi].narg == 1) { /* valuto la funzione di 1 variabile*/
#ifdef WDEBUG
		printf("%d) function evaluation (1)\n", rank);
#endif
		StoreComputedValue(f[fi].type, ((USERTYPE(*)(USERTYPE))f[fi].fun)(k_value[k]));
	} else if (f[fi].narg == 2) { /* valuto la funzione di 2 variabili */
#ifdef WDEBUG
		printf("%d) function evaluation (2)\n", rank);
#endif
		StoreComputedValue(f[fi].type, ((USERTYPE(*)(USERTYPE, USERTYPE))f[fi].fun)((f[fi].s)[0], k_value[k]));
	} else if (f[fi].narg == 3) { /* valuto la funzione di 3 variabili */
#ifdef WDEBUG
		printf("%d) function evaluation (3)\n", rank);
#endif
		StoreComputedValue(f[fi].type, ((USERTYPE(*)(USERTYPE, USERTYPE, USERTYPE))f[fi].fun)(
		                                   (f[fi].s)[0], (f[fi].s)[1], k_value[k]));
	} else
		printf("EXCEPTION\n");
#ifdef WDEBUG
	printf("--R-- %d ", kindex);
	pelcr_value_print(stdout, &k_value[kindex]);
	printf("\n%d) VALORE CALCOLATO ", rank);
	pelcr_value_print(stdout, &k_value[kindex]);
	printf("\n");
#endif
}

/***************** Algebra esterna ********************/
/* the two heads are external letters X(i1,l1), X(i2,l2) */
static int
product_external(const letter *a, int na, const letter *b, int nb, tokbuf *a1, tokbuf *b1) {
	long i1 = XL_SUB(a[0]), l1 = XL_VALUE(a[0]);
	long i2 = XL_SUB(b[0]), l2 = XL_VALUE(b[0]);
	const letter *ar = a + 1, *br = b + 1;
	int nar = na - 1, nbr = nb - 1;
	letter tmp[MAXTOK];
	int ft;

#ifdef WDEBUG
	printf("\nExtern Algebra --> %s\n", TOKS(a, na, 2));
	printf("\nExtern Algebra --> %s\n", TOKS(b, nb, 2));
	printf("Extern Algebra --> branch: %d , %d\n", (int)i1, (int)i2);
	printf("Extern Algebra -->  %s %s\n", TOKS(ar, nar, 0), TBS(a1));
	printf("Extern Algebra -->  %s %s\n", TOKS(br, nbr, 0), TBS(b1));
#endif

	if ((i1 == TYPE) && (i2 == ARG)) {
#ifdef WDEBUG
		printf("\t%d) TYPE ARG\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(a1, MakeX(SYNC, (t[l1][1] == TIN) ? l2 - 1 : l2, 0));
		return 12;
	}

	else if ((i1 == TYPE) && (i2 == ARGLAST)) {
#ifdef WDEBUG
		printf("\t%d) TYPE LASTARG\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(a1, MakeX(SYNC, (t[l1][1] == TIN) ? l2 - 1 : l2, 0));
		if (t[l1][1] == TOUT)
			return 40 + (int)(l2 % 2);
		else
			return 13;
	}

	else if ((i1 == ARG) && (i2 == TYPE)) {
#ifdef WDEBUG
		printf("\t%d) ARG TYPE\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(b1, MakeX(SYNC, (t[l2][1] == TIN) ? l1 - 1 : l1, 0));
		return 14;
	}

	else if ((i1 == ARGLAST) && (i2 == TYPE)) {
#ifdef WDEBUG
		printf("\t%d) ARG TYPE\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(b1, MakeX(SYNC, (t[l2][1] == TIN) ? l1 - 1 : l1, 0));
		if (t[l2][1] == TOUT)
			return 42 + (int)(l1 % 2);
		else
			return 15;
	}

	else if ((i1 == SYNC) && (i2 == ARG)) {
#ifdef WDEBUG
		printf("\t%d) SYNC ARG\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(a1, MakeX(SYNC, l2, 0));
		return 16;
	}

	else if ((i1 == ARG) && (i2 == SYNC)) {
#ifdef WDEBUG
		printf("\t%d) ARG SYNC\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(b1, MakeX(SYNC, l1, 0));
		return 17;
	}

	else if ((i1 == SYNC) && (i2 == FUNC)) {
#ifdef WDEBUG
		printf("\t%d) SYNC FUNC\n", rank);
#endif
		if (l1 == 0) {
			nbr = with_head(MakeX(FUNC, l2, 0), br, nbr, tmp);
			br = tmp;
		}
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		if (l1 == 0) {
			ft = findType(f[l2].type);
			tb_prefix(a1, MakeX(TYPE, ft, 0));
		} else if (l1 == f[l2].narg) {
			ft = findType(f[l2].type);
			tb_prefix(a1, MakeX(TYPE, ft + 1, 0));
			tb_prefix(b1, MakeX(FUNC, l2, 0));
		} else
			return 0;
		return 18;
	}

	else if ((i1 == FUNC) && (i2 == SYNC)) {
#ifdef WDEBUG
		printf("\t%d) FUNC SYNC\n", rank);
#endif
		if (l2 == 0) {
			nar = with_head(MakeX(FUNC, l1, 0), ar, nar, tmp);
			ar = tmp;
		}
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		if (l2 == 0) {
			ft = findType(f[l1].type);
			tb_prefix(b1, MakeX(TYPE, ft, 0));
		} else if (l2 == f[l1].narg) {
			ft = findType(f[l1].type);
			tb_prefix(a1, MakeX(FUNC, l1, 0));
			tb_prefix(b1, MakeX(TYPE, ft + 1, 0));
		} else
			return 0;
		return 19;
	}

	else if ((i1 == KONST) && (i2 == FUNC)) {
#ifdef WDEBUG
		printf("%d) CONST-FUNC WAIT %d, NARG %d\n", rank, f[l2].wait, f[l2].narg);
#endif
		if (f[l2].wait == f[l2].narg) {
			EvaluateFunction(l2, l1);
			if (!product1(ar, nar, br, nbr, a1, b1))
				return 0;
			tb_prefix(a1, MakeX(KONST, kindex, 0));
			tb_prefix(b1, MakeX(FUNC, l2, 0));
			return 20;
		} else {
			/* valuto parzialmente la funzione */
#ifdef WDEBUG
			printf("%d) PARTIAL EVAL FUNC\n", rank);
#endif
			pelcr_value_set(&(f[l2].s)[f[l2].wait - 1], &k_value[l1]);
			f[l2].wait++;
			if (!product1(ar, nar, br, nbr, a1, b1))
				return 0;
			tb_prefix(b1, MakeX(FUNC, l2, 0));
			return 21;
		}
	}

	else if ((i1 == FUNC) && (i2 == KONST)) {
#ifdef WDEBUG
		printf("%d) FUNC-CONST WAIT %d, NARG %d\n", rank, f[l1].wait, f[l1].narg);
#endif
		if (f[l1].wait == f[l1].narg) {
			EvaluateFunction(l1, l2);
			if (!product1(ar, nar, br, nbr, a1, b1))
				return 0;
			tb_prefix(b1, MakeX(KONST, kindex, 0));
			tb_prefix(a1, MakeX(FUNC, l1, 0));
			return 22;
		} else {
			/* valuto parzialmente la funzione */
#ifdef WDEBUG
			printf("%d) PARTIAL EVAL FUNC\n", rank);
#endif
			pelcr_value_set(&(f[l1].s)[f[l1].wait - 1], &k_value[l2]);
			f[l1].wait++;
			if (!product1(ar, nar, br, nbr, a1, b1))
				return 0;
			tb_prefix(a1, MakeX(FUNC, l1, 0));
			return 23;
		}
	}

	else if ((i1 == FUNC) && (i2 == FUNC)) {
#ifdef WDEBUG
		printf("\t%d) FUNC FUNC\n", rank);
#endif
		if ((l1 == l2) && (product1(ar, nar, br, nbr, a1, b1)))
			return 24;
		else
			return 0;
	}

	else if (((i1 == SYNC) && (i2 == SYNC)) || ((i1 == TYPE) && (i2 == TYPE))) {
		int res;
#ifdef WDEBUG
		printf("\t%d) SYNC SYNC\n", rank);
		printf("--> %s, %s\n", TOKS(ar, nar, 0), TOKS(br, nbr, 0));
#endif
		res = product1(ar, nar, br, nbr, a1, b1);
#ifdef WDEBUG
		printf("%d\n", res);
		printf("%d , %d\n", (int)l1, (int)l2);
#endif
		if ((l1 == l2) && (res)) {
#ifdef WDEBUG
			printf("%d) TYPE-TYPE\n", rank);
			printf("%s, %s\n", TBS(a1), TBS(b1));
#endif
			return 25;
		} else
			return 0;
	}

	/********************* Interazioni relative all'if_then_else ***********/

	else if ((i1 == ITE) && (i2 == KONST)) {
#ifdef WDEBUG
		printf("\t%d) ITE CONST\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(a1, MakeX(ITE, pelcr_value_is_zero(&k_value[l2]) ? 2 : 1, 0));
		return 26;
	}

	else if ((i1 == KONST) && (i2 == ITE)) {
#ifdef WDEBUG
		printf("\t%d) KONST ITE\n", rank);
#endif
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		tb_prefix(b1, MakeX(ITE, pelcr_value_is_zero(&k_value[l1]) ? 2 : 1, 0));
		return 27;
	}

	else if ((i1 == ITE) && (i2 == ITE)) {
#ifdef WDEBUG
		printf("\t%d) ITE ITE\n", rank);
#endif
		if (l1 == l2)
			return product1(ar, nar, br, nbr, a1, b1) ? 28 : 0;
		else
			return 0;
	}

	else if ((i1 == ITE) && (i2 == SYNC)) {
#ifdef WDEBUG
		printf("\t%d) ITE SYNC\n", rank);
#endif
		/* (the string form also had a case l2 == 1 here, under l2 == 0: never taken) */
		if (l2 == 0 && l1 == 0) {
			nar = with_head(MakeX(ITE, 0, 0), ar, nar, tmp);
			return product1(tmp, nar, br, nbr, a1, b1) ? 29 : 0;
		} else
			return 0;
	}

	else if ((i1 == SYNC) && (i2 == ITE)) {
#ifdef WDEBUG
		printf("\t%d) SYNC ITE\n", rank);
#endif
		if (l1 == 0 && l2 == 0) {
			nbr = with_head(MakeX(ITE, 0, 0), br, nbr, tmp);
			br = tmp;
		}
		if (!product1(ar, nar, br, nbr, a1, b1))
			return 0;
		if (l1 == 0 && l2 == 0)
			return 31;
		else if ((l1 == 1) && (l2 == 1 || l2 == 2)) {
			tb_prefix(b1, MakeX(ITE, l2, 0));
			return 32;
		} else
			return 0;
	}

	return 0;
}

static int product_core(int, const letter *, int, const letter *, int, tokbuf *, tokbuf *);

/* the flags of product_core: the speculative blocks (PELCR_SPEC) and the words without external letters
   or choices, where the rules of the fused letters apply (PELCR_SAFE); with external letters the ordinary
   route keeps the updates of the reference counts of the external constants letter by letter */
#define PF_SPEC 1
#define PF_PLAIN 2

/* The speculative product (PELCR_SPEC=1, experimental, off by default; from Safe-PELCR,
   code/speculative/spec.patch, ported to the chains of a repeated w).  A block of w letters met
   by a positive "!g" is crossed in one step: the bang commutes with each w while it stays above
   the bangs met in the block (gap > pending), and the block is accepted if it has at least two w.
   The accepted prefix is a cut in the token vector: no new letter, nothing new in the messages.
   When the bang is no longer above (a comparison needs the names) the block stops there and the
   classical rules go on from the first w not crossed: nothing is undone and no combustion is
   repeated.  The result is the one of the classical rules (Safe-PELCR, Theorem 1); only the
   number of steps changes.  A chain of a repeated w (L_RUN) stops the block: the chain has its
   own rule, one step for the whole chain.  Only on words without external letters (L_X, L_C).
   Statistics (PrintResult): steps of the product, blocks, w crossed in blocks, blocks stopped. */
long spec_steps = 0, spec_probes = 0, spec_blocks = 0, spec_crossed = 0, spec_opened = 0;

int
SpecOn(void) {
	static int on = -1;

	if (on < 0) {
		const char *e = getenv("PELCR_SPEC");
		on = (e != NULL && e[0] != '\0' && e[0] != '0');
	}
	return on;
}

/* x begins with w, y with a positive bang; -1: the classical rules go on */
static int
block_step(int fl, const letter *x, int nx, const letter *y, int ny, tokbuf *rx, tokbuf *ry, int left) {
	wexp gap = BANG_VALUE(y[0]), level = 0, pending = 0, next;
	letter tmp[MAXTOK];
	const letter *tail;
	int count = 0, stop = 0, i, n, ok;

	if (nx < 2 || (LETTER_KIND(x[1]) != L_W && LETTER_KIND(x[1]) != L_BANG))
		return -1;
	spec_probes++;
	for (i = 0; i < nx; ++i) {
		if (LETTER_KIND(x[i]) == L_BANG) {
			pending = BANG_VALUE(x[i]);
			continue;
		}
		if (LETTER_KIND(x[i]) != L_W)
			break; /* also a chain L_RUN */
		if (gap <= pending) {
			spec_opened++;
			break;
		}
		next = gap - pending + GEN_LIFT(x[i]) - 1;
		if (next > WEXP_MAX)
			return -1;
		level += pending;
		pending = 0;
		gap = next;
		stop = i + 1;
		++count;
	}
	if (count < 2)
		return -1;
	spec_blocks++;
	spec_crossed += count;
	tail = y + 1;
	n = ny - 1;
	if (gap) {
		n = with_head(MakeBang(gap), tail, n, tmp);
		tail = tmp;
	}
	ok = left ? product_core(fl, x + stop, nx - stop, tail, n, rx, ry) : product_core(fl, tail, n, x + stop, nx - stop, ry, rx);
	if (!ok)
		return 0;
	if (level)
		tb_prefix(ry, MakeBang(level));
	for (i = stop; i > 0; --i)
		tb_prefix(rx, x[i - 1]);
	return left ? 9 : 8;
}

static int
product1(const letter *a, int na, const letter *b, int nb, tokbuf *a1, tokbuf *b1) {
	return product_core(0, a, na, b, nb, a1, b1);
}

/* no external letters: the speculative product applies */
static int
plain_tokens(const letter *t, int n) {
	int i;

	for (i = 0; i < n; ++i)
		if (LETTER_KIND(t[i]) == L_X || LETTER_KIND(t[i]) == L_C)
			return 0;
	return 1;
}

/* ---- the rules of the fused letters (PELCR_SAFE, h/fused.h, agents/safe-fresh.md section 4) ---- */

/* the tokens of the fused letter at the head of x written out, then the rest of x */
static int
fz_tokens(const letter *x, int nx, letter *out) {
	int len = FusedLength(x[0]), i, j = 0;
	wexp prev = 0;
	if (2 * len + nx > MAXTOK)
		tok_overflow();
	for (i = 0; i < len; i++) {
		letter y = FusedLetter(x[0], i);
		wexp n = LETTER_EXP(y);
		if (n > prev) {
			out[j++] = MakeBang(n - prev);
			prev = n;
		}
		out[j++] = LETTER_WITH_EXP(y, 0);
	}
	memcpy(out + j, x + 1, (size_t)(nx - 1) * sizeof(letter));
	return j + nx - 1;
}

/* R4, the dissolution: the fused letter at the head of x becomes its first letter, the increment to the
   second one and the rest of the run (still fused when it has at least two letters), then the rest of x */
static int
fz_peel(const letter *x, int nx, letter *out) {
	int j = 0, len = FusedLength(x[0]);
	letter first = FusedLetter(x[0], 0), second = FusedLetter(x[0], 1);
	if (nx + 3 > MAXTOK)
		tok_overflow();
	out[j++] = LETTER_WITH_EXP(first, 0);
	if (LETTER_EXP(second) > 0)
		out[j++] = MakeBang(LETTER_EXP(second));
	if (len == 2)
		out[j++] = LETTER_WITH_EXP(second, 0);
	else {
		long sfx = FusedSuffix(x[0]);
		if (sfx < 0) /* the table is full: the whole run written out */
			return fz_tokens(x, nx, out);
		out[j++] = MakeFused(sfx, 0);
	}
	memcpy(out + j, x + 1, (size_t)(nx - 1) * sizeof(letter));
	return j + nx - 1;
}

/* the name of the first generator met at the head of an operand (-1: not a w) */
static long
fz_first_name(letter h) {
	int k = LETTER_KIND(h);
	if (k == L_W || k == L_RUN)
		return GEN_INDEX(h);
	if (k == L_F)
		return GEN_INDEX(FusedLetter(h, 0));
	return -1;
}

/* R1: x begins with a fused letter, y with a positive "!g".  If g > T the run is crossed from above in one
   step: the opposite increment becomes g + D - span, the fused letter is restored on its side and "!span"
   is put in front of the opposite result.  Otherwise R4. */
static int
fused_block(int fl, const letter *x, int nx, const letter *y, int ny, tokbuf *rx, tokbuf *ry, int left) {
	letter tmp[MAXTOK];
	wexp g = BANG_VALUE(y[0]), T = FusedT(x[0]), D = FusedD(x[0]), span = FusedSpan(x[0]);
	int n, ok;
	if (g > T && g + D - span <= WEXP_MAX) {
		wexp gap = g + D - span;
		const letter *tail = y + 1;
		n = ny - 1;
		if (gap) {
			n = with_head(MakeBang(gap), tail, n, tmp);
			tail = tmp;
		}
		fz_blocks++;
		ok = left ? product_core(fl, x + 1, nx - 1, tail, n, rx, ry) : product_core(fl, tail, n, x + 1, nx - 1, ry, rx);
		if (!ok)
			return 0;
		if (span)
			tb_prefix(ry, MakeBang(span));
		tb_prefix(rx, x[0]);
		return left ? 9 : 8;
	}
	fz_opened++;
	n = fz_peel(x, nx, tmp);
	return left ? product_core(fl, tmp, n, y, ny, rx, ry) : product_core(fl, y, ny, tmp, n, ry, rx);
}

/* R3'' (see fused_step): x begins with a fused letter, y with plain tokens.  -1 if the rule does not apply */
static int
fused_plain_prefix_side(int fl, const letter *x, int nx, const letter *y, int ny, tokbuf *rx, tokbuf *ry, int left) {
	letter f = x[0], rest[MAXTOK];
	int len = FusedLength(f), k = 0, j = 0, n = 0, r, i;
	wexp prev = 0; /* the relative index of the last letter of the run matched */
	/* match the letters of the run with the tokens of y: letter i needs the increment n_i - n_{i-1} (a bang
	   token when positive) and then the same w */
	while (k < len && j < ny) {
		letter z = FusedLetter(f, k);
		wexp d = LETTER_EXP(z) - prev;
		int jj = j;
		if (d > 0) {
			if (LETTER_KIND(y[jj]) != L_BANG || BANG_VALUE(y[jj]) != d)
				break;
			jj++;
			if (jj >= ny)
				break;
		}
		if (LETTER_KIND(y[jj]) != L_W || LETTER_WITH_EXP(y[jj], 0) != LETTER_WITH_EXP(z, 0))
			break;
		prev = LETTER_EXP(z);
		j = jj + 1;
		k++;
	}
	if (k == 0 || (k < len && j < ny))
		return -1; /* nothing in common, or the two diverge inside the run */
	/* k letters in common (the whole run, or all of y): the rest of the run, then the rest of x */
	if (k < len) {
		wexp next = LETTER_EXP(FusedLetter(f, k));
		if (nx + 2 > MAXTOK)
			tok_overflow();
		if (next > prev)
			rest[n++] = MakeBang(next - prev);
		if (len - k >= 2) {
			long sfx = FusedSuffixFrom(f, k);
			if (sfx < 0)
				return -1;
			rest[n++] = MakeFused(sfx, 0);
		} else
			rest[n++] = LETTER_WITH_EXP(FusedLetter(f, k), 0);
	}
	if (n + nx - 1 > MAXTOK)
		tok_overflow();
	for (i = 1; i < nx; i++)
		rest[n++] = x[i];
	fz_prefixes++;
	r = left ? product_core(fl, rest, n, y + j, ny - j, rx, ry) : product_core(fl, y + j, ny - j, rest, n, ry, rx);
	if (!r)
		return 0;
	if (prev) {
		tb_prefix(rx, MakeBang(prev));
		tb_prefix(ry, MakeBang(prev));
	}
	return 4;
}

static int
fused_plain_prefix(int fl, const letter *a, int na, const letter *b, int nb, tokbuf *a1, tokbuf *b1) {
	if (LETTER_KIND(a[0]) == L_F)
		return fused_plain_prefix_side(fl, a, na, b, nb, a1, b1, 1);
	return fused_plain_prefix_side(fl, b, nb, a, na, b1, a1, 0);
}

/* a fused letter at the head of a or b: R1 (crossed from above), R3 (two copies of the same run at the
   same index annihilate), R3' (a run against a longer run that begins with it: the common prefix annihilates
   and the rest of the longer run goes on), otherwise R4 on the fused heads.  A dissolution of a safe run at its own index
   against a letter with the name of its first letter is a mixed annihilation (agents/safe-fresh.md,
   section 5): counted if the whole product succeeds (product) */
static int
fused_step(int fl, const letter *a, int na, const letter *b, int nb, tokbuf *a1, tokbuf *b1) {
	letter ta[MAXTOK], tbb[MAXTOK];
	int ka = LETTER_KIND(a[0]), kb = LETTER_KIND(b[0]), r;
	if (fl & PF_PLAIN) {
		if (ka == L_F && kb == L_BANG)
			return fused_block(fl, a, na, b, nb, a1, b1, 1);
		if (kb == L_F && ka == L_BANG)
			return fused_block(fl, b, nb, a, na, b1, a1, 0);
		if (ka == L_F && kb == L_F && LETTER_PAYLOAD(a[0]) == LETTER_PAYLOAD(b[0])) {
			wexp span = FusedSpan(a[0]);
			fz_anns++;
			r = product_core(fl, a + 1, na - 1, b + 1, nb - 1, a1, b1);
			if (!r)
				return 0;
			if (span) {
				tb_prefix(a1, MakeBang(span));
				tb_prefix(b1, MakeBang(span));
			}
			return 4;
		}
		if (ka == L_F && kb == L_F) { /* R3': one run begins with the other */
			int sa = FusedLength(a[0]) < FusedLength(b[0]);
			letter sh = sa ? a[0] : b[0], lo = sa ? b[0] : a[0];
			if (FusedIsPrefix(sh, lo)) {
				letter rest[MAXTOK];
				int k = FusedLength(sh), n = 0, len = FusedLength(lo);
				wexp span = FusedSpan(sh), next = LETTER_EXP(FusedLetter(lo, k));
				const letter *lrest = sa ? b + 1 : a + 1;
				int nlrest = sa ? nb - 1 : na - 1;
				if (nlrest + 2 > MAXTOK)
					tok_overflow();
				if (next > span) /* the index of the rest of the longer run, after the common prefix */
					rest[n++] = MakeBang(next - span);
				if (len - k >= 2) {
					long sfx = FusedSuffixFrom(lo, k);
					if (sfx >= 0)
						rest[n++] = MakeFused(sfx, 0);
					else { /* the table is full: the rest written out */
						int i;
						wexp prev = next;
						for (i = k; i < len; i++) {
							letter y = FusedLetter(lo, i);
							if (n + nlrest + 2 > MAXTOK)
								tok_overflow();
							if (LETTER_EXP(y) > prev) {
								rest[n++] = MakeBang(LETTER_EXP(y) - prev);
								prev = LETTER_EXP(y);
							}
							rest[n++] = LETTER_WITH_EXP(y, 0);
						}
					}
				} else
					rest[n++] = LETTER_WITH_EXP(FusedLetter(lo, k), 0);
				memcpy(rest + n, lrest, (size_t)nlrest * sizeof(letter));
				n += nlrest;
				fz_prefixes++;
				r = sa ? product_core(fl, a + 1, na - 1, rest, n, a1, b1) : product_core(fl, rest, n, b + 1, nb - 1, a1, b1);
				if (!r)
					return 0;
				if (span) {
					tb_prefix(a1, MakeBang(span));
					tb_prefix(b1, MakeBang(span));
				}
				return 4;
			}
		}
	}
	if ((fl & PF_PLAIN) && ((ka == L_F) != (kb == L_F))) {
		/* R3'': a fused run against the same letters written out (a copy that was not fused, or was fused
		   otherwise): the common letters annihilate in one step, when they are the whole run or the whole rest
		   of the other operand */
		r = fused_plain_prefix(fl, a, na, b, nb, a1, b1);
		if (r >= 0)
			return r;
	}
	if ((fl & PF_PLAIN) && SafeClosed() && ((ka == L_F && FusedSafe(a[0])) || (kb == L_F && FusedSafe(b[0])))) {
		/* R4': a safe run closed forever against a letter that is not a copy of it, at its own index */
		fz_closed++;
		if ((ka == L_F && FusedErasable(a[0])) || (kb == L_F && FusedErasable(b[0])))
			fz_closed_lift1++; /* a run of lift 1 tested at its level: erasing it would change this product */
		return 0;
	}
	if (((ka == L_F && FusedSafe(a[0])) || (kb == L_F && FusedSafe(b[0]))) && fz_first_name(a[0]) >= 0
	    && fz_first_name(a[0]) == fz_first_name(b[0]))
		fz_mixed_pending++;
	fz_opened++;
	if (ka == L_F) {
		na = fz_peel(a, na, ta);
		a = ta;
	}
	if (kb == L_F) {
		nb = fz_peel(b, nb, tbb);
		b = tbb;
	}
	return product_core(fl, a, na, b, nb, a1, b1);
}
/* ---- end of the rules of the fused letters ---- */

/* a^* b = b1 a1^* on two words in token form; 0 if a^* b = 0.  The return value tells
   which rule applied (40, 42: change of polarity, see NodeCombustion). */
static int
product_core(int spec, const letter *a, int na, const letter *b, int nb, tokbuf *a1, tokbuf *b1) {
	letter ha, hb, tmp[MAXTOK];
	int ka, kb, n, r;
	wexp px;
	long k;

	spec_steps++;
	if (na == 0) {
		tb_append(b1, b, nb);
		return 1;
	}
	if (nb == 0) {
		tb_append(a1, a, na);
		return 2;
	}
	ha = a[0];
	hb = b[0];
	ka = LETTER_KIND(ha);
	kb = LETTER_KIND(hb);

	if (ka == L_F || kb == L_F)
		return fused_step(spec, a, na, b, nb, a1, b1);

	if (ka == L_RUN || kb == L_RUN) {
		if (ka == L_RUN && kb == L_BANG) {
			/* w (!s w)^(k-1) against !n: k commutations, the other side raised by s each time and
			   lowered by s at each "!s" of the chain: !(n+s) after the chain, (k-1)s on its result */
			long c = RUN_TOK_COUNT(ha);
			wexp s = RUN_STEP(ha);
			n = with_head(MakeBang(BANG_VALUE(hb) + s), b + 1, nb - 1, tmp);
			r = product_core(spec, a + 1, na - 1, tmp, n, a1, b1);
			if (!r)
				return 0;
			if (c > 1)
				tb_prefix(b1, MakeBang((wexp)(c - 1) * s));
			tb_prefix(a1, ha);
			k = tb_konst(b1);
			if (k >= 0)
				k_refs[k] += c;
			return 9;
		}
		if (ka == L_BANG && kb == L_RUN) {
			long c = RUN_TOK_COUNT(hb);
			wexp s = RUN_STEP(hb);
			n = with_head(MakeBang(BANG_VALUE(ha) + s), a + 1, na - 1, tmp);
			r = product_core(spec, tmp, n, b + 1, nb - 1, a1, b1);
			if (!r)
				return 0;
			if (c > 1)
				tb_prefix(a1, MakeBang((wexp)(c - 1) * s));
			tb_prefix(b1, hb);
			k = tb_konst(a1);
			if (k >= 0)
				k_refs[k] += c;
			return 8;
		}
		/* anything else meets the first copy: the chain is peeled */
		{
			letter x = (ka == L_RUN) ? ha : hb, w0 = run_letter(x, 0);
			long c = RUN_TOK_COUNT(x);
			const letter *rest = (ka == L_RUN) ? a + 1 : b + 1;
			int nr = (ka == L_RUN) ? na - 1 : nb - 1, j = 0;
			if (nr + 3 > MAXTOK)
				tok_overflow();
			tmp[j++] = w0;
			tmp[j++] = MakeBang(RUN_STEP(x));
			tmp[j++] = (c - 1 >= 2) ? run_tok(w0, c - 1) : w0;
			memcpy(tmp + j, rest, (size_t)nr * sizeof(letter));
			if (ka == L_RUN)
				return product_core(spec, tmp, j + nr, b, nb, a1, b1);
			else
				return product_core(spec, a, na, tmp, j + nr, a1, b1);
		}
	}

	if ((spec & PF_SPEC) && (ka == L_W) && (kb == L_BANG)) {
		r = block_step(spec, a, na, b, nb, a1, b1, 1);
		if (r >= 0)
			return r;
	} else if ((spec & PF_SPEC) && (kb == L_W) && (ka == L_BANG)) {
		r = block_step(spec, b, nb, a, na, b1, a1, 0);
		if (r >= 0)
			return r;
	}

	if (((ka == L_P) && (kb == L_P)) || ((ka == L_Q) && (kb == L_Q))) {
		if (product_core(spec, a + 1, na - 1, b + 1, nb - 1, a1, b1)) {
			local_family_reductions++;
			return 3;
		} else
			return 0;
	}

	else if (IS_GEN_LETTER(ha) && IS_GEN_LETTER(hb)) {
		/* w(i,l): fan generator; c(h,1): choice generator (component 0 of Lambda*_nd only).
		   x^* y = 1 if x = y, 0 otherwise (ANNIHILATION) */
		if (ka != kb)
			return 0;
		if (GEN_INDEX(ha) == GEN_INDEX(hb))
			return product_core(spec, a + 1, na - 1, b + 1, nb - 1, a1, b1) ? 4 : 0;
		else
			return 0;
	}

	else if ((ka == L_BANG) && (kb == L_BANG)) {
		wexp p1 = BANG_VALUE(ha), p2 = BANG_VALUE(hb);
		if (p1 == p2) {
			r = product_core(spec, a + 1, na - 1, b + 1, nb - 1, a1, b1);
			if (!r)
				return 0;
			tb_prefix(a1, MakeBang(p1));
			tb_prefix(b1, MakeBang(p1));
			if ((r == 30) || (r == 31) || (r == 32) || (r == 33))
				return r;
			else
				return 5;
		} else if (p1 < p2) {
			n = with_head(MakeBang(p2 - p1), b + 1, nb - 1, tmp);
			if (!product_core(spec, a + 1, na - 1, tmp, n, a1, b1))
				return 0;
			tb_prefix(a1, MakeBang(p1));
			tb_prefix(b1, MakeBang(p1));
			return 6;
		} else {
			n = with_head(MakeBang(p1 - p2), a + 1, na - 1, tmp);
			if (!product_core(spec, tmp, n, b + 1, nb - 1, a1, b1))
				return 0;
			tb_prefix(a1, MakeBang(p2));
			tb_prefix(b1, MakeBang(p2));
			return 7;
		}
	}

	else if ((ka == L_BANG) && IS_GEN_LETTER(hb)) {
		/* !(u)^* x = x !^{e(x)}(u)^* (COMMUTATION, x = w or c of lift e(x)) */
		px = BANG_VALUE(ha) + GEN_LIFT(hb) - 1;
		if (px != 0) {
			n = with_head(MakeBang(px), a + 1, na - 1, tmp);
			r = product_core(spec, tmp, n, b + 1, nb - 1, a1, b1);
		} else
			r = product_core(spec, a + 1, na - 1, b + 1, nb - 1, a1, b1);
		if (!r)
			return 0;
		tb_prefix(b1, hb);
		k = tb_konst(a1);
		if (k >= 0)
			k_refs[k]++;
		return 8;
	}

	else if (IS_GEN_LETTER(ha) && (kb == L_BANG)) {
		px = BANG_VALUE(hb) + GEN_LIFT(ha) - 1;
		if (px != 0) {
			n = with_head(MakeBang(px), b + 1, nb - 1, tmp);
			r = product_core(spec, a + 1, na - 1, tmp, n, a1, b1);
		} else
			r = product_core(spec, a + 1, na - 1, b + 1, nb - 1, a1, b1);
		if (!r)
			return 0;
		tb_prefix(a1, ha);
		k = tb_konst(b1);
		if (k >= 0)
			k_refs[k]++;
		return 9;
	}

	else if ((ka == L_BANG) && ((kb == L_P) || (kb == L_Q))) {
		/* !(u)^* x = x !(u)^* for x = p, q of lift 1 (COMMUTATION) */
		if (!product_core(spec, a, na, b + 1, nb - 1, a1, b1))
			return 0;
		tb_prefix(b1, hb);
		return 50;
	}

	else if (((ka == L_P) || (ka == L_Q)) && (kb == L_BANG)) {
		/* x^* !(u) = !(u) x^* for x = p, q of lift 1 (COMMUTATION) */
		if (!product_core(spec, a + 1, na - 1, b, nb, a1, b1))
			return 0;
		tb_prefix(a1, ha);
		return 51;
	}

	/* (the string form skipped the letter 1 here: the integer form has no such letter) */

	else if ((ka == L_X) && (kb == L_X))
		return product_external(a, na, b, nb, a1, b1);

	return 0;
}

/* ---------------------------------------------------------------------------
   The non-deterministic dynamic algebra Lambda*_nd = Lambda* (x) Lambda*
   (reduced square, Definition ndexgoi2 of the ND-PELCR article):
       P = (1,p),  Q = (1,q),  W_j = (w_j,w_j),  C_h = (w_h,1) with e(w_h) = 1;
   products, involution and lift are componentwise, and a pair with a zero
   component is 0.

   A weight is a positive element: the word u1 of component 1 and, when component 0
   is not erase(u1), the word u0 of component 0 (h/weight.h), where erase(u1)
   deletes p, q and the external letters X(..).  Without u0 the weight is exact for
   every product of P, Q, W_j and lifts (component 0 of such a product is the same
   word without p and q), so choice-free computations keep the classical
   representation and the classical product.  Choice generators c(h,1) occur only in
   component 0; fan generators w(i,l) in both.
   --------------------------------------------------------------------------- */

/* a word in token form: "!n" before a letter whose index exceeds the previous one, and
   at the end up to t */
static int
to_tokens(const letter *l, int n, wexp tend, letter *out) {
	int k, j = 0;
	wexp cur = 0;
	for (k = 0; k < n; k++) {
		wexp m = LETTER_EXP(l[k]);
		if (m > cur) {
			out[j++] = MakeBang(m - cur);
			cur = m;
		}
		if (k + 1 < n && LETTER_KIND(l[k + 1]) == L_RUN) { /* a chain: one token */
			wexp last = LETTER_EXP(l[k + 1]);
			out[j++] = run_tok(l[k], (long)((last - m) / RUN_STEP(l[k]) + 1));
			cur = last;
			k++;
			continue;
		}
		out[j++] = LETTER_WITH_EXP(l[k], 0);
		if (LETTER_KIND(l[k]) == L_F) /* after a fused letter the index of its last letter */
			cur += FusedSpan(l[k]);
	}
	if (tend > cur)
		out[j++] = MakeBang(tend - cur);
	return j;
}

/* tokens -> letters {x, m}; *t receives the index at the end */
static int
from_tokens(const letter *tok, int n, letter *out, int room, wexp *tend) {
	int k, j = 0;
	wexp cur = 0;
	for (k = 0; k < n; k++) {
		if (LETTER_KIND(tok[k]) == L_BANG)
			cur += BANG_VALUE(tok[k]);
		else if (LETTER_KIND(tok[k]) == L_RUN) {
			wexp last = cur + (wexp)(RUN_TOK_COUNT(tok[k]) - 1) * RUN_STEP(tok[k]);
			WeightExpCheck(last);
			if (j + 1 >= room)
				WeightCheck(MAXLETTERS + 1, "product");
			out[j++] = run_letter(tok[k], cur);
			out[j++] = run_tail(tok[k], last);
			cur = last;
		} else {
			WeightExpCheck(cur);
			if (j >= room)
				WeightCheck(MAXLETTERS + 1, "product");
			out[j++] = LETTER_WITH_EXP(tok[k], cur);
			if (LETTER_KIND(tok[k]) == L_F)
				cur += FusedSpan(tok[k]);
		}
	}
	WeightExpCheck(cur);
	*tend = cur;
	j = CompressWord(out, j);
	note_expanded(out, j);
	return j;
}

/* erase: the generators w, c of a word, with their indices */
static int
erase_word(const letter *l, int n, letter *out) {
	int k, j = 0;
	for (k = 0; k < n; k++)
		if (IS_GEN_LETTER(l[k]) || LETTER_KIND(l[k]) == L_RUN)
			out[j++] = l[k];
		else if (LETTER_KIND(l[k]) == L_F) {
			if (j + FusedLength(l[k]) > MAXTOK)
				tok_overflow();
			j += FusedExpand(l[k], out + j);
		}
	return CompressWord(out, j);
}

/* component 0 of a weight */
static int
component0(const weight *w, letter *out) {
	const letter *l = WLETTERS_C(w);
	if (!W_IS_PAIR(w))
		return erase_word(l, w->n1, out);
	memcpy(out, l + w->n1, (size_t)w->n0 * sizeof(letter));
	return w->n0;
}

/* the pair (u0,u1) into w, in the classical form when u0 = erase(u1) (nd_join): u1 as it
   is with its index at the end t1, u0 by its generators; in the pair form u1 without
   letters is the identity 1 */
static void
join(weight *w, const letter *u1, int n1, wexp t1, const letter *u0, int n0) {
	letter e1[MAXTOK], e0[MAXTOK];
	int ne1 = erase_word(u1, n1, e1);
	int ne0 = erase_word(u0, n0, e0);
	letter *l = WLETTERS(w);

	if (ne1 == ne0 && memcmp(e1, e0, (size_t)ne1 * sizeof(letter)) == 0) {
		WeightCheck(n1, "nd_join");
		memmove(l, u1, (size_t)n1 * sizeof(letter));
		w->n1 = n1;
		w->n0 = W_CLASSICAL;
		w->t1 = t1;
		w->one = 0;
	} else {
		WeightCheck(n1 + ne0, "nd_join");
		memmove(l, u1, (size_t)n1 * sizeof(letter));
		memcpy(l + n1, e0, (size_t)ne0 * sizeof(letter));
		w->n1 = n1;
		w->n0 = ne0;
		w->t1 = ((n1 == 0) ? 0 : t1);
		w->one = 0;
	}
}

static void
join_tokens(weight *w, const tokbuf *r1, const tokbuf *r0) {
	letter u1[MAXTOK], u0[MAXTOK];
	wexp t1, t0;
	int n1 = from_tokens(r1->t + r1->s, MAXTOK - r1->s, u1, MAXTOK, &t1);
	int n0 = from_tokens(r0->t + r0->s, MAXTOK - r0->s, u0, MAXTOK, &t0);
	join(w, u1, n1, t1, u0, n0);
}

static void
classical_tokens(weight *w, const tokbuf *r) {
	wexp t1;
	int n1 = from_tokens(r->t + r->s, MAXTOK - r->s, WLETTERS(w), MAXLETTERS, &t1);
	if (SafeErase()) /* the safe runs of lift 1 of a residual erased (PELCR_SAFE_ERASE) */
		n1 = EraseSafeRuns(WLETTERS(w), n1);
	w->n1 = n1;
	w->n0 = W_CLASSICAL;
	w->t1 = t1;
	w->one = 0;
}

/* ---- PELCR_SAFE_CHECK: a product with fused letters against product_core on the words written out ---- */

/* the tokens of a word with its fused letters written out */
static int
fz_plain_tokens(const letter *t, int n, letter *out) {
	int k, i, j = 0;
	if (WordXLetters(t, n) > MAXLETTERS) /* too long for the classical product: not checked */
		return -1;
	for (k = 0; k < n; k++) {
		if (LETTER_KIND(t[k]) == L_F) {
			wexp prev = 0;
			for (i = 0; i < FusedLength(t[k]); i++) {
				letter y = FusedLetter(t[k], i);
				if (j + 2 > MAXTOK)
					return -1;
				if (LETTER_EXP(y) > prev) {
					out[j++] = MakeBang(LETTER_EXP(y) - prev);
					prev = LETTER_EXP(y);
				}
				out[j++] = LETTER_WITH_EXP(y, 0);
			}
		} else {
			if (j + 1 > MAXTOK)
				return -1;
			out[j++] = t[k];
		}
	}
	return j;
}

/* the letters of a result written out one at a time (chains and fused runs), without a buffer: the
   comparison of two results of any length */
typedef struct fz_it {
	const tokbuf *r;
	int k;      /* the token */
	long sub;   /* the copy of a chain, the letter of a fused run */
	wexp cur;   /* the index before the token; at the end, the index at the end */
} fz_it;

static int
fz_next(fz_it *it, letter *out) {
	while (it->k < MAXTOK) {
		letter x = it->r->t[it->k];
		int kind = LETTER_KIND(x);
		if (kind == L_BANG) {
			it->cur += BANG_VALUE(x);
			it->k++;
		} else if (kind == L_RUN) {
			*out = run_letter(x, it->cur + (wexp)it->sub * RUN_STEP(x));
			if (++it->sub == RUN_TOK_COUNT(x)) {
				it->cur += (wexp)(RUN_TOK_COUNT(x) - 1) * RUN_STEP(x);
				it->sub = 0;
				it->k++;
			}
			return 1;
		} else if (kind == L_F) {
			letter y = FusedLetter(x, (int)it->sub);
			*out = LETTER_WITH_EXP(y, it->cur + LETTER_EXP(y));
			if (++it->sub == FusedLength(x)) {
				it->cur += FusedSpan(x);
				it->sub = 0;
				it->k++;
			}
			return 1;
		} else {
			*out = LETTER_WITH_EXP(x, it->cur);
			it->k++;
			return 1;
		}
	}
	return 0;
}

static int
fz_same_result(const tokbuf *x, const tokbuf *y) {
	fz_it a = {x, x->s, 0, 0}, b = {y, y->s, 0, 0};
	letter la, lb;
	int ea, eb;
	for (;;) {
		ea = fz_next(&a, &la);
		eb = fz_next(&b, &lb);
		if (ea != eb || (ea && la != lb))
			return 0;
		if (!ea)
			return a.cur == b.cur;
	}
}

static int
fz_has(const letter *t, int n) {
	int k;
	for (k = 0; k < n; k++)
		if (LETTER_KIND(t[k]) == L_F)
			return 1;
	return 0;
}

/* stable form in Lambda*_nd: a^* b = b1 a1^* (0 if a^* b = 0); a1 and b1 have room for
   MAXLETTERS letters */
int
product(const weight *a, const weight *b, weight *a1, weight *b1) {
	letter ta[MAXTOK], tb[MAXTOK], c[MAXTOK];
	tokbuf r1, s1, r0, s0;
	int na, nb, nc, out, fl;

	if (!W_IS_PAIR(a) && !W_IS_PAIR(b)) {
		int check = 0, ref = 0, fam = 0;
		tokbuf cr1, cs1;
		na = to_tokens(WLETTERS_C(a), a->n1, a->t1, ta);
		nb = to_tokens(WLETTERS_C(b), b->n1, b->t1, tb);
		fl = (plain_tokens(ta, na) && plain_tokens(tb, nb)) ? PF_PLAIN : 0;
		if (fl && SpecOn())
			fl |= PF_SPEC;
		if (SafeCheckOn() && (fz_has(ta, na) || fz_has(tb, nb))) {
			/* the reference: the same product on the words written out, without its side effects on
			   the counters */
			letter xa[MAXTOK], xb[MAXTOK];
			int nxa = fz_plain_tokens(ta, na, xa), nxb = fz_plain_tokens(tb, nb, xb);
			long steps = spec_steps, probes = spec_probes, blocks = spec_blocks, crossed = spec_crossed,
			     opened = spec_opened;
			int families = local_family_reductions;
			check = (nxa >= 0 && nxb >= 0);
			if (!check)
				fz_check_skipped++;
			else {
			tb_init(&cr1);
			tb_init(&cs1);
			ref = product_core(fl, xa, nxa, xb, nxb, &cr1, &cs1);
			fam = local_family_reductions - families;
			local_family_reductions = families;
			spec_steps = steps;
			spec_probes = probes;
			spec_blocks = blocks;
			spec_crossed = crossed;
			spec_opened = opened;
			}
		}
		tb_init(&r1);
		tb_init(&s1);
		fz_mixed_pending = 0;
		{
			int families = local_family_reductions;
			out = product_core(fl, ta, na, tb, nb, &r1, &s1);
			if (check) {
				fz_checked++;
				if ((out != 0) != (ref != 0) || local_family_reductions - families != fam
				    || (out && (!fz_same_result(&r1, &cr1) || !fz_same_result(&s1, &cs1)))) {
					char sa[4096], sb[4096];
					fprintf(stderr, "(%d) PELCR_SAFE_CHECK: the product with fused letters differs from the one "
					        "on the words written out (%d against %d, families %d against %d): %s ^* %s\n",
					        rank, out, ref, local_family_reductions - families, fam,
					        WeightToString(a, sa, sizeof(sa)), WeightToString(b, sb, sizeof(sb)));
					exit(-1);
				}
			}
		}
		if (out) {
			fz_mixed += fz_mixed_pending;
			classical_tokens(a1, &r1);
			classical_tokens(b1, &s1);
		}
		fz_mixed_pending = 0;
		return out;
	}

	/* component 0 first: it has no external letters, hence no side effects */
	nc = component0(a, c);
	na = to_tokens(c, nc, 0, ta);
	nc = component0(b, c);
	nb = to_tokens(c, nc, 0, tb);
	tb_init(&r0);
	tb_init(&s0);
	if (!product1(ta, na, tb, nb, &r0, &s0))
		return 0;
	na = to_tokens(WLETTERS_C(a), a->n1, a->t1, ta);
	nb = to_tokens(WLETTERS_C(b), b->n1, b->t1, tb);
	tb_init(&r1);
	tb_init(&s1);
	out = product1(ta, na, tb, nb, &r1, &s1);
	if (!out)
		return 0;
	join_tokens(a1, &r1, &r0);
	join_tokens(b1, &s1, &s0);
	return out;
}

int
isone(const weight *w) {
	return WeightIsOne(w);
}

/* ---- concatenation (ADDREV, rev.c) ---- */

static wexp
letter_lift(letter x) {
	return IS_GEN_LETTER(x) ? (wexp)GEN_LIFT(x) : 1;
}

/* a word of letters {x, m} in canonical order: indices non-decreasing, by the commutation
   y_n x_m = x_m y_{n+e(x)-1} (n > m) of positive letters */
static int canon_word_flat(letter *l, int n);

/* The canonical order of b a, b and a each in canonical order (WeightConcat), in one pass and without
   writing the chains out (2026-12-27; canon_word_flat, a bubble sort on the word written out, took
   almost all the time once ADDREV with PELCR_HOLD made chains of thousands of letters).  The parts are
   read as items: a letter, or a chain w(i,l) at e0, e0+s, ..., k copies (s = l - 1, its head and its
   tail L_RUN).  The commutation y_n x_m = x_m y_{n+e(x)-1} (n > m) moves a letter x of a before the
   letters y of b whose index, raised by what of a has passed already, is higher than its own, and each
   such y goes up by e(x) - 1.  A chain x of a moves as one piece: its copies are e(x) - 1 apart, and y
   goes up by just as much at each copy, so either every copy passes y or none does; it raises y by
   k (e(x) - 1).  A chain y of b is passed by x from its first copy above the index of x: the copies up
   to it stay before x, the others pass and go up.  CompressWord then joins the pieces of a chain. */
typedef struct citem {
	letter head;
	wexp e0, k, s;
} citem;

static int
canon_items(const letter *l, int n, citem *it) {
	int i, m = 0;
	for (i = 0; i < n; i++)
		if ((LETTER_KIND(l[i]) == L_RUN) && (m > 0)) {
			wexp s = RUN_STEP(l[i]);
			it[m - 1].s = s;
			it[m - 1].k = (LETTER_EXP(l[i]) - it[m - 1].e0) / s + 1;
		} else {
			it[m].head = l[i];
			it[m].e0 = LETTER_EXP(l[i]);
			it[m].k = 1;
			it[m].s = 0;
			m++;
		}
	return m;
}

static int
canon_emit(letter *out, int o, letter head, wexp e0, wexp k, wexp s) {
	wexp c;
	WeightExpCheck(e0 + (k - 1) * s);
	if (k >= RUN_MIN) {
		out[o++] = LETTER_WITH_EXP(head, e0);
		out[o++] = run_tail(head, e0 + (k - 1) * s);
	} else
		for (c = 0; c < k; c++)
			out[o++] = LETTER_WITH_EXP(head, e0 + c * s);
	return o;
}

static int
canon_merge(letter *out, const letter *b, int nb, const letter *a, int na) {
	static citem *ib = NULL, *ia = NULL;
	static int cap = 0;
	int mb, ma, i = 0, j = 0, o = 0;
	wexp shift = 0;

	if (nb + na > cap) {
		cap = nb + na;
		ib = (citem *)realloc(ib, (size_t)cap * sizeof(citem));
		ia = (citem *)realloc(ia, (size_t)cap * sizeof(citem));
		if ((ib == NULL) || (ia == NULL)) {
			fprintf(stderr, "(%d) PELCR: no memory for a concatenation of %d letters\n", rank, nb + na);
			exit(-1);
		}
	}
	mb = canon_items(b, nb, ib);
	ma = canon_items(a, na, ia);
	while (i < mb) {
		citem *y = &ib[i];
		wexp y0 = y->e0 + shift, yl = y0 + (y->k - 1) * y->s;
		if (j < ma) {
			citem *x = &ia[j];
			if ((y0 > x->e0) || (yl > x->e0)) {
				if (y0 <= x->e0) { /* x passes the copies of y above its index only */
					wexp p = (x->e0 - y0) / y->s + 1;
					o = canon_emit(out, o, y->head, y0, p, y->s);
					y->e0 += p * y->s;
					y->k -= p;
				}
				o = canon_emit(out, o, x->head, x->e0, x->k, x->s);
				shift += x->k * (letter_lift(x->head) - 1);
				j++;
				continue;
			}
		}
		o = canon_emit(out, o, y->head, y0, y->k, y->s);
		i++;
	}
	for (; j < ma; j++)
		o = canon_emit(out, o, ia[j].head, ia[j].e0, ia[j].k, ia[j].s);
	return o;
}

static int canon_word_room(letter *l, int n, int room);
static int
canon_word(letter *l, int n) {
	return canon_word_room(l, n, 2 * MAXTOK);
}
/* the same in a buffer of room letters (WeightConcat with the fused runs: any length) */
static int
canon_word_room(letter *l, int n, int room) {
	int i, sorted = 1, e, cut = -1, twoparts = 1;
	for (i = 0; i + 1 < n; i++)
		if (LETTER_EXP(l[i]) > LETTER_EXP(l[i + 1])) {
			if (sorted)
				cut = i + 1;
			else
				twoparts = 0;
			sorted = 0;
		}
	if (sorted)
		return CompressWord(l, n);
	if (twoparts) {
		/* two words in canonical order one after the other (WeightConcat): merged, chains whole */
		static letter *wo = NULL;
		static int co = 0;
		if (4 * n + 8 > co) {
			co = 4 * n + 8; /* at most two letters for each item and for each split (one per item of a) */
			wo = (letter *)realloc(wo, (size_t)co * sizeof(letter));
			if (wo == NULL) {
				fprintf(stderr, "(%d) PELCR: no memory for a concatenation of %d letters\n", rank, n);
				exit(-1);
			}
		}
		e = CompressWord(wo, canon_merge(wo, l, cut, l + cut, n - cut));
		if (e > room)
			tok_overflow();
		memcpy(l, wo, (size_t)e * sizeof(letter));
		return e;
	}
	if (!has_run(l, n))
		return CompressWord(l, canon_word_flat(l, n));
	e = expand_word(l, n, expanded, EXPANDED_ROOM);
	canon_word_flat(expanded, e);
	e = CompressWord(expanded, e);
	if (e > room)
		tok_overflow();
	memcpy(l, expanded, (size_t)e * sizeof(letter));
	return e;
}
static int
canon_word_flat(letter *l, int n) {
	int i, moved = 1;
	while (moved) {
		moved = 0;
		for (i = 0; i + 1 < n; i++) {
			wexp a = LETTER_EXP(l[i]), b = LETTER_EXP(l[i + 1]);
			if (a > b) {
				letter y = l[i], x = l[i + 1];
				wexp m = a + letter_lift(x) - 1;
				WeightExpCheck(m);
				l[i] = x;
				l[i + 1] = LETTER_WITH_EXP(y, m);
				moved = 1;
			}
		}
	}
	return n;
}

/* out = b a, the product of two positive weights (both components of Lambda*_nd): the path
   that crosses first the edge of weight b, then the edge of weight a */
void
WeightConcat(const weight *b, const weight *a, weight *out) {
	letter u1[2 * MAXTOK], u0[2 * MAXTOK], c[MAXTOK];
	int n1, n0, nb0, na0;
	wexp t1;

	if (SafeOn() && !W_IS_PAIR(a) && !W_IS_PAIR(b)) {
		/* the fused runs (PELCR_SAFE): the words written out in a buffer of any length, the canonical form
		   of the words without fusion, then the runs of the result fused again; only the fused weight has
		   to fit MAXLETTERS letters, so PELCR_REV_CAP can exceed MAXLETTERS/2 (rev.c) */
		static letter *x = NULL;
		static int xcap = 0;
		int room = 4 * (WeightXLetters(b) + WeightXLetters(a)) + 8, nkeep = 0, k, q;
		letter keep[2 * MAXLETTERS];
		/* PELCR_SAFE=2: the safe runs of the two weights stay atomic (FuseWordKeep) */
		for (k = 0; SafeKeep() && k < (int)(b->n1 + a->n1); k++) {
			letter f = (k < (int)b->n1) ? WLETTERS_C(b)[k] : WLETTERS_C(a)[k - b->n1];
			if (LETTER_KIND(f) != L_F || !FusedSafe(f))
				continue;
			for (q = 0; q < nkeep; q++)
				if (LETTER_PAYLOAD(keep[q]) == LETTER_PAYLOAD(f))
					break;
			if (q == nkeep)
				keep[nkeep++] = f;
		}
		if (room > xcap) {
			xcap = room + room / 2;
			x = (letter *)realloc(x, (size_t)xcap * sizeof(letter));
			if (x == NULL) {
				fprintf(stderr, "(%d) PELCR: no memory for a concatenation of %d letters\n", rank, room);
				exit(-1);
			}
		}
		n1 = ExpandFused(WLETTERS_C(b), b->n1, x, xcap);
		n1 += ExpandFused(WLETTERS_C(a), a->n1, x + n1, xcap - n1);
		n1 = canon_word_room(x, n1, xcap);
		note_expanded(x, n1);
		t1 = (n1 > 0) ? LETTER_EXP(x[n1 - 1]) : 0;
		if (nkeep) {
			/* the safe runs kept atomic; if the weight does not fit in MAXLETTERS letters, the maximal runs */
			static letter *y = NULL;
			static int ycap = 0;
			int m;
			if (n1 > ycap) {
				ycap = n1 + n1 / 2 + 8;
				y = (letter *)realloc(y, (size_t)ycap * sizeof(letter));
				if (y == NULL) {
					fprintf(stderr, "(%d) PELCR: no memory for a concatenation of %d letters\n", rank, n1);
					exit(-1);
				}
			}
			memcpy(y, x, (size_t)n1 * sizeof(letter));
			m = FuseWordKeep(y, n1, keep, nkeep);
			if (m <= MAXLETTERS) {
				memcpy(x, y, (size_t)m * sizeof(letter));
				n1 = m;
			} else {
				fz_keep_toolong++;
				n1 = FuseWord(x, n1);
			}
		} else
			n1 = FuseWord(x, n1);
		if (SafeErase()) /* the safe runs of lift 1 erased (PELCR_SAFE_ERASE) */
			n1 = EraseSafeRuns(x, n1);
		WeightCheck(n1, "WeightConcat");
		memcpy(WLETTERS(out), x, (size_t)n1 * sizeof(letter));
		out->n1 = n1;
		out->n0 = W_CLASSICAL;
		out->t1 = t1;
		out->one = 0;
		return;
	}
	/* a pair, or no fusion: the fused runs of a pair written out */
	n1 = ExpandFused(WLETTERS_C(b), b->n1, u1, 2 * MAXTOK);
	n1 += ExpandFused(WLETTERS_C(a), a->n1, u1 + n1, 2 * MAXTOK - n1);
	n1 = canon_word(u1, n1);
	note_expanded(u1, n1);
	t1 = (n1 > 0) ? LETTER_EXP(u1[n1 - 1]) : 0;
	WeightCheck(n1, "WeightConcat");
	if (!W_IS_PAIR(a) && !W_IS_PAIR(b)) {
		memcpy(WLETTERS(out), u1, (size_t)n1 * sizeof(letter));
		out->n1 = n1;
		out->n0 = W_CLASSICAL;
		out->t1 = t1;
		out->one = 0;
		return;
	}
	nb0 = component0(b, c);
	memcpy(u0, c, (size_t)nb0 * sizeof(letter));
	na0 = component0(a, c);
	memcpy(u0 + nb0, c, (size_t)na0 * sizeof(letter));
	n0 = canon_word(u0, nb0 + na0);
	join(out, u1, n1, t1, u0, n0);
}

/* ---- lifts and prefixes used by the graph builder (in place: the edges of the graph
   builder have room for MAXLETTERS letters) ---- */

/* !(u) on a word whose first letter is not the head of a free-variable edge; the
   identity stays as it is */
static void
lift_word(letter *l, int n, wexp *tend) {
	int k;
	if (n == 0 && *tend == 0)
		return;
	for (k = 0; k < n; k++) {
		wexp m = LETTER_EXP(l[k]) + 1;
		WeightExpCheck(m);
		l[k] = LETTER_WITH_EXP(l[k], m);
	}
	WeightExpCheck(*tend + 1);
	(*tend)++;
}

/* the edge of a free variable starts with its fan generator w(i,l): a lift of the
   term raises the lift l of that generator (the variable is one box deeper) */
static void
lift_fan_head(letter *l) {
	*l = MakeGen(L_W, GEN_INDEX(*l), GEN_LIFT(*l) + 1, LETTER_EXP(*l));
}

static int
fan_head(const letter *l, int n) {
	return n > 0 && LETTER_KIND(l[0]) == L_W && LETTER_EXP(l[0]) == 0;
}

void
LiftWeight(weight *w) {
	letter *l = WLETTERS(w);
	letter u1[MAXTOK], u0[MAXTOK];
	int n1 = w->n1, n0, fh;
	wexp t1 = w->t1, t0 = 0;

	if (has_run(l, W_NLETTERS(w))) { /* not in the graph builder so far: written out first */
		int e1 = expand_word(l, n1, u1, MAXTOK), e0 = W_IS_PAIR(w) ? expand_word(l + n1, w->n0, u0, MAXTOK) : 0;
		WeightCheck(e1 + e0, "LiftWeight");
		memcpy(l, u1, (size_t)e1 * sizeof(letter));
		memcpy(l + e1, u0, (size_t)e0 * sizeof(letter));
		w->n1 = e1;
		if (W_IS_PAIR(w))
			w->n0 = e0;
		n1 = e1;
	}
	if (!W_IS_PAIR(w)) {
		if (fan_head(l, n1))
			lift_fan_head(l);
		else {
			lift_word(l, n1, &t1);
			w->t1 = t1;
		}
		WeightCheck(W_NLETTERS(w), "LiftWeight");
		return;
	}
	n0 = w->n0;
	memcpy(u1, l, (size_t)n1 * sizeof(letter));
	memcpy(u0, l + n1, (size_t)n0 * sizeof(letter));
	fh = fan_head(u1, n1);
	if (fh)
		lift_fan_head(u1);
	else
		lift_word(u1, n1, &t1);
	if (fh && fan_head(u0, n0))
		lift_fan_head(u0);
	else
		lift_word(u0, n0, &t0);
	join(w, u1, n1, t1, u0, n0);
	WeightCheck(W_NLETTERS(w), "LiftWeight");
}

/* left multiplication by a multiplicative letter (p or q): component 1 only */
void
PrefixWeight1(weight *w, int kind) {
	letter *l = WLETTERS(w);
	letter u1[MAXTOK], u0[MAXTOK];
	int n1 = w->n1, n0;

	if (!W_IS_PAIR(w)) {
		WeightCheck(n1 + 1, "PrefixWeight1");
		memmove(l + 1, l, (size_t)n1 * sizeof(letter));
		l[0] = MakePQ(kind, 0);
		w->n1 = (n1 + 1);
		w->one = 0;
		return;
	}
	n0 = w->n0;
	u1[0] = MakePQ(kind, 0);
	memcpy(u1 + 1, l, (size_t)n1 * sizeof(letter));
	memcpy(u0, l + n1, (size_t)n0 * sizeof(letter));
	join(w, u1, n1 + 1, w->t1, u0, n0);
	WeightCheck(W_NLETTERS(w), "PrefixWeight1");
}

/* left multiplication by the choice generator C_h = (c_h, 1): component 0 only */
void
PrefixChoice(weight *w, long h) {
	letter *l = WLETTERS(w);
	letter u0[MAXTOK];
	int n1 = w->n1, n0 = component0(w, u0);

	WeightCheck(n1 + n0 + 1, "PrefixChoice");
	memcpy(l + n1 + 1, u0, (size_t)n0 * sizeof(letter));
	l[n1] = MakeGen(L_C, h, 1, 0);
	w->n0 = (n0 + 1);
}

/* renames the choice generators of a weight: copies of a #def symbol get fresh
   choice codes, so that the codes stay injective on the choice branches of the
   term.  The two branches of a choice have the codes 2i (left) and 2i+1 (right):
   a family i is mapped to a fresh family i' (from/to hold family indices) and the
   branch parity is kept, as the read-back orders the branches by their codes. */
void
RenameChoices(weight *w, long *from, long *to, int *n, int max, long *counter) {
	letter *l = WLETTERS(w);
	long h, fam;
	int j, k;

	if (!W_IS_PAIR(w))
		return;
	for (j = w->n1; j < w->n1 + w->n0; j++) {
		if (LETTER_KIND(l[j]) != L_C)
			continue;
		h = GEN_INDEX(l[j]);
		fam = h / 2;
		for (k = 0; k < *n && from[k] != fam; k++)
			;
		if (k == *n) {
			if (*n >= max) {
				fprintf(stderr, "(%d) PELCR: too many choices in a copied symbol\n", rank);
				exit(-1);
			}
			if (*counter % 2 != 0)
				(*counter)++;
			from[k] = fam;
			to[k] = *counter / 2;
			*counter += 2;
			(*n)++;
		}
		l[j] = MakeGen(L_C, 2 * to[k] + h % 2, GEN_LIFT(l[j]), LETTER_EXP(l[j]));
	}
	WeightCheck(W_NLETTERS(w), "RenameChoices");
}

int
findType(int tipo) {
	int i = 0;
	while (i <= MAXTYPE) {
		if (t[i][0] == tipo)
			return i;
		i++;
	}
	printf("\n\tERRORE\n");
	return 0;
}
