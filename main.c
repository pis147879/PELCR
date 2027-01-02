/* Main part of the source code: interpretation of commandline options,
 starting of execution, printing of messages.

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

extern int yyparse(void);

static int
EnvFlagEnabled(const char *name) {
	const char *value;

	value = getenv(name);
	return value != NULL && value[0] != '\0' && strcmp(value, "0") != 0;
}

int
main(int argc, char **argv) {
	int j;
	int parse_status = 0;
	int serve_port = 0;                /* -serve */
	const char *backend_address = NULL; /* -frontend */

	aggregation_cumulate = 0;
	num_receives = 0;

	global_physical_msgs = 0;

	pflag = 0;

	traceflag = 0;
	inflag = 0;
	outflag = 0;
	verflag = 0;
	dumpflag = !EnvFlagEnabled("PELCR_DISABLE_DUMP_OUTPUT");

	failed_compositions = 0;
	processed_actions = 0;
	edge_compositions = 0;
	addrev_compositions = 0;
	fires = 0;
	loops = 0;
	prnsteps = 1;
	one_optimizations = 0;
	laddtest = 0;
	leottest = 0;
	idle = 0;
	lidle = 0;
	lbip2 = 0;
	computing_loops = 0;
	lastloop = 0;

	end_computation = 0;

	maxubound = 1;
	local_pending = 0;
	pending_actions = 0;
	incoming_actions_snapshot = 0;
	graph_nodes = 0;
	hot_nodes = 0;
	cold_nodes = 0;
	graph_edges = 0;
	eot_alone = 0;
	eot_with_edge = 0;
	inittime = 0;
	finaltime = 0;
	batch_processed_actions = 0;
	varname = 0;
	symbolTable = NULL;

	kindex = -1;
	findex = -1;
	fcounter = -1;

	InitKonstTable();
	for (j = 0; j < MAXFUNCTIONS; j++) {
		int i;
		for (i = 0; i < MAXNUMARG; i++) {
			pelcr_value_init(&f[j].s[i]);
			pelcr_value_init(&f_db[j].s[i]);
		}
	}


	maxloop = 1000;
	maxfires = 0;

	fires = 0;

	{

		FILE *fp;
		// int status;
		char path[MAXNAMELEN];

		fp = popen("echo $PEX", "r");
		if (fp == NULL) {
			/* Handle error */;
			printf("error in the filename\n");
			return -1;
		}

		char *_fgets_res;
		while ((_fgets_res = fgets(path, MAXNAMELEN, fp)) != NULL && strncmp(_fgets_res, "", 1))
			printf("%s", path);

		pclose(fp);

		path[strcspn(path, "\n")] = '\0';
		sprintf(directoryname, "%s", path);
	}

	/* ANTO */
	memset(Path, 0, MAXNAMELEN);
	handle = NULL;

#ifdef PELCR_GMP_USERTYPE
	printf("USER TYPE: GMP mpz arbitrary precision");
#else
	printf("USER TYPE Size: %ld bit", 8 * sizeof(k_value[0]));
