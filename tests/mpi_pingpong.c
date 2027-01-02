/* The floor of MPI latency on one machine, for PELCR (make bench-mpi).

 Copyright (C) 2027 Marco Pedicini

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

/* A hop of the critical chain of PELCR costs about 20 us (agents/MEMORY.md, PELCR_LATENCY, 2026-12-29): is it
   MPI, or the loop of PELCR around it?  Two measures, with the placement decided by MPIRUNFLAGS:

   1. ping-pong between rank 0 and a partner on the same core (the other hardware thread), on the same socket
      and on the other socket (read from /sys on Linux; otherwise rank 1), for each message size, with:
        send    MPI_Send, received with MPI_Recv (the usual floor, as osu_latency)
        bsend   MPI_Bsend, received as PELCR does: MPI_Improbe in a loop, then MPI_Mrecv
        isend   MPI_Isend completed at once, received as PELCR does
      The time is half the round trip: minimum, median and mean over the iterations.
   2. a token around all the ranks in the order of the ranks, received as PELCR does: time per hop.

   The ranks that do not take part wait sleeping (MPI_Iprobe every millisecond), so that they do not take the
   core from the hardware thread next to them.

   usage: mpi_pingpong [-i iterations] [-r hops of the token per rank] [size ...] */

#define _GNU_SOURCE
#include <mpi.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define TAG_DATA 1
#define TAG_GO 2
#define TAG_START 3
#define MAXSIZES 32

static int rank, size;

typedef struct place {
	int cpu, package, core;
} place;

static int
read_int(const char *path) {
	FILE *f = fopen(path, "r");
	int v = -1;

	if (f != NULL) {
		if (fscanf(f, "%d", &v) != 1)
			v = -1;
		fclose(f);
	}
	return v;
}

static place
where_am_i(void) {
	place p = {-1, -1, -1};
#ifdef __linux__
	char path[256];

	p.cpu = sched_getcpu();
	if (p.cpu >= 0) {
		snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/topology/physical_package_id", p.cpu);
		p.package = read_int(path);
		snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/topology/core_id", p.cpu);
		p.core = read_int(path);
	}
#endif
	return p;
}

