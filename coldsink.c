/* The cold graph out of memory (see h/coldsink.h)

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

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "var.h"

int cold_sink = COLD_SINK_OFF;

static char sink_dir[MAXNAMELEN];
static FILE *sink_file = NULL;
static long sink_key = 0;   /* keys of the cold nodes created here: 1, 2, ... */
static long sink_edges = 0; /* edges of this term toward cold nodes */
static long sink_nodes = 0; /* cold nodes of this term created here */
static long sink_eots = 0;  /* EOT of this term toward cold nodes */
static int sink_term = 0;
static int sink_principal = 0;
static char sink_principal_id[64];

void
ColdSinkInit(void) {
	const char *v = getenv("PELCR_COLD_SINK");

	if ((pelcr_role == PELCR_FRONTEND) && ChannelFrontendSink()) {
		/* the frontend sink (h/channel.h): the ranks drop the edges, so the frontend only counts */
		if ((v != NULL) && (v[0] != '\0') && (strcmp(v, "count") != 0))
			printf("(%d) PELCR_COLD_SINK=%s is ignored: with PELCR_FRONTEND_SINK=count the edges are only counted\n",
			       rank, v);
		cold_sink = COLD_SINK_COUNT;
		return;
	}
	if ((v == NULL) || (v[0] == '\0'))
		return;
	if (pelcr_role == PELCR_BACKEND) {
		/* the cold nodes are in the frontend: PELCR_COLD_SINK is for the frontend */
		if (rank == 0)
			printf("(%d) PELCR_COLD_SINK is ignored in a backend (it is for its frontends)\n", rank);
		return;
	}
	if (strcmp(v, "count") == 0)
		cold_sink = COLD_SINK_COUNT;
	else {
		char *p;
		cold_sink = COLD_SINK_FILES;
		snprintf(sink_dir, sizeof(sink_dir), "%s", v);
		for (p = sink_dir + 1;; p++) /* mkdir -p */
			if ((*p == '/') || (*p == '\0')) {
				char c = *p;
				*p = '\0';
				if ((mkdir(sink_dir, 0755) != 0) && (errno != EEXIST)) {
					fprintf(stderr, "(%d) PELCR_COLD_SINK: cannot create %s (%s)\n", rank, sink_dir, strerror(errno));
					exit(-1);
				}
				*p = c;
				if (c == '\0')
					break;
			}
	}
	if (rank == 0)
		printf("(%d) cold graph out of memory: %s\n", rank, (cold_sink == COLD_SINK_COUNT) ? "counted" : sink_dir);
}

long
ColdSinkNewKey(void) {
	sink_nodes++;
	return ++sink_key;
}

/* the name of the term (as for the statistics logs) */
static void
sink_term_name(char *out, size_t n) {
	const char *start = strrchr(infile, '/');
	size_t i, len;

	start = (start == NULL) ? infile : start + 1;
	len = strcspn(start, ".");
	if (len == 0) {
		snprintf(out, n, "pelcr");
		return;
	}
	if (len >= n)
		len = n - 1;
	for (i = 0; i < len; i++)
		out[i] = (isalnum((unsigned char)start[i]) || start[i] == '-' || start[i] == '_') ? start[i] : '_';
	out[len] = '\0';
}

static void
sink_open(void) {
	char name[2 * MAXNAMELEN + 64], term[MAXNAMELEN];

	sink_term_name(term, sizeof(term));
	snprintf(name, sizeof(name), "%s/%s-np%d-rank%d-t%d.cold", sink_dir, term, size, rank, sink_term);
	sink_file = fopen(name, "w");
	if (sink_file == NULL) {
		fprintf(stderr, "(%d) PELCR_COLD_SINK: cannot write %s (%s)\n", rank, name, strerror(errno));
		exit(-1);
	}
	setvbuf(sink_file, NULL, _IOFBF, 1 << 22);
	fprintf(sink_file, "# pelcr-cold-1 rank %d size %d LEFT %d RIGHT %d\n", rank, size, LEFT, RIGHT);
}

void
ColdSinkEdge(struct messaggio *m) {
	static char *ws = NULL; /* the string form of the weight (WeightToStringBuf) */
	static size_t wsize = 0;

	sink_edges++;
	if (cold_sink != COLD_SINK_FILES)
		return;
	if (sink_file == NULL)
		sink_open();
	fprintf(sink_file, "E %d:%lx %d %d:%lx %d %s\n", m->vtarget.creator, (unsigned long)m->vtarget.source, m->side,
	        m->vsource.creator, (unsigned long)m->vsource.source, m->vsource.side,
	        WeightToStringBuf(MessageWeight(m), &ws, &wsize));
}

void
ColdSinkPrincipal(struct messaggio *m) {
	if (sink_principal)
		return;
	sink_principal = 1;
	snprintf(sink_principal_id, sizeof(sink_principal_id), "%d:%lx", m->vtarget.creator,
	         (unsigned long)m->vtarget.source);
}

void
ColdSinkEot(void) {
	sink_eots++;
}

void
ColdSinkAdd(long edges, long nodes, long eots) {
	sink_edges += edges;
	sink_nodes += nodes;
	sink_eots += eots;
}

void
ColdSinkClose(void) {
	if (cold_sink == COLD_SINK_OFF)
		return;
	printf("(%d) cold graph out of memory: %ld edges, %ld cold nodes created here, %ld EOT dropped\n", rank, sink_edges,
	       sink_nodes, sink_eots);
	if (cold_sink == COLD_SINK_FILES) {
		if ((sink_file == NULL) && (sink_principal || (rank == principal_rank)))
			sink_open();
		if (sink_file != NULL) {
			int k;
			if (sink_principal)
				fprintf(sink_file, "P %s\n", sink_principal_id);
			/* the free variables: nodes of the graph builder, keys of the creator size */
			if (rank == principal_rank)
				for (k = 0; k < nfreevars; k++)
					fprintf(sink_file, "F %d:%lx %s\n", size, (unsigned long)freevar_key[k], freevar_name[k]);
			fclose(sink_file);
			sink_file = NULL;
		}
	}
	sink_edges = sink_nodes = sink_eots = 0;
	sink_principal = 0;
	sink_term++;
}
