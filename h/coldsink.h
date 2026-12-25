/* The cold graph out of memory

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

/* In a pure term (and in one with choices) the cold nodes never compose: they only receive the
   edges of the final graph, and they send no EOT.  With PELCR_COLD_SINK the cold graph does not
   stay in memory (in dd6 it is about three quarters of it):

     PELCR_COLD_SINK=count   the edges toward cold nodes are counted and dropped
     PELCR_COLD_SINK=<dir>   each rank writes them in <dir>/<term>-np<N>-rank<r>-t<k>.cold, one line
                             per edge (agents/readback/pelcr_cold_to_json.py makes the read-back dump)

   A cold node created by a composition is then only a key of its creator (a counter, never an
   address: it is never dereferenced), and a message toward a cold node (an edge, an EOT) is taken
   by the sink before its target is looked for.  Not for terms with constants or external
   functions, whose arithmetic happens on the cold nodes.  In a frontend (h/channel.h) it takes the
   edges that arrive from the backend after their EOT accounting: the frontend keeps only the counts
   (or writes the files); in a backend it is ignored.  With PELCR_FRONTEND_SINK=count (h/channel.h) the
   frontend counts here its own cold edges and adds the counts that the ranks of the backend send at
   the end of the term (ColdSinkAdd): the edges do not travel at all. */

#ifndef coldsink_h
#define coldsink_h

#define COLD_SINK_OFF 0
#define COLD_SINK_COUNT 1
#define COLD_SINK_FILES 2

extern int cold_sink;

void ColdSinkInit(void);                     /* from PELCR_COLD_SINK, once rank and size are known */
long ColdSinkNewKey(void);                   /* the key of a cold node created by this process */
void ColdSinkEdge(struct messaggio *m);      /* an edge toward a cold node (ADD_TAG, EOTADD_TAG) */
void ColdSinkPrincipal(struct messaggio *m); /* the first edge of the process of the root */
void ColdSinkEot(void);                      /* an EOT toward a cold node: dropped */
void ColdSinkClose(void);                    /* end of a term: statistics, root and free variables */
void ColdSinkAdd(long edges, long nodes, long eots); /* a frontend: what the ranks dropped (frontend sink) */

#endif
