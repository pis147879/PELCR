#!/bin/bash
# The frontend sink (h/channel.h, PELCR_FRONTEND_SINK=count): the ranks of the backend count and drop
# the cold edges of the channel, the frontend gets only the changes of its debts.  Every run goes
# through a target of the Makefile (bench, serve, run, nf).  Three ways for each term, PELCR_REV, NP:
#
#   local   a plain MPI job, each rank counts and drops its own cold edges (PELCR_COLD_SINK=count
#           make bench): the reference
#   front   frontend and backend, the cold edges travel to the frontend, which counts them
#           (PELCR_COLD_SINK=count make run BACKEND=...)
#   fsink   frontend and backend with the frontend sink (PELCR_FRONTEND_SINK=count make run BACKEND=...)
#
# Each front and fsink run has a backend of its own.  Then, for each NP in TERM_NPS, the end of the
# terms on one backend that stays up: REPEAT rounds of TERM_FILES with the frontend sink, a frontend
# without it after each round (the two kinds of channel one after the other), the families of each
# term the same in every round; then the read-back on that backend (make nf BACKEND=...) of RB_FILES,
# against make nf without a backend.
#
# Usage, from the root of the repository:
#   scripts/prova-fsink.sh                                   cloud: dd3 dd4, NP 1 2 4 8, PELCR_REV 0 1
#   FILES="dd5.plcr" NPS="16 32 64 128 256" REVS=1 TERM_NPS="128" scripts/prova-fsink.sh     iulia
#   FILES="dd6.plcr" NPS="128 256" REVS=1 TERM_NPS= RB_FILES= RUN_LIMIT=7200 LIMIT=7200 scripts/prova-fsink.sh
# Variables (default): FILES ("dd3.plcr dd4.plcr")  NPS ("1 2 4 8")  REVS ("0 1")  MODES ("local front fsink")
#   TERM_NPS ("2 4")  TERM_FILES ("dd2.plcr dd3.plcr dd4.plcr")  TERM_REV (1)  REPEAT (5)
#   RB_FILES ("dd2.plcr 2I.plcr ki.plcr d4.plcr")  RUN_LIMIT (1800 s for a frontend run)  LIMIT (3600, bench)
#   PORT (7270)  OUT (OUTPUT/prova-fsink/<host>-<date>)  NOBUILD (0)  MPIRUNFLAGS: passed on (on iulia
#   Makefile.iulia has the defaults: --use-hwthread-cpus --map-by hwthread --bind-to hwthread and btl_vader).
# Output: $OUT/results.csv, $OUT/summary.txt, the logs under $OUT.

set -u
cd "$(dirname "$0")/.." || exit 2

FILES=${FILES:-dd3.plcr dd4.plcr}
NPS=${NPS:-1 2 4 8}
REVS=${REVS:-0 1}
MODES=${MODES:-local front fsink}
TERM_NPS=${TERM_NPS-2 4}
TERM_FILES=${TERM_FILES:-dd2.plcr dd3.plcr dd4.plcr}
TERM_REV=${TERM_REV:-1}
REPEAT=${REPEAT:-5}
RB_FILES=${RB_FILES-dd2.plcr 2I.plcr ki.plcr d4.plcr}
RUN_LIMIT=${RUN_LIMIT:-1800}
LIMIT=${LIMIT:-3600}
PORT=${PORT:-7270}
HOST=$(hostname -s 2>/dev/null || hostname)
GITREV=$(git rev-parse --short HEAD 2>/dev/null || echo nogit)
OUT=${OUT:-OUTPUT/prova-fsink/$HOST-$(date +%Y%m%d-%H%M%S)}
MF=()
[ -n "${MPIRUNFLAGS:-}" ] && MF=("MPIRUNFLAGS=$MPIRUNFLAGS")
mkdir -p "$OUT"
CSV=$OUT/results.csv
echo "mode,file,rev,np,rep,status,families,compositions,cold_edges,cold_nodes,elapsed_s,hot_left,channel_records,debt_records,debt_blocks,bytes_not_sent,nf,log" > "$CSV"
dirty=$(git status --porcelain -- '*.c' 'h/*.h' parser.y les.fl 'Makefile*' 2>/dev/null | awk '{printf " %s", $2}')
{
	echo "$HOST, $(date '+%Y-%m-%d %H:%M'), HEAD $GITREV${dirty:+, sources changed:$dirty}"
	echo "FILES=$FILES NPS=$NPS REVS=$REVS MODES=$MODES"
	echo "TERM_NPS=$TERM_NPS TERM_FILES=$TERM_FILES TERM_REV=$TERM_REV REPEAT=$REPEAT RB_FILES=$RB_FILES"
	echo "RUN_LIMIT=$RUN_LIMIT LIMIT=$LIMIT MPIRUNFLAGS=${MPIRUNFLAGS:-(Makefile)}"
} > "$OUT/info.txt"
cat "$OUT/info.txt"

