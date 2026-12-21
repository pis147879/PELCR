/* Grammar of the Lean frontend of PELCR: terms in the syntax of Lean 4 (h/lean.h)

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

/* The terms are built with the constructors of parser.y (BuildVar, BuildLambda, BuildApplication,
   BuildChoice, BuildLet, PutSymbol, IsThere), in the same order, so a term written in Lean gives
   the same initial graph as the same term written in the PELCR language:

     Lean 4                                   PELCR
     fun x y => t, λ x => t                   \x.\y.t
     f a b                                    ((f)a)b
     f <| a, f $ a, a |> f                    (f)a
     let x := t; u                            let x = t in u
     def f x := t                             #def f = \x.t ;
     #reduce t, #eval t                       t ;
     choice t u                               [t + u]

   Types are skipped by the lexer (after ':' up to ':=', '=>' or the closing bracket); implicit
   {x}, strict implicit ⦃x⦄ and instance [C α] binders are erased.  A name bound by fun, let or
   by a parameter of def is a variable even if a def has the same name (the scoping of Lean;
   in the PELCR language a #def symbol wins); `choice` is the choice of ND-PELCR unless it is
   bound or defined; every other name not defined is a free variable.

   Built with: bison -d lean.y -b lean.  The prefix lean (leanparse, leanlex, leanlval, ...) comes from
   the #define below, not from bison -p or %name-prefix: so any bison (2.3 on the Mac, 3.x) gives the
   same parser, without warnings, however it is called. */
%{
/* the names of this parser: the defines come before every use in the code made by bison */
#define yyparse leanparse
#define yylex leanlex
#define yyerror leanerror
#define yylval leanlval
#define yychar leanchar
#define yynerrs leannerrs
#define yydebug leandebug

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "var.h"
#include "lean.h"

int leanlex(void);
int leanerror(char *s);

/* the names of a list of binders; erased[i]: an implicit or instance binder, no abstraction */
struct lean_names {
	int n, room;
	char **name;
	char *erased;
};

/* an application f a b ... being parsed: choice >= 0 when its head is `choice`, with choice
   arguments taken so far (the first in a1) */
struct lean_spine {
	termGraph *g;
	int choice;
	termGraph *a1;
};

/* the value of the name `choice` (not a term graph) */
static char lean_choice_mark;
#define LEAN_CHOICE ((termGraph *)&lean_choice_mark)

/* 1 when the last leanparse stopped at a #reduce or #eval */
static int lean_term = 0;

/* the names bound around the term being parsed */
#define LEAN_MAXSCOPE 4096
static char *lean_scope[LEAN_MAXSCOPE];
static int lean_nscope = 0;

static int lean_fresh = 0;

static struct lean_names *NamesNew(void);
static struct lean_names *NamesAdd(struct lean_names *l, const char *name, int erased);
static struct lean_names *NamesJoin(struct lean_names *a, struct lean_names *b);
static struct lean_names *NamesErase(struct lean_names *l);
static void NamesFree(struct lean_names *l);
static char *FreshName(void);
static void ScopePush(struct lean_names *l);
static void ScopePop(struct lean_names *l);
static termGraph *Abstract(struct lean_names *l, termGraph *body);
static termGraph *Name(char *name);
static termGraph *Value(termGraph *t);
static struct lean_spine *SpineStart(termGraph *head);
static struct lean_spine *SpineArg(struct lean_spine *s, termGraph *arg);
static termGraph *SpineEnd(struct lean_spine *s);
%}

%union {
	char string[500];
	struct termGraph *grafo;
	struct lean_names *names;
	struct lean_spine *spine;
}

%token <string> L_ID L_NUM L_UNSUP
%token L_DEF L_REDUCE L_EXIT L_END
%token L_FUN L_ARROW L_LET L_ASSIGN L_LETSEP
%token L_PIPEL L_PIPER L_HOLE L_INST L_LBRACE L_RBRACE L_ERROR

%type <grafo> term lam letterm pipe pipel pipelrhs app atom
%type <names> binders binders1 binder idlist
%type <spine> spine

%start file

/* a fun as the last argument (f a fun x => t) extends as far right as possible, before |> and <|:
   the two shift/reduce conflicts are solved by shifting */
%expect 2

%%

file	: /* empty */
	| file command
	;

