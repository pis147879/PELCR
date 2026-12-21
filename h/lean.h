/* The Lean frontend of PELCR: a second lexer (lean.fl) and parser (lean.y) for terms written
   in the syntax of Lean 4, built with the same constructors as parser.y.

 Copyright (C) 1997-2026 Marco Pedicini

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

/* How it is reached.  `#open "x.lean"` in the PELCR language (les.fl) opens the file for the Lean
   lexer (LeanOpen) and gives the token LEANFILE to parser.y; while the Lean file is open, every
   call of the PELCR lexer gives LEANFILE again.  For LEANFILE parser.y calls LeanParse, which reads
   the Lean file up to its next `#reduce t` or `#eval t`: the term t goes to InitializeIncoming as
   a PELCR term does, and yyparse returns kindex.  At the end of the Lean file (or at `#exit`)
   LeanParse closes it and returns LEAN_EOF, and the PELCR parser goes on with its own input.

   The fragment of Lean (pure terms and choices, as the backend):
     fun x y => t, λ x => t, fun (x : T) {α} => t     abstractions (types and implicits erased)
     f a b, f <| a, f $ a, a |> f, f fun x => t       applications
     let x := t; u  (or u on a new line at the column of the let)
     def f x y := t, abbrev f := t                    #def of PELCR
     #reduce t, #eval t                              the terms to evaluate
     choice t u (axiom choice : α → α → α)            [t + u] of ND-PELCR
     -- ..., /- ... -/                                 comments
   Other commands (import, open, universe, axiom, theorem, namespace, ...) are skipped up to the
   next line that starts at column 0. */

#ifndef lean_h
#define lean_h

/* LeanParse at the end of the Lean file: no term was parsed */
#define LEAN_EOF (MAXNUMCOST + 2)

int LeanOpen(const char *path);
void LeanClose(void);
int LeanActive(void);
int LeanParse(void);

#endif
