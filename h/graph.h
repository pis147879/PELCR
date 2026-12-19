/* Functions concerning the implementation of dynamic graphs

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

#ifndef graph_h
#define graph_h

typedef struct seminode {
	int eot; /* numero di eot ricevuto */
	int length;
	struct edge *vector;
} seminode;

typedef struct node {
	long pro;
	seminode left;
	seminode right;
#if MINPRIORITY > 1
	int mu_local;  /* misura di localita' del nodo  = n. archi con sorgente locale*/
	int mu_remote; /* n. archi con sorgente remota */
#endif
	struct node *nextpuit;
	struct node *prevpuit;
	int sto;      /* node storage: IN = hot graph, OUT = cold graph */
#if FREE_HOT_BOOKTABLE_ENTRIES
	int has_booktable_entry;
	int booktable_rank;
	unsigned long booktable_key;
#endif
	int printed;  /* used in Print function to avoid duplication of the node*/
	int families; /* the maximal number of family reductions in compositions of edges onto the node*/
} node;

typedef struct edge {
	struct edge *vector;
	node *source;
	int sto; /* storage of the source endpoint; the edge itself lives in the target side list */
	int sign;
	int side;
	int rankpuit;
	int creator;
	int revkeep;   /* its source waits for an ADDREV from this node: the edge is not moved (rev.c) */
	weight weight; /* last: its letters follow the edge in memory (h/weight.h, NewReference) */
} edge;

/* the letters of the weight of an edge start right after its header (NewReferenceLetters) */
_Static_assert(offsetof(edge, weight) + sizeof(weight) <= sizeof(edge), "edge: weight last");

typedef struct graph {
	node *hot;
	node *cold;
} graph;

node *NewNode(void);
edge *NewReference(void);
edge *NewReferenceLetters(int nletters);
void LiberaV(edge *P);
void AddEdge(node *S, int rk, node *nS, int sto, const weight *w, int c, int polarity, int side);
node *CreateNewNode(node *S);
void AttachNodeToCold(node *P);
void SendColdNotice(int rk, int c, node *nS);
void AttachSingleEotHotNodesToCold(void);
node *SinkRemove(node *P);
void ShowEdge(edge *);
void ShowWeight(char *s);
#endif
