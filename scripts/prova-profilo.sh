#!/bin/bash
# Where the time of an action goes in a backend (2026-12-30): perf attached to some ranks of a backend while it
# computes a term, and to the single rank of a backend with NP=1.  At 127 ranks an action costs about 4.4 times
# what it costs at one rank, with only 44 % more instructions (callgrind at 4 ranks in the cloud): the profile and
# the counters of the processor say whether the rest is memory, MPI or waiting.  Every command is printed.
#
#   scripts/prova-profilo.sh                                  # dd7.plcr, NP 127 and 1
#   FILE=dd6.plcr NPS="64 1" RANKS="1 32" scripts/prova-profilo.sh
#
#   FILE      the term (dd7.plcr)
#   NPS       the sizes of the backend ("127 1")
#   CONFIG    the PELCR variables, comma separated (PELCR_HOLD=1,PELCR_SERVE_SPIN=0: with the pause of the loop, a rank with nothing
#             to do sleeps and perf sees only its work and its polling; with PELCR_SERVE_SLEEP=0 it would see
#             mostly the empty loop, since at 127 ranks a rank works about 8 % of the time)
#   RANKS     the ranks followed when NP > 1 ("1 63 126"; rank 0 is the gateway); with NP=1 rank 0
#   DELAY     seconds after the start of the term before perf attaches (20); DURATION seconds of perf (30)
#   PORT      (7480); MPIRUNFLAGS as for prova-hold.sh; OUT (OUTPUT/prova-profilo-<date>)
#
# For each NP and followed rank: perf stat (cycles, instructions, cache and TLB misses, in user space), perf record
# with the call graph, perf report as text; the useful time and the compositions of the term from the frontend.
# perf needs /proc/sys/kernel/perf_event_paranoid at 2 or less to follow the processes of the same user.
set -u
cd "$(dirname "$0")/.."
FILE=${FILE:-dd7.plcr}
NPS=${NPS:-127 1}
CONFIG=${CONFIG:-PELCR_HOLD=1,PELCR_SERVE_SPIN=0}
RANKS=${RANKS:-1 63 126}
DELAY=${DELAY:-20}
DURATION=${DURATION:-30}
PORT=${PORT:-7480}
OUT=${OUT:-OUTPUT/prova-profilo-$(date +%Y%m%d-%H%M%S)}
PERF=${PERF:-perf}
MF=()
[ -n "${MPIRUNFLAGS:-}" ] && MF=("MPIRUNFLAGS=$MPIRUNFLAGS")
ENVS=(${CONFIG//,/ })
n=$(basename "$FILE" .plcr)
cmd() { printf '+ %s\n' "$*"; }

command -v "$PERF" > /dev/null || { echo "perf is not installed here"; exit 1; }
mkdir -p "$OUT"
{
	echo "$(hostname), $(date '+%Y-%m-%d %H:%M'), HEAD $(git rev-parse --short HEAD 2>/dev/null)"
	echo "FILE=$FILE NPS=$NPS CONFIG=$CONFIG RANKS=$RANKS DELAY=$DELAY DURATION=$DURATION MPIRUNFLAGS=${MPIRUNFLAGS:-(Makefile)}"
	echo "perf: $($PERF --version 2>&1), perf_event_paranoid $(cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null)"
} | tee "$OUT/info.txt"

cmd make --no-print-directory gcombustion
make --no-print-directory gcombustion > "$OUT/build.log" 2>&1 || { echo "build failed: $OUT/build.log"; exit 1; }

SERVE_PID=
stop_backend() {
	[ -n "$SERVE_PID" ] && { kill "$SERVE_PID" 2>/dev/null; sleep 1; wait "$SERVE_PID" 2>/dev/null; SERVE_PID=; }
	pkill -f -- "-serve $PORT" 2>/dev/null; sleep 1; pkill -9 -f -- "-serve $PORT" 2>/dev/null
}
trap 'stop_backend; exit 130' INT TERM

rank_of() { tr '\0' '\n' < "/proc/$1/environ" 2>/dev/null | sed -n 's/^OMPI_COMM_WORLD_RANK=//p'; }

for np in $NPS; do
	d=$OUT/np$np
	mkdir -p "$d"
	cmd env PELCR_REV=1 "${ENVS[@]}" make --no-print-directory serve NP="$np" PORT="$PORT" ${MF[@]+"${MF[@]}"}
	env PELCR_REV=1 "${ENVS[@]}" make --no-print-directory serve NP="$np" PORT="$PORT" ${MF[@]+"${MF[@]}"} > "$d/serve.log" 2>&1 &
	SERVE_PID=$!
	t=0
	while ! grep -a -q 'waiting for frontends' "$d/serve.log"; do
		if ! kill -0 "$SERVE_PID" 2>/dev/null || [ "$t" -ge 1500 ]; then echo "the backend did not start: $d/serve.log"; stop_backend; continue 2; fi
		sleep 0.2; t=$((t + 1))
	done
	cmd env PELCR_REV=1 PELCR_FRONTEND_SINK=count "${ENVS[@]}" make --no-print-directory run FILE="$FILE" BACKEND="localhost:$PORT" RUNDIR="$d"
	env PELCR_REV=1 PELCR_FRONTEND_SINK=count "${ENVS[@]}" make --no-print-directory run FILE="$FILE" BACKEND="localhost:$PORT" RUNDIR="$d" > "$d/run.out" 2>&1 &
	run_pid=$!
	sleep "$DELAY"
	want=$RANKS
	[ "$np" -eq 1 ] && want=0
	perfs=()
	for p in $(pgrep -f -- "-serve $PORT"); do
		r=$(rank_of "$p")
		[ -n "$r" ] || continue
		case " $want " in *" $r "*) ;; *) continue ;; esac
		cmd "$PERF" stat -e cycles:u,instructions:u,cache-references:u,cache-misses:u,LLC-load-misses:u,dTLB-load-misses:u -p "$p" -o "$d/stat-r$r.txt" -- sleep "$DURATION"
		"$PERF" stat -e cycles:u,instructions:u,cache-references:u,cache-misses:u,LLC-load-misses:u,dTLB-load-misses:u -p "$p" -o "$d/stat-r$r.txt" -- sleep "$DURATION" > /dev/null 2>&1 &
		perfs+=($!)
		cmd "$PERF" record -g -F 499 -e cycles:u -p "$p" -o "$d/perf-r$r.data" -- sleep "$DURATION"
		"$PERF" record -g -F 499 -e cycles:u -p "$p" -o "$d/perf-r$r.data" -- sleep "$DURATION" > "$d/record-r$r.log" 2>&1 &
		perfs+=($!)
	done
	[ ${#perfs[@]} -gt 0 ] || echo "no rank found to follow (np $np): is the term still running after $DELAY s?"
	for p in ${perfs[@]+"${perfs[@]}"}; do wait "$p"; done
	wait "$run_pid" 2>/dev/null
	stop_backend
	for f in "$d"/perf-r*.data; do
		[ -f "$f" ] || continue
		r=${f##*/perf-r}; r=${r%.data}
		"$PERF" report -i "$f" --stdio --no-children --percent-limit 0.5 > "$d/report-r$r.txt" 2> /dev/null
		"$PERF" report -i "$f" --stdio --no-children --sort dso --percent-limit 0.5 > "$d/report-dso-r$r.txt" 2> /dev/null
	done
done

# summary: the term, and per followed rank the counters of the processor and the heaviest functions
{
	echo "term (frontend): useful time and compositions"
	for np in $NPS; do
		l=$OUT/np$np/$n.log
		[ -f "$l" ] || continue
		printf 'NP %4s  %s  %s\n' "$np" "$(grep -m1 'useful time' "$l" | sed 's/^([0-9]*) *//')" \
			"$(grep -m1 'edge compositions' "$l" | sed 's/^([0-9]*) *//')"
	done
	echo
	echo "per rank followed: instructions per cycle, cache misses per 1000 instructions, LLC and dTLB misses per 1000"
	for f in "$OUT"/np*/stat-r*.txt; do
		[ -f "$f" ] || continue
		awk -v name="${f#$OUT/}" '
			{ gsub(/,/, "", $1) }
			$2 ~ /^cycles/ { c = $1 } $2 ~ /^instructions/ { i = $1 } $2 ~ /^cache-misses/ { m = $1 }
			$2 ~ /^LLC-load-misses/ { l = $1 } $2 ~ /^dTLB-load-misses/ { t = $1 }
			END { if (c && i) printf "%-24s IPC %.2f  cache %.1f  LLC %s  dTLB %s\n", name, i / c, 1000 * m / i,
			      (l ~ /^[0-9]+$/) ? sprintf("%.1f", 1000 * l / i) : "-", (t ~ /^[0-9]+$/) ? sprintf("%.1f", 1000 * t / i) : "-" }' "$f"
	done
	for f in "$OUT"/np*/report-r*.txt; do
		[ -f "$f" ] || continue
		echo
		echo "${f#$OUT/}: the heaviest functions (self)"
		grep -E '^ +[0-9]+\.[0-9]+%' "$f" | head -25
	done
} | tee "$OUT/summary.txt"
echo "results: $OUT"
