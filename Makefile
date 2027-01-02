include Makefile.head

################ common part

BUILDDIR    = build
OBJECTS     = $(BUILDDIR)/parser.tab.o $(BUILDDIR)/lex.yy.o $(BUILDDIR)/lean.tab.o $(BUILDDIR)/lean.yy.o $(BUILDDIR)/read_back.o $(BUILDDIR)/dvm.o $(BUILDDIR)/io.o $(BUILDDIR)/graph.o $(BUILDDIR)/symbolic.o $(BUILDDIR)/weight.o $(BUILDDIR)/fused.o $(BUILDDIR)/message.o $(BUILDDIR)/rev.o $(BUILDDIR)/channel.o $(BUILDDIR)/coldsink.o $(BUILDDIR)/distribution.o $(BUILDDIR)/print.o $(BUILDDIR)/main.o $(BUILDDIR)/buildgraph.o $(BUILDDIR)/combustion.o $(BUILDDIR)/globals.o
PARSERSRC = lex.yy.c parser.tab.c lean.tab.c lean.yy.c
SRCS      = lex.yy.c parser.tab.c lean.tab.c lean.yy.c $(COMPILINGRDIR)read_back.c $(COMPILINGRDIR)dvm.c  $(COMPILINGRDIR)io.c $(COMPILINGRDIR)graph.c $(COMPILINGRDIR)symbolic.c $(COMPILINGRDIR)weight.c $(COMPILINGRDIR)fused.c $(COMPILINGRDIR)message.c $(COMPILINGRDIR)rev.c $(COMPILINGRDIR)channel.c $(COMPILINGRDIR)coldsink.c $(COMPILINGRDIR)distribution.c $(COMPILINGRDIR)print.c $(COMPILINGRDIR)main.c $(COMPILINGRDIR)buildgraph.c $(COMPILINGRDIR)combustion.c $(COMPILINGRDIR)globals.c

GMLDIR      = GML
LOGDIR      = LOGS
REPORTDIR   = REPORTS
SCRIPTDIR   = scripts
OUTDIR      = OUTPUT

BASETYPE='long long'
TESTFILE    = dd3.plcr
LOOP        = 10000000
UNAME_S     := $(shell uname -s)

MAXPENDING ?=
ifneq ($(strip $(MAXPENDING)),)
PENDING_FLAGS = -DMAXPENDING=$(MAXPENDING)
endif

# Build with arbitrary-precision user values using: make GMP=1 [GMP_VALUE_DIGITS=...]
ifeq ($(GMP),1)
GMP_CFLAGS  := $(shell pkg-config --cflags gmp 2>/dev/null)
GMP_LIBS    := $(shell pkg-config --libs gmp 2>/dev/null || echo -lgmp)
GMP_VALUE_DIGITS ?= 256
USER_TYPE_FLAGS = -DPELCR_GMP_USERTYPE -DMAXUSERVALUELEN=$(GMP_VALUE_DIGITS) $(GMP_CFLAGS)
FFI_TARGETS = shared
else
GMP_LIBS    =
USER_TYPE_FLAGS = -DUSERTYPE=$(BASETYPE)
FFI_TARGETS = shared crypt
endif

# Weights are words of integer letters (h/weight.h), at most 64 letters by default
# (both components of Lambda*_nd, at most 2046): the room of the buffers of the product,
# while edges and messages take the letters of their weight.  Override with:
# make MAXLETTERS=32
MAXLETTERS ?=
ifneq ($(strip $(MAXLETTERS)),)
USER_TYPE_FLAGS += -DMAXLETTERS=$(MAXLETTERS)
endif

# The letters of a weight kept in a message (h/combustion.h), 4 by default: a longer
# weight is allocated.  Override with: make MSGLETTERS=8
MSGLETTERS ?=
ifneq ($(strip $(MSGLETTERS)),)
USER_TYPE_FLAGS += -DMSGLETTERS=$(MSGLETTERS)
endif

SHARED_LIB  = shared.so
# the examples (Makefile.mac and Makefile.iulia set it too): before its first use, since the rule
# of $(CRYPTO_LIB) takes its value when it is read (Makefile.linux did not set it: /Crypto/crypto.so)
PEXDIR      ?= pelcrexamples
CRYPTO_DIR  = $(PEXDIR)/Crypto
CRYPTO_LIB  = $(CRYPTO_DIR)/crypto.so
CRYPTO_TESTFILE = Crypto/pkzipBrute.plcr