if [ "${NOBUILD:-0}" = 0 ]; then
	make --no-print-directory gcombustion > "$OUT/build.log" 2>&1 || { echo "build failed: $OUT/build.log"; exit 1; }
fi

kill_tree() {
	local c
	for c in $(pgrep -P "$1" 2>/dev/null); do kill_tree "$c"; done
	kill -TERM "$1" 2>/dev/null
}

# run_limited SECONDS LOG cmd...: rc 124 when stopped at the limit
run_limited() {
	local lim=$1 log=$2 pid t=0
	shift 2
	"$@" > "$log" 2>&1 &
	pid=$!
	while kill -0 "$pid" 2>/dev/null; do
		if [ "$t" -ge $((lim * 5)) ]; then kill_tree "$pid"; sleep 1; kill_tree "$pid"; wait "$pid" 2>/dev/null; return 124; fi
		sleep 0.2; t=$((t + 1))
	done
	wait "$pid"
}

SERVE_PID=
SERVE_LOG=
SERVE_N=0
start_backend() { # np rev
	local t=0
	SERVE_LATE=0
	SERVE_N=$((SERVE_N + 1))
	SERVE_LOG=$OUT/serve/rev$2-np$1-$SERVE_N.log
	mkdir -p "$OUT/serve"
	env PELCR_REV="$2" make --no-print-directory serve NP="$1" PORT="$PORT" ${MF[@]+"${MF[@]}"} > "$SERVE_LOG" 2>&1 &
	SERVE_PID=$!
	while ! grep -a -q 'waiting for frontends' "$SERVE_LOG"; do
		if ! kill -0 "$SERVE_PID" 2>/dev/null || [ "$t" -ge 900 ]; then
			echo "backend NP=$1 PELCR_REV=$2 did not start: $SERVE_LOG"; kill_tree "$SERVE_PID"; SERVE_PID=; return 1; fi
		sleep 0.2; t=$((t + 1))
	done
}
stop_backend() {
	[ -n "$SERVE_PID" ] || return 0
	kill_tree "$SERVE_PID"; sleep 1; kill_tree "$SERVE_PID"; wait "$SERVE_PID" 2>/dev/null; SERVE_PID=
	# no rank of the backend may outlive it
	if pgrep -f -- "-serve $PORT" > /dev/null 2>&1; then
		echo "   ranks of the backend still alive after its stop: killed" | tee -a "$OUT/leftover.txt"
		pkill -f -- "-serve $PORT"; sleep 1; pkill -9 -f -- "-serve $PORT"
	fi
}
backend_alive() { [ -n "$SERVE_PID" ] && kill -0 "$SERVE_PID" 2>/dev/null && ! grep -a -q -E 'signal|Segmentation|aborted' "$SERVE_LOG"; }
trap 'stop_backend; exit 130' INT TERM

