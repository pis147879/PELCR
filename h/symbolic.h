/* Header for the implementation of Girard's dynamic algebra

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

#ifndef symbolic_h
#define symbolic_h

/* Constant values, types and reference counts are declared in lambdastar.h. */
/* extern functionstack f[MAXFUNCTIONS]; */
/* extern int  t[5][2]; */

extern int kindex;
extern int newval;
extern int findex;
extern int fcounter;

/* extern double (*funcs[MAXFUNCTIONS])(double); */
/* extern void *vars[MAXDATAVARS]; */

int findType(int tipo);

/* the dynamic algebra Lambda*_nd on the weights of h/weight.h (see symbolic.c) */
int product(const weight *a, const weight *b, weight *a1, weight *b1);
/* the speculative product (PELCR_SPEC=1, symbolic.c): on or off, and its statistics */
int SpecOn(void);
extern long spec_steps, spec_probes, spec_blocks, spec_crossed, spec_opened;
int isone(const weight *w);
void WeightConcat(const weight *b, const weight *a, weight *out);
void LiftWeight(weight *w);
void PrefixWeight1(weight *w, int kind);
void PrefixChoice(weight *w, long h);
void RenameChoices(weight *w, long *from, long *to, int *n, int max, long *counter);

#endif