command	: L_DEF L_ID binders optcolon L_ASSIGN { ScopePush($3); } term L_END
		{
		  /* def f x y := t   is   #def f = \x.\y.t ; */
		  ScopePop($3);
		  PutSymbol($2, Abstract($3, $7));
		  lean_nscope = 0;
		}
	| L_REDUCE term L_END
		{
		  /* #reduce t: the term to evaluate, as a line `t ;` of parser.y */
		  varname = 0;
		  InitializeIncoming($2);
		  DeallocTermGraph($2);
		  lean_nscope = 0;
		  lean_term = 1;
		  return kindex;
		}
	| L_EXIT
		{
		  /* #exit: the rest of the file is not read */
		  return 0;
		}
	| error L_END
		{
		  yyerrok;
		  lean_nscope = 0;
		}
	;

term	: lam
	| letterm
	| pipe
	;

lam	: L_FUN binders1 optcolon L_ARROW { ScopePush($2); } term
		{
		  ScopePop($2);
		  $$ = Abstract($2, $6);
		}
	;

/* let x y := t; u   is   let x = \y.t in u;  u can also start a new line at the column of the
   let (the lexer gives then L_LETSEP) */
letterm	: L_LET L_ID binders optcolon L_ASSIGN { ScopePush($3); } term { ScopePop($3); } letsep
		{
		  struct lean_names *x = NamesAdd(NamesNew(), $2, 0);
		  ScopePush(x);
		  $<names>$ = x;
		}
	  term
		{
		  ScopePop($<names>10);
		  NamesFree($<names>10);
		  $$ = BuildLet($2, Abstract($3, $7), $11);
		}
	;

letsep	: ';'
	| L_LETSEP
	;

/* a |> f |> g  is  g (f a);  f <| g <| a  is  f (g a) */
pipe	: pipel
	| pipe L_PIPER app	{ $$ = BuildApplication($3, $1); }
	;

pipel	: app
	| app L_PIPEL pipelrhs	{ $$ = BuildApplication($1, $3); }
	;

pipelrhs: pipel
	| lam
	| letterm
	;

/* f a b, and f a fun x => t (a fun as the last argument needs no brackets) */
app	: spine		{ $$ = SpineEnd($1); }
	| spine lam	{ $$ = SpineEnd(SpineArg($1, $2)); }
	;

spine	: atom		{ $$ = SpineStart($1); }
	| spine atom	{ $$ = SpineArg($1, $2); }
	;

atom	: L_ID			{ $$ = Name($1); }
	| '(' term ')'		{ $$ = $2; }
	| '(' term ':' ')'	{ $$ = $2; /* (t : T): the type is skipped */ }
	;

/* binders: x, _, (x y : T), {α : Type}, ⦃α⦄, [Inhabited α] */
binders	: /* empty */		{ $$ = NamesNew(); }
	| binders binder	{ $$ = NamesJoin($1, $2); }
	;

binders1: binder
	| binders1 binder	{ $$ = NamesJoin($1, $2); }
	;

binder	: L_ID				{ $$ = NamesAdd(NamesNew(), $1, 0); }
	| L_HOLE			{ $$ = NamesAdd(NamesNew(), FreshName(), 0); }
	| '(' idlist optcolon ')'	{ $$ = $2; }
	| L_LBRACE idlist optcolon L_RBRACE	{ $$ = NamesErase($2); }
	| L_INST			{ $$ = NamesNew(); }
	;

idlist	: L_ID			{ $$ = NamesAdd(NamesNew(), $1, 0); }
	| L_HOLE		{ $$ = NamesAdd(NamesNew(), FreshName(), 0); }
	| idlist L_ID		{ $$ = NamesAdd($1, $2, 0); }
	| idlist L_HOLE		{ $$ = NamesAdd($1, FreshName(), 0); }
	;

optcolon: /* empty */
	| ':'
	;

%%

static struct lean_names *
NamesNew(void) {
	struct lean_names *l = (struct lean_names *)malloc(sizeof(struct lean_names));
	l->n = 0;
	l->room = 0;
	l->name = NULL;
	l->erased = NULL;
	return l;
}

static struct lean_names *
NamesAdd(struct lean_names *l, const char *name, int erased) {
	if (l->n == l->room) {
		l->room = l->room ? 2 * l->room : 4;
		l->name = (char **)realloc(l->name, l->room * sizeof(char *));
		l->erased = (char *)realloc(l->erased, l->room);
	}
	l->name[l->n] = strdup(name);
	l->erased[l->n] = (char)erased;
	l->n++;
	return l;
}

static struct lean_names *
NamesJoin(struct lean_names *a, struct lean_names *b) {
	int i;
	for (i = 0; i < b->n; i++)
		NamesAdd(a, b->name[i], b->erased[i]);
	NamesFree(b);
	return a;
}

static struct lean_names *
NamesErase(struct lean_names *l) {
	int i;
	for (i = 0; i < l->n; i++)
		l->erased[i] = 1;
	return l;
}