# frontstats LOG: families compositions cold_edges cold_nodes elapsed hot channel_records debt_records debt_blocks bytes
# (channel_records: records of edges on the channel; debt_records, debt_blocks: net changes of the debts that the
# frontend received with the frontend sink; bytes: the bytes of the records of the edges that the ranks did not send)
frontstats() {
	awk '
	/edge compositions +:/ { split($0, a, ":"); split(a[2], b, " "); c = b[1] }
	/family reductions +:/ { split($0, a, ":"); split(a[2], b, " "); f = b[1] }
	/hot nodes left +:/ { split($0, a, ":"); split(a[2], b, " "); h = b[1]; seen = 1 }
	/elapsed time +:/ { split($0, a, ":"); split(a[2], b, " "); e = b[1] }
	/cold graph out of memory: [0-9]+ edges/ { for (i = 1; i <= NF; i++) { if ($i == "edges,") ce = $(i - 1); if ($i == "cold" && $(i + 1) == "nodes") cn = $(i - 1) } }
	/channel +: .* received/ { for (i = 1; i <= NF; i++) if ($i == "received") r = $(i - 1) }
	/frontend sink +: .*bytes/ { for (i = 1; i <= NF; i++) if ($i == "bytes") by = substr($(i - 1), 2) }
	/frontend sink debts/ { for (i = 1; i <= NF; i++) { if ($i == "received") dr = $(i + 1); if ($i == "blocks") db = $(i - 1) } }
	END { if (!seen) { print "- - - - - - - - - -"; exit }
	      print f + 0, c + 0, (ce == "" ? "-" : ce), (cn == "" ? "-" : cn), (e == "" ? "-" : e), h + 0, (r == "" ? 0 : r),
	            (dr == "" ? "-" : dr), (db == "" ? "-" : db), (by == "" ? "-" : by) }' "$1"
}

frontrun() { # mode file rev np rep log-dir ; the backend is up
	local mode=$1 f=$2 rev=$3 np=$4 rep=$5 d=$6 n rc st log
	n=$(basename "$f" .plcr); mkdir -p "$d"; log=$d/$n.out
	if [ "$mode" = fsink ]; then
		run_limited "$RUN_LIMIT" "$log" env PELCR_FRONTEND_SINK=count make --no-print-directory run FILE="$f" BACKEND="localhost:$PORT" RUNDIR="$d"; rc=$?
	else
		run_limited "$RUN_LIMIT" "$log" env PELCR_COLD_SINK=count make --no-print-directory run FILE="$f" BACKEND="localhost:$PORT" RUNDIR="$d"; rc=$?
	fi
	set -- $(frontstats "$d/$n.log")
	# no final graph with a sink, so make run ends with an error: the term is over when the frontend
	# prints the counters of the backend (hot nodes left)
	if [ "$rc" = 124 ]; then st=timeout; elif [ "$1" != "-" ] && ! grep -a -q ERROR "$d/$n.log"; then st=ok; else st=error; fi
	# faults of the protocol of the frontend sink, if any: debts after the end of the term (frontend), or
	# still in the batch of a rank when the counters are asked (backend)
	grep -a -q 'after the end of the term' "$d/$n.log" && st="$st+late-debts"
	[ "$(grep -a -c 'still in the batch' "$SERVE_LOG")" != "${SERVE_LATE:-0}" ] && { st="$st+debts-left"; SERVE_LATE=$(grep -a -c 'still in the batch' "$SERVE_LOG"); }
	backend_alive || st="$st+backend-died"
	echo "$mode,$f,$rev,$np,$rep,$st,$1,$2,$3,$4,$5,$6,$7,$8,$9,${10},-,$d/$n.log" >> "$CSV"
	printf '   %-6s %-10s rev %s np %4s r%s: %-8s families %4s compositions %12s cold edges %10s elapsed %8s s records %10s debts %10s\n' \
		"$mode" "$f" "$rev" "$np" "$rep" "$st" "$1" "$2" "$3" "$5" "$7" "$8"
}