ifeq ($(UNAME_S),Darwin)
SHLIB_FLAGS = -dynamiclib -undefined dynamic_lookup
else
SHLIB_FLAGS = -shared
endif

PICFLAGS    = -fPIC

NOW = { perl -MTime::HiRes=time -e 'printf "%.3f\n", time' 2>/dev/null || python3 -c 'import time; print("%.3f" % time.time())'; }

RUN1= printf '\043setdir "%s" ; \043open "%s"\n' "$(PEXDIR)" "$(TESTFILE)"
RUN = $(MPIR_HOME)/bin/mpirun -np $(NP) $(BUILDDIR)/$(EXECS) -- -loop $(LOOP)
RUNTEST = $(RUN1)|$(RUN)
LIB_PATH    =
LIB_LIST    = -ldl -lm -lc $(GMP_LIBS)
CFLAGS    =$(ARCHFLAGS) $(OPTFLAGS)
CCFLAGS   = $(CFLAGS)
FFLAGS    = $(OPTFLAGS)

.PHONY: default all objects gcombustion ffi shared crypt crypto go go2 test test2 check-parallel test4 test-crypto test-nd test-lean test-safe bench-mpi run nf visore bench check-examples compare-wolfram clean linux mac docker iulia home FORCE

default: gcombustion ffi

all: default

lex.yy.c: $(COMPILINGRDIR)les.fl
	$(LEX) $(COMPILINGRDIR)les.fl

parser.tab.c: $(COMPILINGRDIR)parser.y
	$(YACC) -d -v $(COMPILINGRDIR)parser.y -b parser

# the Lean frontend (h/lean.h): a second lexer and parser, prefix lean (leanlex, leanparse: the defines
# are in lean.y).  lean.tab.h is a target too: a lean.tab.c without its header is made again.
lean.tab.c lean.tab.h: $(COMPILINGRDIR)lean.y
	$(YACC) -d $(COMPILINGRDIR)lean.y -b lean

lean.yy.c: $(COMPILINGRDIR)lean.fl
	$(LEX) $(COMPILINGRDIR)lean.fl

$(BUILDDIR):
	mkdir -p $(BUILDDIR)

# a compilation error stops the build (the objects of an older build are not linked)
objects: $(BUILDDIR) $(SRCS) lean.tab.h
	$(CC) $(CFLAGS) $(OSFLAGS) -c $(SRCS)
	mv *.o $(BUILDDIR)/
	-mv lex.yy.c parser.tab.* lean.yy.c lean.tab.* $(BUILDDIR)/ 2>/dev/null

gcombustion: parser.tab.c objects
	$(CLINKER) $(ARCHFLAGS) $(OPTFLAGS) $(OSFLAG) -o $(BUILDDIR)/$(EXECS) $(OBJECTS) $(LIB_PATH) $(LIB_LIST)