static void
NamesFree(struct lean_names *l) {
	int i;
	for (i = 0; i < l->n; i++)
		free(l->name[i]);
	free(l->name);
	free(l->erased);
	free(l);
}

/* a name no Lean term can write (_ binders, the arguments of a partial choice) */
static char *
FreshName(void) {
	static char buf[32];
	sprintf(buf, "_lean%d", lean_fresh++);
	return buf;
}

static void
ScopePush(struct lean_names *l) {
	int i;
	for (i = 0; i < l->n; i++)
		if (!l->erased[i]) {
			if (lean_nscope == LEAN_MAXSCOPE) {
				fprintf(stderr, "PELCR lean: more than %d nested binders\n", LEAN_MAXSCOPE);
				exit(1);
			}
			lean_scope[lean_nscope++] = l->name[i];
		}
}

static void
ScopePop(struct lean_names *l) {
	int i;
	for (i = 0; i < l->n; i++)
		if (!l->erased[i] && lean_nscope > 0)
			lean_nscope--;
}

/* fun x y => body: the abstractions from the last binder (the innermost) to the first */
static termGraph *
Abstract(struct lean_names *l, termGraph *body) {
	int i;
	body = Value(body);
	for (i = l->n - 1; i >= 0; i--)
		if (!l->erased[i])
			body = BuildLambda(l->name[i], body);
	NamesFree(l);
	return body;
}

/* a name: a bound variable, a def, `choice`, or a free variable */
static termGraph *
Name(char *name) {
	termGraph *t;
	int i;
	for (i = lean_nscope - 1; i >= 0; i--)
		if (strcmp(lean_scope[i], name) == 0)
			return BuildVar(name);
	t = IsThere(name);
	if (t)
		return t;
	if ((strcmp(name, "choice") == 0) || (strcmp(name, "PELCR.choice") == 0))
		return LEAN_CHOICE;
	return BuildVar(name);
}

/* `choice` alone is   fun a b => choice a b */
static termGraph *
Value(termGraph *t) {
	if (t == LEAN_CHOICE)
		return SpineEnd(SpineStart(LEAN_CHOICE));
	return t;
}

static struct lean_spine *
SpineStart(termGraph *head) {
	struct lean_spine *s = (struct lean_spine *)malloc(sizeof(struct lean_spine));
	s->a1 = NULL;
	if (head == LEAN_CHOICE) {
		s->g = NULL;
		s->choice = 0;
	} else {
		s->g = head;
		s->choice = -1;
	}
	return s;
}

/* choice t u is [t + u] (BuildChoice, as parser.y); its further arguments are applied to it */
static struct lean_spine *
SpineArg(struct lean_spine *s, termGraph *arg) {
	arg = Value(arg);
	if (s->choice < 0)
		s->g = BuildApplication(s->g, arg);
	else if (s->choice == 0) {
		s->a1 = arg;
		s->choice = 1;
	} else {
		s->g = BuildChoice(s->a1, arg);
		s->a1 = NULL;
		s->choice = -1;
	}
	return s;
}

/* a choice with less than two arguments is eta-expanded: choice t is fun b => [t + b] */
static termGraph *
SpineEnd(struct lean_spine *s) {
	termGraph *g;
	char a[32], b[32];
	if (s->choice == 0) {
		strcpy(a, FreshName());
		strcpy(b, FreshName());
		g = BuildLambda(a, BuildLambda(b, BuildChoice(BuildVar(a), BuildVar(b))));
	} else if (s->choice == 1) {
		strcpy(b, FreshName());
		g = BuildLambda(b, BuildChoice(s->a1, BuildVar(b)));
	} else
		g = s->g;
	free(s);
	return g;
}

/* the Lean file up to its next #reduce or #eval (h/lean.h) */
int
LeanParse(void) {
	int s;
	lean_term = 0;
	lean_nscope = 0;
	s = leanparse();
	if (lean_term)
		return s;
	LeanClose();
	return LEAN_EOF;
}

int
leanerror(char *s) {
	extern char *leantext;
	extern int lean_line;
	extern const char *lean_hint;
	extern const char *LeanFileName(void);
	if (leantext && *leantext)
		fprintf(stderr, "ERROR (lean): %s at '%s' on line %d of %s", s, leantext, lean_line, LeanFileName());
	else
		fprintf(stderr, "ERROR (lean): %s at the end of the command, line %d of %s", s, lean_line,
		        LeanFileName());
	if (lean_hint)
		fprintf(stderr, ": %s", lean_hint);
	fprintf(stderr, "\n");
	return -1;
}