localrun() { # file rev np
	local f=$1 rev=$2 np=$3 n d lg
	n=$(basename "$f" .plcr); d=$OUT/local/rev$rev-np$np; mkdir -p "$d"
	env PELCR_REV="$rev" PELCR_COLD_SINK=count make --no-print-directory bench TESTFILE="$f" NPS="$np" LIMIT="$LIMIT" OUTDIR="$d" \
		${MF[@]+"${MF[@]}"} > "$d/$n.bench.out" 2>&1
	lg=$d/bench/$n-np$np.log
	# make bench records "np t0 t1 compositions nodes family status..."; the cold edges are summed over the ranks
	set -- $(awk '/cold graph out of memory: [0-9]+ edges/ { for (i = 1; i <= NF; i++) { if ($i == "edges,") e += $(i - 1); if ($i == "cold" && $(i + 1) == "nodes") c += $(i - 1) } }
		END { print e + 0, c + 0 }' "$lg" 2>/dev/null)
	awk -v f="$f" -v rev="$rev" -v ce="$1" -v cn="$2" -v lg="$lg" '{
		st = $7; for (i = 8; i <= NF; i++) st = st "_" $i; s = (st == "completed") ? "ok" : st
		printf "local,%s,%s,%s,1,%s,%s,%s,%s,%s,%.2f,-,-,-,-,-,-,%s\n", f, rev, $1, s, $6, $4, ce, cn, $3 - $2, lg }' \
		"$d/bench/$n.rec" >> "$CSV"
	tail -1 "$CSV" | awk -F, '{ printf "   %-6s %-10s rev %s np %4s r1: %-8s families %4s compositions %12s cold edges %10s elapsed %8s s\n", $1, $2, $3, $4, $6, $7, $8, $9, $11 }'
}

want() { case " $MODES " in *" $1 "*) return 0;; esac; return 1; }

# ---- the three ways
for rev in $REVS; do
	for np in $NPS; do
		echo "-- PELCR_REV=$rev NP=$np"
		for f in $FILES; do
			want local && localrun "$f" "$rev" "$np"
			for mode in front fsink; do
				want "$mode" || continue
				start_backend "$np" "$rev" || { echo "$mode,$f,$rev,$np,1,nostart,-,-,-,-,-,-,-,-,-,-,-,$SERVE_LOG" >> "$CSV"; continue; }
				frontrun "$mode" "$f" "$rev" "$np" 1 "$OUT/$mode/rev$rev-np$np"
				stop_backend
			done
		done
	done
done

# ---- the end of the terms on one backend, then the read-back on it
nfhash() { grep -a 'normal form:' "$1" | sed 's/^ *normal form: *//' | cksum | awk '{print "nf" $1}'; }
nfref() { nfhash "$OUT/nf-ref/$(basename "$1" .plcr).out"; } # without a backend (bash 3 on the Mac: no arrays)
for f in $RB_FILES; do
	d=$OUT/nf-ref; mkdir -p "$d"; n=$(basename "$f" .plcr)
	run_limited "$RUN_LIMIT" "$d/$n.out" env PELCR_REV="$TERM_REV" make --no-print-directory nf FILE="$f" RUNDIR="$d"
done
for np in $TERM_NPS; do
	echo "-- one backend, NP=$np PELCR_REV=$TERM_REV: $REPEAT rounds of $TERM_FILES with the frontend sink, then the read-back"
	start_backend "$np" "$TERM_REV" || { echo "term,-,$TERM_REV,$np,-,nostart,-,-,-,-,-,-,-,-,-,-,-,$SERVE_LOG" >> "$CSV"; continue; }
	for rep in $(seq 1 "$REPEAT"); do
		for f in $TERM_FILES; do
			frontrun fsink "$f" "$TERM_REV" "$np" "$rep" "$OUT/term-np$np/r$rep"
			sed -i '$ s/^fsink,/term-fsink,/' "$CSV"
		done
		frontrun front dd3.plcr "$TERM_REV" "$np" "$rep" "$OUT/term-np$np/r$rep-front"
		sed -i '$ s/^front,/term-front,/' "$CSV"
		backend_alive || break
	done
	for f in $RB_FILES; do
		d=$OUT/term-np$np/nf; mkdir -p "$d"; n=$(basename "$f" .plcr)
		run_limited "$RUN_LIMIT" "$d/$n.out" make --no-print-directory nf FILE="$f" BACKEND="localhost:$PORT" RUNDIR="$d"; rc=$?
		h=$(nfhash "$d/$n.out"); st=ok
		[ "$rc" = 124 ] && st=timeout
		grep -a -q 'normal form:' "$d/$n.out" || st=noreadback
		[ "$st" = ok ] && [ "$h" != "$(nfref "$f")" ] && st=different
		echo "nf,$f,$TERM_REV,$np,1,$st,-,-,-,-,-,-,-,-,-,-,$h,$d/$n.out" >> "$CSV"
		echo "   nf     $f np $np: $st ($h, without a backend $(nfref "$f"))"
	done
	backend_alive && alive=yes || alive=no
	echo "   backend alive at the end: $alive"
	echo "alive,-,$TERM_REV,$np,-,$alive,-,-,-,-,-,-,-,-,-,-,-,$SERVE_LOG" >> "$CSV"
	stop_backend