# the executable, rebuilt only when a source changed (used by run and nf)
$(BUILDDIR)/$(EXECS): $(filter-out lex.yy.c parser.tab.c lean.yy.c lean.tab.c,$(wildcard *.c)) $(wildcard h/*.h) parser.y les.fl lean.y lean.fl
	$(MAKE) gcombustion

ffi: $(FFI_TARGETS)

shared: $(SHARED_LIB)

crypt crypto: $(CRYPTO_LIB)

$(SHARED_LIB): shared.c FORCE
	$(CC) $(OPTFLAGS) $(PICFLAGS) $(SHLIB_FLAGS) -o $@ $< $(GMP_LIBS)

FORCE:

$(CRYPTO_LIB): $(CRYPTO_DIR)/crypto.c $(CRYPTO_DIR)/Swap/SwapEndian.c $(CRYPTO_DIR)/Swap/SwapEndian.h
	$(CC) $(OPTFLAGS) $(PICFLAGS) -I$(CRYPTO_DIR) $(SHLIB_FLAGS) -o $@ $(CRYPTO_DIR)/crypto.c $(CRYPTO_DIR)/Swap/SwapEndian.c

go:	NP=1
go:
	$(RUN)

go2: NP=2
go2:
	$(RUN)

test: NP=1
test:
	mkdir -p $(GMLDIR) $(LOGDIR) $(REPORTDIR) $(SCRIPTDIR)
	$(RUNTEST)

test2: NP=2
test2:
	mkdir -p $(GMLDIR) $(LOGDIR) $(REPORTDIR) $(SCRIPTDIR)
	$(RUNTEST)

# make check-parallel NP=16 TESTFILE=dd3.plcr: the same term on 1 rank and on NP ranks; the family
# reductions must be the same.  Prints the elapsed (wall-clock) times, the speedup T1/TNP and the
# efficiency speedup/NP (100 % = ideal speedup NP).  The times include the start of mpirun.
check-parallel:
	mkdir -p $(GMLDIR) $(LOGDIR) $(REPORTDIR) $(SCRIPTDIR)
	@seq_log=$$(mktemp $(LOGDIR)/pelcr-seq-log.XXXXXX); \
	par_log=$$(mktemp $(LOGDIR)/pelcr-par-log.XXXXXX); \
	echo "Running sequential test with $(TESTFILE)"; \
	t0=$$($(NOW)); \
	$(RUN1)|$(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np 1 $(BUILDDIR)/$(EXECS) -- -loop $(LOOP) > $$seq_log 2>&1; \
	t1=$$($(NOW)); \
	echo "Running parallel test with $(TESTFILE) on $(NP) ranks"; \
	$(RUN1)|$(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np $(NP) $(BUILDDIR)/$(EXECS) -- -loop $(LOOP) > $$par_log 2>&1; \
	t2=$$($(NOW)); \
	seq_family=$$(awk '/family reductions/ { value = $$NF } END { print value }' $$seq_log); \
	par_family=$$(awk '/family reductions/ { sum += $$NF } END { print sum + 0 }' $$par_log); \
	if [ -z "$$seq_family" ]; then \
		echo "Unable to extract sequential family reductions"; \
		cat $$seq_log; \
		rm -f $$seq_log $$par_log; \
		exit 1; \
	fi; \
	awk -v t0=$$t0 -v t1=$$t1 -v t2=$$t2 -v np=$(NP) 'BEGIN { \
		seq = t1 - t0; par = t2 - t1; s = (par > 0) ? seq / par : 0; \
		printf "elapsed time  1 rank : %9.3f s\n", seq; \
		printf "elapsed time %2d ranks: %9.3f s\n", np, par; \
		printf "speedup %.2f (ideal %d), efficiency %.1f %% of the ideal speedup\n", s, np, 100 * s / np }'; \
	if [ "$$par_family" -ne "$$seq_family" ]; then \
		echo "Family reductions mismatch: sequential=$$seq_family parallel_sum=$$par_family"; \
		echo "--- Sequential log ---"; \
		cat $$seq_log; \
		echo "--- Parallel log ---"; \
		cat $$par_log; \
		rm -f $$seq_log $$par_log; \
		exit 1; \
	fi; \
	echo "Family reductions match: $$seq_family"; \
	rm -f $$seq_log $$par_log

test4: NP=4
test4:
	mkdir -p $(GMLDIR) $(LOGDIR) $(REPORTDIR) $(SCRIPTDIR)
	$(RUNTEST)

# make test-safe [SAFEPAIRS=300000] [SAFELETTERS=20] [SAFESEED=...]: the differential test of the fused runs
# (PELCR_SAFE, h/fused.h, agents/safe-fresh.md): random token words with chains and fused runs, the product
# with the fused letters against the product of the same words without them (tests/safe_differential.c)
SAFEPAIRS   ?= 300000
SAFELETTERS ?= 20
test-safe: $(BUILDDIR)/$(EXECS)
	$(CC) $(CFLAGS) $(OSFLAGS) -o $(BUILDDIR)/safe_differential tests/safe_differential.c $(filter-out $(BUILDDIR)/symbolic.o $(BUILDDIR)/main.o,$(OBJECTS)) $(LIB_PATH) $(LIB_LIST)
	ulimit -s unlimited 2>/dev/null; $(BUILDDIR)/safe_differential $(SAFEPAIRS) $(SAFELETTERS) $(SAFESEED)

# make bench-mpi NP=128: the floor of MPI latency on this machine (tests/mpi_pingpong.c), to compare with the
# ~20 us of a hop of the critical chain of PELCR (agents/MEMORY.md, PELCR_LATENCY).  Ping-pong between rank 0 and
# a rank on the same core, on the same socket and on the other socket (the placement is that of MPIRUNFLAGS),
# with MPI_Send, MPI_Bsend and MPI_Isend, the last two received as PELCR does (MPI_Improbe + MPI_Mrecv); then a
# token around all the ranks.  The table also goes to $(OUTDIR)/bench-mpi-<date>.txt.
PINGITER  ?= 10000
PINGHOPS  ?= 2000
PINGSIZES ?= 64 128 256 1024 4096 16384 65536
bench-mpi:
	@mkdir -p $(BUILDDIR) $(OUTDIR)
	$(CC) -O2 -o $(BUILDDIR)/mpi_pingpong tests/mpi_pingpong.c
	@out=$(OUTDIR)/bench-mpi-$$(date +%Y%m%d-%H%M%S).txt; \
	echo "$(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np $(RUNNP) $(BUILDDIR)/mpi_pingpong -i $(PINGITER) -r $(PINGHOPS) $(PINGSIZES)"; \
	$(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np $(RUNNP) $(BUILDDIR)/mpi_pingpong -i $(PINGITER) -r $(PINGHOPS) $(PINGSIZES) | tee $$out; \
	echo "table: $$out"

# NDPELCR: read-back of terms with choices against nf(t) and EX(tau(t)) of the ND-PELCR model
# (needs NDPELCR_PYTHON=.../ND-VM-PELCR/python, see agents/readback/README.md)
NDRANDOM ?= 50
test-nd: gcombustion
	$(if $(strip $(BACKEND)),PELCR_BACKEND=$(BACKEND)) python3 agents/readback/test_c_readback.py --exe $(BUILDDIR)/$(EXECS) --random $(NDRANDOM)

# Frontend and backend (h/channel.h): the backend keeps only the hot graph and is always available;
# a frontend parses the terms, keeps their cold nodes and gets the whole final graph, for any NP.
#   make serve NP=8 PORT=7070                       the backend (foreground; Ctrl-C stops it)
#   make run FILE=dd3.plcr BACKEND=localhost:7070   a frontend: the term evaluated by the backend
#   make nf FILE=dd2.plcr BACKEND=localhost:7070    ... and its normal form
#   make test-nd BACKEND=localhost:7070             the read-back tests through the backend
#   PELCR_FRONTEND_SINK=count make run FILE=dd5.plcr BACKEND=localhost:7070
#                                                   the ranks of the backend count and drop the cold
#                                                   edges (h/channel.h; scripts/prova-fsink.sh compares
#                                                   it with PELCR_COLD_SINK=count and with make bench)
# Only pure terms and terms with choices for now (no constants and external functions, no FIRES).
PORT    ?= 7070
BACKEND ?=

serve: $(BUILDDIR)/$(EXECS)
	@mkdir -p $(LOGDIR) $(OUTDIR)
	$(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np $(RUNNP) $(BUILDDIR)/$(EXECS) -- -serve $(PORT)

# Run one term with the C machine only, no Python:
#   make run FILE=nd/two-ab.plcr                     a file (in $(PEXDIR), or a path from here)
#   make run EXPR='(\f.\x.(f)(f)x)[a + b]'           a term (EXPR: TERM is the type of the terminal)
#   make run FILE=lean/two-ab.lean                   a file in the syntax of Lean 4 (h/lean.h): its
#                                                    #reduce and #eval are the terms
#   make run LEANEXPR='(fun f x => f (f x)) (choice a b)'   a term in the syntax of Lean 4
#   make run FILE=nd/delta-I-delta.plcr FIRES=3000   stop after 3000 compositions
#   make run FILE=dd4.plcr NP=16                     16 MPI ranks (mpirun; MPIRUNFLAGS=--oversubscribe
#                                                    if the machine has fewer cores)
# One rank: the final graph goes to $(RUNDIR)/<name>.json (-readback) and $(RUNDIR)/<name>.gml (-gml).
# Several ranks: each rank has its part of the graph, so no read-back; the statistics of the ranks
# are summed.  Through a backend (BACKEND=host:port, see make serve) the frontend has the whole
# final graph, whatever the ranks of the backend.  The output of PELCR goes to $(RUNDIR)/<name>.log; the statistics are printed.
# make nf ...: the same run, then the normal form, read back from the final graph by the decoder of
# the ND-PELCR article (Python, agents/readback/pelcr_c_readback.py).
RUNDIR  ?= $(OUTDIR)/run
FIRES   ?= 0
RUNNAME  = $(if $(strip $(EXPR)$(LEANEXPR)),term,$(basename $(notdir $(FILE))))
# a Lean file (h/lean.h): at its end the input of PELCR goes on, so it needs a #quit after the #open
RUNLEAN  = $(if $(or $(filter %.lean,$(FILE)),$(strip $(LEANEXPR))),x)
RUNQUIT  = $(if $(RUNLEAN),\043quit ;\n)
RUNFIRES = $(if $(filter-out 0,$(FIRES)),-fires $(FIRES))
RUNNP    = $(if $(strip $(NP)),$(strip $(NP)),1)
RUNMPI   = $(if $(strip $(BACKEND)),,$(if $(filter-out 1,$(RUNNP)),$(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np $(RUNNP)))
RUNDUMP  = $(if $(and $(filter-out 1,$(RUNNP)),$(if $(strip $(BACKEND)),,x)),,-readback $(RUNDIR)/$(RUNNAME).json -gml $(RUNDIR)/$(RUNNAME).gml)
RUNFRONT = $(if $(strip $(BACKEND)),-frontend $(BACKEND))
RUNRANKS = $(if $(strip $(BACKEND)),1,$(RUNNP))

run: $(BUILDDIR)/$(EXECS)
	@if [ -z "$(strip $(FILE)$(EXPR)$(LEANEXPR))" ]; then \
	  printf '%s\n' "usage: make run FILE=nd/two-ab.plcr   or   make run EXPR='(\f.\x.(f)(f)x)[a + b]'   or   make run LEANEXPR='(fun f x => f (f x)) (choice a b)'   [FIRES=N] [NP=N] [BACKEND=host:port]"; exit 2; fi
	@if [ -n "$(strip $(BACKEND))" ] && [ "$(FIRES)" != "0" ]; then echo "make run: FIRES is not available through a backend"; exit 2; fi
	@mkdir -p $(LOGDIR) $(RUNDIR)
	@if [ -n '$(strip $(EXPR))' ]; then \
	  printf '%s ;\n\043quit ;\n' '$(EXPR)' > $(RUNDIR)/term.plcr; dir=$(RUNDIR); file=term.plcr; \
	elif [ -n '$(strip $(LEANEXPR))' ]; then \
	  printf '\043reduce %s\n' '$(LEANEXPR)' > $(RUNDIR)/term.lean; dir=$(RUNDIR); file=term.lean; \
	elif [ -f '$(FILE)' ]; then dir=$$(dirname '$(FILE)'); file=$$(basename '$(FILE)'); \
	elif [ -f '$(PEXDIR)/$(FILE)' ]; then dir=$(PEXDIR); file='$(FILE)'; \
	else echo "$(FILE): not found (neither here nor in $(PEXDIR))"; exit 2; fi; \
	rm -f $(RUNDIR)/$(RUNNAME).json $(RUNDIR)/$(RUNNAME).gml; \
	t0=$$($(NOW)); \
	printf '\043setdir "%s" ; \043open "%s"\n$(RUNQUIT)' "$$dir" "$$file" | \
	  $(RUNMPI) $(BUILDDIR)/$(EXECS) -- -loop $(LOOP) $(RUNFIRES) $(RUNDUMP) $(RUNFRONT) > $(RUNDIR)/$(RUNNAME).log 2>&1; \
	t1=$$($(NOW)); \
	if [ -n "$(strip $(BACKEND))" ]; then \
	  awk -v t0=$$t0 -v t1=$$t1 'BEGIN { printf "elapsed time (frontend of $(BACKEND)): %.3f s\n", t1 - t0 }'; \
	  grep -a -E 'frontend of|final nodes|edge compositions|\) fires|family reductions|hot nodes left|ERROR|PELCR frontend' $(RUNDIR)/$(RUNNAME).log; \
	else \
	awk -v t0=$$t0 -v t1=$$t1 -v np=$(RUNNP) 'BEGIN { printf "elapsed time (%d rank%s): %.3f s\n", np, (np > 1) ? "s" : "", t1 - t0 }'; \
	fi; \
	if [ $(RUNRANKS) -gt 1 ]; then \
	  grep -a -E 'ERROR' $(RUNDIR)/$(RUNNAME).log; \
	  awk '/final nodes/ {n += $$NF; r++} /edge compositions/ {c += $$NF} /^\([0-9]+\) fires/ {f += $$NF} \
	       /family reductions/ {m += $$NF} END {if (r) printf "%d ranks: final nodes %d, edge compositions %d, fires %d, family reductions %d\n", r, n, c, f, m; \
	       else {print "no statistics"; exit 1}}' $(RUNDIR)/$(RUNNAME).log || { tail -20 $(RUNDIR)/$(RUNNAME).log; exit 1; }; \
	  echo "output: $(RUNDIR)/$(RUNNAME).log"; \
	  exit 0; fi; \
	if [ -z "$(strip $(BACKEND))" ]; then \
	  grep -a -E 'final nodes|edge compositions|^\(0\) fires|family reductions|ERROR' $(RUNDIR)/$(RUNNAME).log; fi; \
	if [ -f $(RUNDIR)/$(RUNNAME).json ]; then \
	  echo "final graph: $(RUNDIR)/$(RUNNAME).json, $(RUNDIR)/$(RUNNAME).gml   output: $(RUNDIR)/$(RUNNAME).log"; \
	else echo "no final graph, see $(RUNDIR)/$(RUNNAME).log:"; tail -20 $(RUNDIR)/$(RUNNAME).log; exit 1; fi

nf:
	@if [ $(RUNRANKS) -gt 1 ]; then echo "make nf: the read-back needs one rank (NP=1), or a backend (BACKEND=host:port, make serve)"; exit 2; fi
	@$(MAKE) --no-print-directory run
	@python3 agents/readback/pelcr_c_readback.py $(if $(filter-out 0,$(FIRES)),--partial) $(if $(RUNLEAN),--lean) $(RUNDIR)/$(RUNNAME).json

# make test-lean [BACKEND=host:port]: every $(PEXDIR)/lean/<name>.lean against its twin in the PELCR
# language ($(PEXDIR)/<name>.plcr, $(PEXDIR)/nd/<name>.plcr or $(PEXDIR)/lean/<name>.plcr): the same
# normal form (make nf) and, on one rank without a backend, the same statistics (the two parsers build
# the same initial graph).  LEANRUNONLY: terms whose normal form is too big for the read-back, compared
# on the statistics only (make run), not through a backend.
LEANRUNONLY ?= dd3 dd4
LEANCMP      = $(if $(strip $(BACKEND)),normal form:,normal form:|final nodes|edge compositions|family reductions)

test-lean: $(BUILDDIR)/$(EXECS)
	@same=0; diff=0; \
	for f in $(PEXDIR)/lean/*.lean; do \
	  name=$$(basename $$f .lean); \
	  if [ -f $(PEXDIR)/$$name.plcr ]; then twin=$$name.plcr; \
	  elif [ -f $(PEXDIR)/nd/$$name.plcr ]; then twin=nd/$$name.plcr; \
	  elif [ -f $(PEXDIR)/lean/$$name.plcr ]; then twin=lean/$$name.plcr; else continue; fi; \
	  case " $(LEANRUNONLY) " in *" $$name "*) target=run;; *) target=nf;; esac; \
	  if [ -n "$(strip $(BACKEND))" ] && [ $$target = run ]; then continue; fi; \
	  a=$$($(MAKE) --no-print-directory $$target FILE=lean/$$name.lean 2>&1 | grep -a -E '$(LEANCMP)' | sed 's/^ *//'); \
	  b=$$($(MAKE) --no-print-directory $$target FILE=$$twin 2>&1 | grep -a -E '$(LEANCMP)' | sed 's/^ *//'); \
	  if [ -n "$$a" ] && [ "$$a" = "$$b" ]; then same=$$((same + 1)); \
	    printf 'same  %-28s %-24s %s\n' lean/$$name.lean $$twin "$$(printf '%s\n' "$$a" | head -1 | cut -c1-70)"; \
	  else diff=$$((diff + 1)); printf 'DIFF  %-28s %s\n' lean/$$name.lean $$twin; \
	    printf '%s\n' "$$a" | sed 's/^/   lean: /'; printf '%s\n' "$$b" | sed 's/^/   plcr: /'; fi; \
	done; \
	echo "test-lean: $$same same, $$diff different"; [ $$diff -eq 0 ]

# make visore FILE=dd2.plcr [A='PELCR_MIRROR=0'] [B=] [FIRES=N] [PATCHES=...] [TITLE=...] [NAME=...]: the
# step viewer of the reduction, one run or two (A and B: lists of environment variables) on one rank, of a
# file, an EXPR or a LEANEXPR; HEAD with agents/visore/visore.patch, built once outside the repository;
# the page is OUTPUT/visore/<name>.html (agents/visore/LEGGIMI.md)
visore:
	@$(if $(filter-out undefined,$(origin A)),A='$(A)') $(if $(filter-out undefined,$(origin B)),B='$(B)') \
	  FILE='$(FILE)' EXPR='$(EXPR)' LEANEXPR='$(LEANEXPR)' FIRES='$(FIRES)' PATCHES='$(PATCHES)' \
	  $(if $(TITLE),TITLE='$(TITLE)') $(if $(NAME),NAME='$(NAME)') KEEP='$(KEEP)' bash agents/visore/visore.sh

# make bench TESTFILE=dd6.plcr NPS="1 16" LIMIT=3600
# With PELCR_COLD_SINK=count in the environment the final graph (the cold nodes, about three quarters of
# the memory of dd6) does not stay in memory: its edges are only counted (h/coldsink.h); with
# PELCR_COLD_SINK=<dir> each rank writes them in <dir>, and agents/readback/pelcr_cold_to_json.py makes the
# read-back dump.  Pure terms and terms with choices only.
# For every number of ranks in NPS: status (completed, queue full, time limit, stopped), elapsed time,
# peak memory (sum of the resident memory of the PELCR processes of this user on this machine, sampled
# every second) and the work done: compositions, nodes, family reductions (final statistics, or the
# last line of the statistics logs for a run that did not end; "MPI buffer": the buffer of MPI_Bsend
# was full; "out of memory": an allocation failed; "killed (9)": a process got SIGKILL, e.g. from the
# kernel when the memory is over on a machine without swap; "signal N": a process died on signal N;
# "exit N": a process stopped with exit code N, e.g. 255 when PELCR could not allocate memory).  The queue limit is raised
# (BENCH_PENDING_MAX, BENCH_RAM_PERCENT) so that a run stops on memory or on LIMIT, not on the default
# size of the queue.  Then speedup and efficiency against NP=1 (both completed), or the ratio of the
# compositions per second.  Summary in $(OUTDIR)/bench-<name>.txt, output of each run in
# $(OUTDIR)/bench/<name>-np<N>.log; the statistics logs are deleted (KEEPLOGS=1 keeps them).
NPS               ?= 1 16
LIMIT             ?= 3600
BENCH_PENDING_MAX ?= 2000000000
BENCH_RAM_PERCENT ?= 25
BENCHNAME = $(basename $(notdir $(TESTFILE)))

bench: $(BUILDDIR)/$(EXECS)
	@mkdir -p $(LOGDIR) $(OUTDIR)/bench
	@name=$(BENCHNAME); stats=$$(echo "$$name" | sed 's/[^A-Za-z0-9_-]/_/g'); \
	out=$(OUTDIR)/bench-$$name.txt; rec=$(OUTDIR)/bench/$$name.rec; : > $$rec; me=$$(id -un); \
	printf 'PELCR bench: %s on %s, %s; time limit %s s, queue max %s, RAM for the queues %s %%\n' \
	  '$(TESTFILE)' "$$(hostname)" "$$(date '+%Y-%m-%d %H:%M')" $(LIMIT) $(BENCH_PENDING_MAX) $(BENCH_RAM_PERCENT) | tee $$out; \
	printf '%4s  %-13s %10s %9s %14s %14s %7s %11s\n' NP status elapsed_s peak_GB compositions nodes family comp/s | tee -a $$out; \
	for np in $(NPS); do \
	  log=$(OUTDIR)/bench/$$name-np$$np.log; rm -f $(LOGDIR)/$$stats-np=$$np-*stats.log; status=; peak=0; \
	  t0=$$($(NOW)); \
	  printf '\043setdir "%s" ; \043open "%s"\n' '$(PEXDIR)' '$(TESTFILE)' | \
	    PELCR_PENDING_MAX=$(BENCH_PENDING_MAX) PELCR_PENDING_RAM_PERCENT=$(BENCH_RAM_PERCENT) \
	    $(MPIR_HOME)/bin/mpirun $(MPIRUNFLAGS) -np $$np $(BUILDDIR)/$(EXECS) -- -loop $(LOOP) > $$log 2>&1 & pid=$$!; \
	  while kill -0 $$pid 2>/dev/null; do \
	    rss=$$(ps -U "$$me" -o rss= -o comm= | awk '/combustion/ {s += $$1} END {print s + 0}'); \
	    [ "$$rss" -gt "$$peak" ] && peak=$$rss; \
	    if awk -v a=$$t0 -v b=$$($(NOW)) -v l=$(LIMIT) 'BEGIN {exit !(b - a > l)}'; then status="time limit"; kill $$pid 2>/dev/null; fi; \
	    sleep 1; \
	  done; \
	  wait $$pid 2>/dev/null; t1=$$($(NOW)); \
	  if [ -z "$$status" ]; then \
	    if grep -q 'family reductions' $$log; then status=completed; \
	    elif grep -q 'Exceeded size of incoming buffer' $$log; then status="queue full"; \
	    elif grep -q 'MPI_ERR_BUFFER' $$log; then status="MPI buffer"; \
	    elif grep -q -i 'allocation fail' $$log; then status="out of memory"; \
	    else sig=$$(grep -o -E 'exited on signal [0-9]+' $$log | head -1 | awk '{print $$NF}'); \
	      code=$$(grep -o -E 'Exit code: +[0-9]+' $$log | head -1 | awk '{print $$NF}'); \
	      case "$$sig" in 9) status="killed (9)";; "") status=$${code:+exit $$code}; status=$${status:-stopped};; *) status="signal $$sig";; esac; fi; fi; \
	  if [ "$$status" = completed ]; then \
	    work=$$(awk '/final nodes/ {n += $$NF} /edge compositions/ {c += $$NF} /family reductions/ {f += $$NF} END {print c, n, f}' $$log); \
	  else \
	    work=$$(for f in $(LOGDIR)/$$stats-np=$$np-*stats.log; do [ -f "$$f" ] && tail -1 "$$f"; done | \
	            awk '{c += $$6; n += $$10} END {print c + 0, n + 0, "-"}'); fi; \
	  [ -n "$(KEEPLOGS)" ] || rm -f $(LOGDIR)/$$stats-np=$$np-*stats.log; \
	  echo "$$np $$t0 $$t1 $$peak $$work $$status" | awk '{ e = $$3 - $$2; st = $$8; for (i = 9; i <= NF; i++) st = st " " $$i; \
	    printf "%4d  %-13s %10.1f %9.2f %14d %14d %7s %11.0f\n", $$1, st, e, $$4 / 1048576, $$5, $$6, $$7, (e > 0) ? $$5 / e : 0 }' | tee -a $$out; \
	  echo "$$np $$t0 $$t1 $$work $$status" >> $$rec; \
	done; \
	awk '{ np = $$1; e[np] = $$3 - $$2; c[np] = $$4; st[np] = $$7 $$8; o[++k] = np } \
	  END { if (!(1 in e)) exit; for (i = 1; i <= k; i++) { n = o[i]; if (n == 1) continue; \
	    if (st[1] == "completed" && st[n] == "completed") \
	      printf "NP=%d: speedup %.2f (ideal %d), efficiency %.1f %% of the ideal speedup\n", n, e[1] / e[n], n, 100 * e[1] / e[n] / n; \
	    else if (e[1] > 0 && e[n] > 0 && c[1] > 0) \
	      printf "NP=%d: compositions per second %.2f times those of NP=1 (not both completed)\n", n, (c[n] / e[n]) / (c[1] / e[1]); } }' $$rec | tee -a $$out; \
	echo "summary: $$out"