static int
cmp_double(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

/* a message received as PELCR receives it (FunReceiveMessages): probe in a loop, then receive the probed one */
static void
recv_probed(char *buf, int n) {
	int flag = 0;
	MPI_Message msg;
	MPI_Status st;

	while (!flag)
		MPI_Improbe(MPI_ANY_SOURCE, TAG_DATA, MPI_COMM_WORLD, &flag, &msg, &st);
	MPI_Mrecv(buf, n, MPI_BYTE, &msg, MPI_STATUS_IGNORE);
}

static void
send_mode(int mode, char *buf, int n, int dest) {
	MPI_Request r;

	if (mode == 0)
		MPI_Send(buf, n, MPI_BYTE, dest, TAG_DATA, MPI_COMM_WORLD);
	else if (mode == 1)
		MPI_Bsend(buf, n, MPI_BYTE, dest, TAG_DATA, MPI_COMM_WORLD);
	else {
		MPI_Isend(buf, n, MPI_BYTE, dest, TAG_DATA, MPI_COMM_WORLD, &r);
		MPI_Wait(&r, MPI_STATUS_IGNORE);
	}
}

static void
recv_mode(int mode, char *buf, int n, int src) {
	if (mode == 0)
		MPI_Recv(buf, n, MPI_BYTE, src, TAG_DATA, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
	else
		recv_probed(buf, n);
}

/* the ranks outside a measure wait sleeping for the message that lets them go on */
static int
wait_sleeping(int tag) {
	int flag = 0, v;
	struct timespec ms = {0, 1000000};

	while (!flag) {
		MPI_Iprobe(0, tag, MPI_COMM_WORLD, &flag, MPI_STATUS_IGNORE);
		if (!flag)
			nanosleep(&ms, NULL);
	}
	MPI_Recv(&v, 1, MPI_INT, 0, tag, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
	return v;
}

static const char *mode_name[] = {"send", "bsend", "isend"};

int
main(int argc, char **argv) {
	int iters = 10000, warm, hops = 2000, nsizes = 0, sizes[MAXSIZES], maxsize = 0, i, a;
	char *buf;
	place me, *all;
	int partner[3], npartners = 0;
	const char *pname[3];

	MPI_Init(&argc, &argv);
	MPI_Comm_rank(MPI_COMM_WORLD, &rank);
	MPI_Comm_size(MPI_COMM_WORLD, &size);
	for (a = 1; a < argc; a++) {
		if (!strcmp(argv[a], "-i") && a + 1 < argc)
			iters = atoi(argv[++a]);
		else if (!strcmp(argv[a], "-r") && a + 1 < argc)
			hops = atoi(argv[++a]);
		else if (nsizes < MAXSIZES && atoi(argv[a]) > 0)
			sizes[nsizes++] = atoi(argv[a]);
	}
	if (nsizes == 0) {
		int d[] = {64, 128, 256, 1024, 4096, 16384, 65536};
		for (i = 0; i < 7; i++)
			sizes[nsizes++] = d[i];
	}
	for (i = 0; i < nsizes; i++)
		if (sizes[i] > maxsize)
			maxsize = sizes[i];
	if (iters < 10)
		iters = 10;
	warm = iters / 10;
	if (size < 2) {
		if (rank == 0)
			fprintf(stderr, "mpi_pingpong: at least 2 ranks (make bench-mpi NP=...)\n");
		MPI_Finalize();
		return 2;
	}
	buf = (char *)calloc((size_t)maxsize, 1);
	{
		/* the buffer of MPI_Bsend, as PELCR attaches one (main.c): room for a few messages of the largest size */
		int bsize = 64 * (maxsize + MPI_BSEND_OVERHEAD);
		MPI_Buffer_attach(malloc((size_t)bsize), bsize);
	}

	me = where_am_i();
	all = (place *)malloc((size_t)size * sizeof(place));
	MPI_Allgather(&me, 3, MPI_INT, all, 3, MPI_INT, MPI_COMM_WORLD);
	if (rank == 0) {
		char lib[MPI_MAX_LIBRARY_VERSION_STRING];
		int len, same_core = -1, same_socket = -1, other_socket = -1, r;

		MPI_Get_library_version(lib, &len);
		printf("MPI: %.*s\n", (int)strcspn(lib, "\n"), lib);
		printf("ranks %d, iterations %d per measure, token %d hops per rank\n", size, iters, hops);
		for (r = 1; r < size; r++) {
			if (all[0].package < 0)
				break;
			if (all[r].package == all[0].package && all[r].core == all[0].core && same_core < 0)
				same_core = r;
			else if (all[r].package == all[0].package && all[r].core != all[0].core && same_socket < 0)
				same_socket = r;
			else if (all[r].package != all[0].package && other_socket < 0)
				other_socket = r;
		}
		if (same_core > 0) {
			partner[npartners] = same_core;
			pname[npartners++] = "same core";
		}
		if (same_socket > 0) {
			partner[npartners] = same_socket;
			pname[npartners++] = "same socket";
		}
		if (other_socket > 0) {
			partner[npartners] = other_socket;
			pname[npartners++] = "other socket";
		}
		if (npartners == 0) {
			partner[npartners] = 1;
			pname[npartners++] = "rank 1";
		}
		printf("rank 0 on cpu %d (socket %d, core %d)", all[0].cpu, all[0].package, all[0].core);
		for (i = 0; i < npartners; i++)
			printf("; %s: rank %d on cpu %d (socket %d, core %d)", pname[i], partner[i], all[partner[i]].cpu,
			       all[partner[i]].package, all[partner[i]].core);
		printf("\n\n1. ping-pong, one way = half the round trip (us)\n");
		printf("%-13s %-6s %7s %9s %9s %9s\n", "partner", "mode", "bytes", "min", "median", "mean");
	}
	MPI_Bcast(&npartners, 1, MPI_INT, 0, MPI_COMM_WORLD);
	MPI_Bcast(partner, 3, MPI_INT, 0, MPI_COMM_WORLD);

	/* 1. ping-pong: rank 0 wakes each partner in turn, the others sleep */
	{
		double *t = (double *)malloc((size_t)iters * sizeof(double));
		int p, s, m;

		for (p = 0; p < npartners; p++) {
			int peer = partner[p];
			if (rank != 0 && rank != peer)
				continue;
			if (rank == 0) {
				int go = 1;
				MPI_Send(&go, 1, MPI_INT, peer, TAG_START, MPI_COMM_WORLD);
			} else
				wait_sleeping(TAG_START);
			for (s = 0; s < nsizes; s++)
				for (m = 0; m < 3; m++) {
					int n = sizes[s], it;
					for (it = -warm; it < iters; it++) {
						if (rank == 0) {
							double t0 = MPI_Wtime();
							send_mode(m, buf, n, peer);
							recv_mode(m, buf, n, peer);
							if (it >= 0)
								t[it] = (MPI_Wtime() - t0) / 2.0 * 1e6;
						} else {
							recv_mode(m, buf, n, 0);
							send_mode(m, buf, n, 0);
						}
					}
					if (rank == 0) {
						double sum = 0;
						for (it = 0; it < iters; it++)
							sum += t[it];
						qsort(t, (size_t)iters, sizeof(double), cmp_double);
						printf("%-13s %-6s %7d %9.3f %9.3f %9.3f\n", pname[p], mode_name[m], n, t[0], t[iters / 2],
						       sum / iters);
						fflush(stdout);
					}
				}
		}
		free(t);
	}
	/* everyone meets here: the ranks outside the ping-pong have slept until now */
	if (rank == 0) {
		int r, go = 1;
		for (r = 1; r < size; r++)
			MPI_Send(&go, 1, MPI_INT, r, TAG_GO, MPI_COMM_WORLD);
	} else
		wait_sleeping(TAG_GO);

	/* 2. a token around all the ranks, received as PELCR does */
	{
		int s, m, rounds = 5, k;
		if (rank == 0) {
			printf("\n2. token around the %d ranks in the order of the ranks, received with MPI_Improbe + MPI_Mrecv "
			       "(us per hop; median of %d rounds)\n", size, rounds);
			printf("%-6s %7s %9s %9s\n", "mode", "bytes", "min", "median");
		}
		for (s = 0; s < nsizes; s++) {
			int n = sizes[s];
			if (n > 4096)
				continue; /* the token is a message of PELCR, not a packet */
			for (m = 1; m < 3; m++) {
				double per[5];
				for (k = 0; k < rounds; k++) {
					int h, total = hops * size;
					double t0;
					MPI_Barrier(MPI_COMM_WORLD);
					t0 = MPI_Wtime();
					for (h = 0; h < total; h += size) {
						if (rank == 0) {
							send_mode(m, buf, n, 1);
							recv_mode(m, buf, n, size - 1);
						} else {
							recv_mode(m, buf, n, rank - 1);
							send_mode(m, buf, n, (rank + 1) % size);
						}
					}
					per[k] = (MPI_Wtime() - t0) / total * 1e6;
				}
				if (rank == 0) {
					qsort(per, (size_t)rounds, sizeof(double), cmp_double);
					printf("%-6s %7d %9.3f %9.3f\n", mode_name[m], n, per[0], per[rounds / 2]);
					fflush(stdout);
				}
			}
		}
	}
	MPI_Barrier(MPI_COMM_WORLD);
	{
		void *b;
		int bs;
		MPI_Buffer_detach(&b, &bs);
		free(b);
	}
	free(buf);
	free(all);
	MPI_Finalize();
	return 0;
}