done

# ---- summary
{
	echo "PELCR frontend sink: $(head -1 "$OUT/info.txt")"
	sed -n '2,$p' "$OUT/info.txt"
	echo
	echo "local: plain MPI job, the ranks drop their cold edges; front: the cold edges travel to the frontend;"
	echo "fsink: the ranks of the backend drop them (PELCR_FRONTEND_SINK=count).  The families must be the same;"
	echo "with PELCR_REV=0 also the cold edges, and on one rank the compositions too."
	echo
	printf '%-10s %4s %5s  %-7s %-9s %4s %12s %11s %9s %11s %11s %13s\n' file rev np mode status fam compositions "cold edges" elapsed "records" "debt recs" "bytes saved"
	awk -F, 'NR > 1 && ($1 == "local" || $1 == "front" || $1 == "fsink") {
		printf "%-10s %4s %5s  %-7s %-9s %4s %12s %11s %9s %11s %11s %13s\n", $2, $3, $4, $1, $6, $7, $8, $9, $11, $13, $14, $16 }' "$CSV"
	echo
	echo "Checks:"
	awk -F, 'NR > 1 && ($1 == "local" || $1 == "front" || $1 == "fsink") {
		k = $2 "," $3 "," $4
		if (!(k in seen)) { o[++n] = k; seen[k] = 1 }
		if ($6 != "ok") bad[k] = bad[k] " " $1 ":" $6
		if (fam[k] == "") fam[k] = $7; else if ($7 != fam[k]) df[k] = 1
		if ($3 == "0") { if (ce[k] == "") ce[k] = $9; else if ($9 != ce[k]) dc[k] = 1 }
		if ($4 == "1") { if (cp[k] == "") cp[k] = $8; else if ($8 != cp[k]) dp[k] = 1 }
		if ($1 == "fsink") fs[k] = $8; if ($1 == "front") fr[k] = $8
	}
	END { for (i = 1; i <= n; i++) { k = o[i]; split(k, a, ",")
		msg = (k in bad) ? "FAIL" bad[k] : "ok"
		if (k in df) msg = msg ", families differ"
		if (k in dc) msg = msg ", cold edges differ (rev 0)"
		if (k in dp) msg = msg ", compositions differ (one rank)"
		printf "  %-10s rev %s np %4s: %s\n", a[1], a[2], a[3], msg } }' "$CSV"
	awk -F, 'NR > 1 && ($1 == "term-fsink" || $1 == "term-front") {
		k = $4 " " $2; n[k]++; if ($6 != "ok") b[k]++
		if (f[k] == "") f[k] = $7; else if ($7 != f[k]) d[k] = 1 }
	END { for (k in n) printf "  terms on one backend, np file %s: %d runs, %d not ok%s\n", k, n[k], b[k] + 0, (k in d) ? ", families differ" : ", families the same" }' "$CSV" | sort
	awk -F, 'NR > 1 && $1 == "nf" { printf "  read-back through the backend np %s %s: %s\n", $4, $2, $6 }
	         NR > 1 && $1 == "alive" { printf "  backend np %s alive after the terms: %s\n", $4, $6 }' "$CSV"
	[ -f "$OUT/leftover.txt" ] && echo "  ranks of a backend left alive after its stop: $(wc -l < "$OUT/leftover.txt")"
	fails=$(awk -F, 'NR > 1 && $6 != "ok" && $6 != "yes"' "$CSV" | wc -l)
	echo "$(($(wc -l < "$CSV") - 1)) rows, $fails not ok"
} > "$OUT/summary.txt"
cat "$OUT/summary.txt"
echo "results: $OUT"