# the checks of the read-back (Python: the decoder and the model of the ND-PELCR article)
check-examples: $(BUILDDIR)/$(EXECS)
	python3 agents/readback/check_examples.py --exe $(BUILDDIR)/$(EXECS) --report $(OUTDIR)/check_examples.txt $(if $(BASE),--base $(BASE))

compare-wolfram: $(BUILDDIR)/$(EXECS)
	python3 agents/readback/compare_wolfram.py --exe $(BUILDDIR)/$(EXECS) $(if $(WOLFRAM),--wolfram "$(WOLFRAM)")

test-crypto: NP=1
test-crypto: TESTFILE=$(CRYPTO_TESTFILE)
test-crypto: gcombustion crypt
	mkdir -p $(GMLDIR) $(LOGDIR) $(REPORTDIR) $(SCRIPTDIR)
	$(RUNTEST)

clean:
	/bin/rm -f y.output run.*.log core *.log *~ *~ OUTPUT/*.*  h/*~ $(SHARED_LIB) $(CRYPTO_LIB) $(CRYPTO_DIR)/*.o $(CRYPTO_DIR)/Swap/*.o
	/bin/rm -rf $(BUILDDIR) $(LOGDIR) $(REPORTDIR) $(OUTDIR)

linux:
	rm Makefile.head
	ln -s Makefile.linux Makefile.head
	make all

mac:
	rm Makefile.head
	ln -s Makefile.mac Makefile.head
	make all
 
docker:
	rm Makefile.head
	ln -s Makefile.docker Makefile.head
	make all

iulia:
	rm Makefile.head
	ln -s Makefile.iulia Makefile.head
	make all
	
home: gcombustion
