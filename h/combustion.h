/* Header for the processor of the workload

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

#ifndef combustion_h
#define combustion_h

/*#define MAXPENDING 320000*/

/*#define MAXPENDING 920000*/

#ifndef MAXPENDING
#define MAXPENDING 520000
#endif

#ifndef PELCR_PENDING_MIN_CAPACITY
#define PELCR_PENDING_MIN_CAPACITY 8192
#endif

#ifndef PELCR_PENDING_INITIAL_CAPACITY
#define PELCR_PENDING_INITIAL_CAPACITY 8192
#endif

#ifndef PELCR_PENDING_RAM_PERCENT
#define PELCR_PENDING_RAM_PERCENT 3
#endif

#ifndef PELCR_PENDING_SHRINK_GRACE
#define PELCR_PENDING_SHRINK_GRACE 64
#endif

/* the letters of the weight of a message kept in the message itself: a longer weight is
   allocated (h/message.h) */
#ifndef MSGLETTERS
#define MSGLETTERS 4
#endif

typedef struct mwbuf {
	weight h;
	letter l[MSGLETTERS];
} mwbuf;

_Static_assert(offsetof(mwbuf, l) == sizeof(weight), "mwbuf: letters right after the header");

/* PELCR_LOOPSTAT, where the time of the loop goes (combustion.c) */
#define LOOPSTAT_COUNTERS 40
extern int loopstat_on;
long long LoopNow(void);
#define LOOPNOW() (loopstat_on ? LoopNow() : 0LL)
void LoopStatSetup(void);
void LoopStatFirst(int dest);
void LoopStatPacket(int cause, int dest, int records, long long bsend_ns);
void LoopStatMark(void);
void LoopStatIteration(int work, long long t0, long long t_recv0, long long t_recv, long long t_act, long long t_hold,
                       long long t_end);
void RecvPostClose(void);
void LoopStatPause(long long ns);
void LoopStatCounters(long *c);
void LoopStatMerge(long *total, const long *c);
void LoopStatPrint(const char *who, const long *c, long ranks);

/* a message in the queues of a process; between processes it travels as a record of the
   length of its weight (MessagePack, h/message.h) */
struct messaggio {
	int sender_load; /* piggybacking of the workload of the sending process */

	/* symbolic and graph information */
	int tpy;                   /* the type EOT or ADD_TAG */
	int sender;                /* the process sending this message */
	int side;                  /* the side of the edge on the target */
	edge vsource;              /* the structure storing the "source" of the edge carried by the message*/
	edge vtarget;              /* the structure storing the "target" of the edge carried by the message*/

	/* PELCR_LATENCY (2026-12-29): times of day in microseconds, modulo 2^32, when the message was made
	   (PushMessage), entered an outgoing buffer (push_now) and left with MPI_Bsend; they travel with it */
	unsigned int lat_made, lat_out, lat_sent;

	/* side effects (only in the messages whose weight has an external letter, h/message.h) */
	int funWhich;     /* this message carries a functional symbol: this is symbol table entry */
	int funWait;      /* the function is in the stack with a certain number of arguments */
	                  /* ANTO
	                    Attenzione !!! Modificato temporaneamente per abilitare il
	                    passaggio di costanti long long.
	                    Va definita una migliore stategia per il trasferimento delle
	                    costanti, magari utilizzando funArgs...
	                     ANTO */
	int funNarg;      /* this is the arity of the functional symbol */
	int funType;      /* this is a pointer to the function (output) type */
	/* ANTO */
	PELCR_WIRE_VALUE funValue;
	PELCR_WIRE_VALUE funArgs[MAXNUMARG]; /* ??? Carlo che hai fatto, a che serve questo ? */
	                             /* ANTO */

	/* the weight (MessageWeight): here when it has at most MSGLETTERS letters, else allocated
	   in wlong; a message owns wlong until it is sent, packed or processed */
	weight *wlong;
	mwbuf weight;
	unsigned int lat_recv; /* PELCR_LATENCY: received (FunReceiveMessages); it does not travel */
};

struct mbuffer {
	int first;
	int last;
	int capacity;
	int min_capacity;
	int max_capacity;
	int capacity_hwm;
	int shrink_countdown;
	long grow_count;
	long shrink_count;
	struct messaggio *stack;
};

void ComputeResult();
void CombustionSetup(void); /* the settings of aggregation and placement (also in a backend) */
void PrintResult();

/* PELCR_LATENCY=1 (combustion.c): where the time of a message goes, from PushMessage to its processing */
#define LATENCY_COUNTERS 12
extern int latency_on;
unsigned int LatencyNow(void);
void LatencySent(char *packet, int records);  /* the records of a packet about to leave (MPI_Bsend) */
void LatencyCounters(long *c);                /* the sums of this rank (LATENCY_COUNTERS), then zero */
void LatencyPrint(const char *who, const long *c);

int BDumpS(struct mbuffer *);
int BDump(struct mbuffer *);

void NodeCombustion(node *n, int polarity, int closing, int done);
void EdgeArrival(node *n, struct messaggio *m);
void EotArrival(node *n, int side);
void StoreEot(struct messaggio *m, edge *P);
void StoreMessage(struct messaggio *m, edge *t, edge *s, const weight *w, int sto, int p);
void ShowMessage(struct messaggio *m);

#if MINPRIORITY > 1
int UpperBound(struct messaggio *m);
#endif
edge *InitReference(edge *aux);

void FunReceiveMessages();
void FunInteraction();

void WriteStats();
void InitPendingBuffers(void);
void ResetPendingBuffers(void);
void FreePendingBuffers(void);
void PushIncomingMessage(int priority, struct messaggio *m);
void ResetPendingBufferStats(void);
void RecordPendingBufferLoad(void);

void Finally();
#endif
