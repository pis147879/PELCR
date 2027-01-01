/* Fused runs of w letters: the fresh generators of the safe operators (agents/safe-fresh.md)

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

/* PELCR_SAFE=1 (off by default): ADDREV re-atomizes the runs of w letters of the weights it composes.
   A run x_1 .. x_r (r >= 2 consecutive w letters of a canonical word, a chain L_RUN excluded) is stored
   once in the fusion table, with the indices of its letters relative to the first one, and replaced in
   the weight by one letter of kind L_F (h/weight.h): the entry + 1 in the payload, the index of its first
   letter in the index field.  An entry is immutable; entries equal up to a translation are the same entry
   (hash), so two copies of a run have the same name.  With n_t the relative indices and h_t the lifts,
   D_t = sum_{s<=t} (h_s - 1):

       span = n_r,   D = D_r,   T = max_t (n_t - D_{t-1})

   A letter at relative index g > T crosses the whole run from above and leaves at g + D; below the run
   is translated as one letter.  The run is safe when T = 0 (= B, the indices are non-decreasing): then it
   acts as one generator of lift D + 1 on every letter away from its index (agents/safe-fresh.md,
   Proposition 1).  The product (symbolic.c) crosses a fused letter in one step, annihilates two copies in
   one step and otherwise dissolves it (its first letter, then the rest still fused): the result is the
   one of the expanded words (Theorem 1).  The table is local to a process: a weight leaves expanded
   (MessagePack) and is fused again on arrival (MessageUnpack). */

#ifndef fused_h
#define fused_h

#define FUSED_ENTRY(x) ((long)LETTER_PAYLOAD(x) - 1)

int SafeOn(void);       /* PELCR_SAFE: 0 off, 1 the maximal runs, 2 the safe runs kept atomic */
int SafeKeep(void);     /* PELCR_SAFE=2 */
int SafeClosed(void);   /* PELCR_SAFE_CLOSED=1: R4', the safe runs closed forever (agents/safe-fresh.md, 5) */
int SafeErase(void);    /* PELCR_SAFE_ERASE: 1, 2 the safe runs of lift 1 erased (implies R4') */
int SafeCheckOn(void);  /* PELCR_SAFE_CHECK: every product with fused letters checked on the expanded words */

letter MakeFused(long entry, wexp m);
int FusedLength(letter f);             /* letters of the run */
wexp FusedSpan(letter f);              /* index of its last letter minus that of its first */
wexp FusedD(letter f);                 /* D: the displacement of a letter crossing it from above */
wexp FusedT(letter f);                 /* T: the threshold of the crossing from above */
int FusedSafe(letter f);               /* T = 0: a fresh generator of lift D + 1 */
int FusedErasable(letter f);           /* safe with D = 0: a generator of lift 1 (SR1, SR2) */
int EraseSafeRuns(letter *l, int n);   /* PELCR_SAFE_ERASE: those runs erased from a word, in place */
letter FusedLetter(letter f, int i);   /* its letter i, at the relative index */
long FusedSuffix(letter f);            /* the entry of x_2 .. x_r (r >= 3), -1 if the table is full */
long FusedSuffixFrom(letter f, int k); /* the entry of x_{k+1} .. x_r (r - k >= 2), -1 if the table is full */
int FusedIsPrefix(letter s, letter l);  /* the run of s is a proper prefix of the run of l */
int FusedExpand(letter f, letter *out);  /* the run of f, with the indices of its letters */

int FuseWord(letter *l, int n);        /* the runs of a canonical word fused, in place; the new length */
int FuseWordKeep(letter *l, int n, const letter *keep, int nkeep); /* the same, the safe runs of keep atomic */
int ExpandFused(const letter *l, int n, letter *out, int room); /* the fused letters written out */
int WordXLetters(const letter *l, int n);  /* letters with the fused runs written out */
int WeightXLetters(const weight *w);
int WeightHasFused(const weight *w);
int WeightSentLetters(const weight *w);    /* its letters when it leaves the process (MessagePack) */
weight *WeightExpanded(const weight *w);   /* malloc'ed, the fused runs written out, with markers if they fit */
int WeightRefuse(weight *w);               /* a received weight fused again: the letters saved */

/* statistics (PrintResult) */
extern long fz_runs, fz_blocks, fz_anns, fz_prefixes, fz_opened, fz_closed, fz_closed_lift1, fz_erased, fz_erased_letters, fz_mixed, fz_mixed_pending, fz_checked, fz_check_skipped;
extern long fz_kept, fz_keep_toolong, fz_letters_saved, fz_refused, fz_refused_letters, fz_expanded_sent;
void FusedPrintStats(void);

#endif