#endif
	/* ANTO */

	MPI_Init(&argc, &argv);

	/* print the list of arguments */
	for (j = 1; j < argc; j++)
		printf("%s ", argv[j]);
	printf("\n");
	fflush(stdout);

	for (j = 1; j < argc; j++) {
		if (strcmp(argv[j], "-v") == 0) {
			printf("Verbose Mode On\n");
			verflag = 1;
		}

		if ((strcmp(argv[j], "--no-dump-output") == 0) || (strcmp(argv[j], "-qdump") == 0)) {
			dumpflag = 0;
			outflag = 0;
		}

		if (strcmp(argv[j], "-t") == 0) {
			printf("Trace Mode On\n");
			traceflag = 1;
		}

		if (strcmp(argv[j], "-I") == 0) {
			strcpy(infile, argv[j + 1]);
			printf("Input File : %s\n", infile);
			inflag = 1;
		}

		if (strcmp(argv[j], "-loop") == 0) {
			maxloop = atoi(argv[j + 1]);
			printf("Loop: %ld\n", maxloop);
			j = j + 1;
		}

		if (strcmp(argv[j], "-fires") == 0) {
			maxfires = atoi(argv[j + 1]);
			printf("Fires: %ld\n", maxfires);
			j = j + 1;
		}

		if (strcmp(argv[j], "-prnstep") == 0) {
			prnsteps = atoi(argv[j + 1]);
			printf("Print every %ld loops\n", prnsteps);
			j = j + 1;
		}

		if (strcmp(argv[j], "-o") == 0)
			SetOutputFile(argv[j + 1]);

		if ((strcmp(argv[j], "-gml") == 0) && (j + 1 < argc)) {
			snprintf(finalgmlfile, sizeof(finalgmlfile), "%s", argv[j + 1]);
			printf("Final graph in GML: %s\n", finalgmlfile);
			j = j + 1;
		}

		if (((strcmp(argv[j], "-readback") == 0) || (strcmp(argv[j], "-rb") == 0)) && (j + 1 < argc)) {
			snprintf(readbackfile, sizeof(readbackfile), "%s", argv[j + 1]);
			printf("Read-back dump: %s\n", readbackfile);
			j = j + 1;
		}

		/* frontend and backend (h/channel.h) */
		if ((strcmp(argv[j], "-serve") == 0) && (j + 1 < argc)) {
			pelcr_role = PELCR_BACKEND;
			serve_port = atoi(argv[j + 1]);
			j = j + 1;
		}
		if ((strcmp(argv[j], "-frontend") == 0) && (j + 1 < argc)) {
			pelcr_role = PELCR_FRONTEND;
			backend_address = argv[j + 1];
			j = j + 1;
		}
	}
	MPI_Comm_size(MPI_COMM_WORLD, &size);
	MPI_Comm_rank(MPI_COMM_WORLD, &rank);
	ResetLightProcessPolicy();
	ColdSinkInit(); /* PELCR_COLD_SINK (h/coldsink.h) */

	/*if(size==1)outbuffer= &incoming;*/
	InitPendingBuffers();
	/*outgoing.first= 0;outgoing.last= 0;*/

	InitTable();

	/* provide a buffer for buffered MPI_Send */
	MPI_Buffer_attach(sendbuffer, sizeof(sendbuffer));

	/* frontend and backend (h/channel.h): the backend never returns */
	if (pelcr_role == PELCR_BACKEND)
		ServeLoop(serve_port);
	if (pelcr_role == PELCR_FRONTEND) {
		FrontendMain(backend_address);
		CloseLib();
		FreePendingBuffers();
		Finally();
		return 0;
	}

	/*******************************************/
	if ((size < MAXNPROCESS) && (size >= 1)) {
		parse_status = 0;

		if INITIALIZER {
			printf("PELCR (Parallel Environment for Lambda Calculus Optimal Reduction)\n");
			printf("             C. Giuffrida, M. Pedicini, F. Quaglia \n");
			printf("                  IAC - CNR (Rome, 1996 - 2002)\n");
		};

		/*** INTERPRETER MAIN LOOP ***/
		while (parse_status != MAXNUMCOST + 1) {
			printf("(%d) EVAL\n", rank);
			OpenFileInitStruct();
			fflush(stdout);
			if INITIALIZER {
				printf("(%d) PELCR 10.0> ", rank);
				fflush(stdout);
				/* CALLING PARSER */
				parse_status = yyparse();
				//	printf("(%d) loops %ld\n",rank,maxloop); fflush(stdout);

				/* BROADCAST TO MPICOMMWORLD RENDEZ-VOUS POINT AFTER PARSING*/
				MPI_Bcast(&parse_status, 1, MPI_INT, 0, MPI_COMM_WORLD);
				MPI_Bcast(infile, MAXNAMELEN, MPI_CHAR, 0, MPI_COMM_WORLD);
				if (parse_status != MAXNUMCOST + 1) {
					BDump(&incoming[schedule]);
					/*MPI_Barrier(MPI_COMM_WORLD);*/
					number_of_processes = size;
					OUTPUT printf("(%d) initial network created\n", rank);
					OUTPUT printf("(%d) n. of activated processes %d\n", rank, number_of_processes);
					TRACING fprintf(logfile, "(%d) COLDS=[%p] HOTS=[%p]\n", rank, (void *)G.cold, (void *)G.hot);
					/*DEBUG Print(G,incoming,edge_compositions);*/
				}
			}
			if WARMING {
				MPI_Bcast(&parse_status, 1, MPI_INT, 0, MPI_COMM_WORLD);
				MPI_Bcast(infile, MAXNAMELEN, MPI_CHAR, 0, MPI_COMM_WORLD);
				if (parse_status != MAXNUMCOST + 1) {
					kindex = parse_status;
					/*MPI_Barrier(MPI_COMM_WORLD);*/
				}
			}

			MPI_Barrier(MPI_COMM_WORLD);
			if (parse_status != MAXNUMCOST + 1) {
				TRACING fprintf(
				    logfile, "2nd Barrier passed - injecting the stream of actions corresponding to the parsed term\n");
				printf("(%d) 2nd barrier - injecting the stream of actions corresponding to the parsed term\n", rank);
				fflush(stdout);

				/* set to zero the counter for beta-reductions */
				/* number of LAMBDA-APP reductions (families in the Levy's sense) */
				family_reductions = 0;
				buf_flush(); /* scheduler*/

				if (size != 1)
					loops = 0;
				time(&inittime);

				/* ANTO */
				BCastLoad();

				/* READY TO START EVALUATION */
				MPI_Barrier(MPI_COMM_WORLD);
				TRACING fprintf(logfile, "3nd Barrier passed - starting the distributed computing engine\n");
				printf("(%d) 3rd barrier - starting the distributed computing engine\n", rank);
				fflush(stdout);

				/* START */
				ComputeResult();
				TRACING fprintf(logfile, "(%d) finished - collecting results\n", rank);
				printf("(%d) finished - collecting results\n", rank);
				/* PRINT AFTER EVALUATING */
				PrintResult();

				if INITIALIZER
					if (newval) {
						/* The whole line in one write.  With several ranks mpirun forwards the output of each
						   rank in pieces, cut where the stdio buffer is full: a piece of another rank fell
						   inside this line on godel ("Result: (2) ...ending", 2027-01-02), and
						   scripts/test_classes.sh reads the word after "Result:". */
						char *line = NULL;
						size_t len = 0;
						FILE *mem = open_memstream(&line, &len);

						fflush(stdout);
						if (mem != NULL) {
							fputs("Result:  ", mem);
							pelcr_value_print(mem, &k_value[kindex]);
							fputc('\n', mem);
							fclose(mem);
							fwrite(line, 1, len, stdout);
							free(line);
						} else {
							printf("Result:  ");
							pelcr_value_print(stdout, &k_value[kindex]);
							printf("\n");
						}
						fflush(stdout);
					}
				MostraTabelle();
				fflush(stdout);
#ifdef WDEBUG
/*{long int f; for(f=0;f<500000000;f++);}*/
#endif
			}
		}
	}
	printf("\n(%d) QUIT\n", rank);
	CloseLib();
	FreePendingBuffers();
	Finally();
	fflush(stdout);
	return 0;
}
