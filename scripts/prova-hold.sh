#!/bin/bash
# The control of the execution with ADDREV (2026-12-27): repeated runs of one term in the two ways,
# local (a plain MPI job, PELCR_COLD_SINK=count, make bench) and fsink (a fresh backend for every run,
# PELCR_FRONTEND_SINK=count, make serve and make run), for each configuration of CONFIGS, with every
# counter of the run: ordinary and ADDREV compositions, fires, one-optimizations, failed compositions,
# cold edges, ADDREV sent / forwarded / missed (unary edges known only by a later EOT, rev.c), EOT alone
# or with an edge, the computation time with the same boundaries in the two ways (from the start of the
# distributed computation to the end of the term: "computation time" of a plain run, "elapsed time" of
# a frontend), the wall time of the launcher, the peak memory of the PELCR processes.
#
# A configuration is "label|VAR=value,VAR=value" (no spaces): the variables go to the processes of the run (the
# ranks and the frontend).  One variable at a time against "default|".  PELCR_HOLD is the policy that
# keeps the last edge toward each seminode until its EOT (distribution.c), on by default since 2026-12-30
# (PELCR_HOLD=0 turns it off).
#
# Gate: before the repetitions, one run of GATE_CONFIG in fsink at NP; the battery goes on only if it
# completes with GATE_FAMILIES families, no hot node left, no fault of the protocol, and a computation
# time of at most GATE_MAX seconds.
#
# Usage, from the root of the repository (iulia: Makefile.iulia gives the MPI options):
#   scripts/prova-hold.sh                                        dd6, NP 256, PELCR_HOLD=0 and default, 3 runs
#   CONFIGS="default| onepref2|PELCR_ONEPREF=2 place0|PELCR_PLACE=0 ratio10|PELCR_PLACE_RATIO=10 \
#            cap4|PELCR_REV_CAP=4 aggflush0|PELCR_AGG_FLUSH=0" REPS=5 scripts/prova-hold.sh
#   FILE=dd5.plcr NP=16 REPS=5 scripts/prova-hold.sh
# Variables (default): FILE (dd6.plcr)  NP (256)  REPS (3)  MODES ("local fsink")
#   CONFIGS ("nohold|PELCR_HOLD=0 default|")  GATE_CONFIG (hold|PELCR_HOLD=1)  GATE_MAX (88)
#   GATE_FAMILIES (226 for dd6.plcr)  NOGATE (0)  LIMIT (600 s for a run)  PORT (7470)
#   OUT (OUTPUT/prova-hold/<host>-<date>)  NOBUILD (0)  MPIRUNFLAGS: passed on if set.
# Output: $OUT/results.csv (one row per run), $OUT/summary.txt (median, min, max, spread for each
# configuration and way), the logs under $OUT.  Every command is printed before it runs.

set -u
cd "$(dirname "$0")/.." || exit 2

FILE=${FILE:-dd6.plcr}
NP=${NP:-256}
REPS=${REPS:-3}
MODES=${MODES:-local fsink}
CONFIGS=${CONFIGS:-nohold|PELCR_HOLD=0 default|}
GATE_CONFIG=${GATE_CONFIG:-hold|PELCR_HOLD=1}
GATE_MAX=${GATE_MAX:-88}
case "$FILE" in dd6.plcr) GATE_FAMILIES=${GATE_FAMILIES:-226};; dd5.plcr) GATE_FAMILIES=${GATE_FAMILIES:-134};; *) GATE_FAMILIES=${GATE_FAMILIES:-};; esac
LIMIT=${LIMIT:-600}
PORT=${PORT:-7470}
HOST=$(hostname -s 2>/dev/null || hostname)
OUT=${OUT:-OUTPUT/prova-hold/$HOST-$(date +%Y%m%d-%H%M%S)}
ME=$(id -un)
MF=()
[ -n "${MPIRUNFLAGS:-}" ] && MF=("MPIRUNFLAGS=$MPIRUNFLAGS")
mkdir -p "$OUT"
CSV=$OUT/results.csv
echo "config,mode,file,np,rep,status,families,compositions,addrev,fires,one_opt,failed,cold_edges,rev_sent,rev_fwd,rev_missed,rev_toolong,eot_alone,eot_with,comp_time_s,wall_s,peak_gb,hot_left,remote_per_comp,balance,queue_mean,idle_pct,busy_s,notices_per_rank,rank0_poll_s,work_end_s,recv_s,send_s,work_iters,env,log" > "$CSV"
dirty=$(git status --porcelain -- '*.c' 'h/*.h' parser.y les.fl 'Makefile*' 2>/dev/null | awk '{printf " %s", $2}')
{
	echo "$HOST, $(date '+%Y-%m-%d %H:%M'), HEAD $(git rev-parse --short HEAD 2>/dev/null)${dirty:+, sources changed:$dirty}"
	echo "FILE=$FILE NP=$NP REPS=$REPS MODES=$MODES"
	echo "CONFIGS=$CONFIGS"
	echo "GATE_CONFIG=$GATE_CONFIG GATE_MAX=$GATE_MAX GATE_FAMILIES=$GATE_FAMILIES LIMIT=$LIMIT MPIRUNFLAGS=${MPIRUNFLAGS:-(Makefile)}"
	echo "PELCR_ variables in the environment: $(env | grep '^PELCR_' | tr '\n' ' ')"
} > "$OUT/info.txt"
cat "$OUT/info.txt"

cmd() { printf '[PELCR CMD]'; printf ' %q' "$@"; printf '\n'; }

if [ "${NOBUILD:-0}" = 0 ]; then
	cmd make --no-print-directory gcombustion
	make --no-print-directory gcombustion > "$OUT/build.log" 2>&1 || { echo "build failed: $OUT/build.log"; exit 1; }
fi

kill_tree() {
	local c
	for c in $(pgrep -P "$1" 2>/dev/null); do kill_tree "$c"; done
	kill -TERM "$1" 2>/dev/null
}
rss_kb() { ps -U "$ME" -o rss= -o comm= | awk '/combustion/ {s += $1} END {print s + 0}'; }

SERVE_PID=
start_backend() { # dir envs...
	local d=$1 t=0
	shift
	cmd env PELCR_REV=1 "$@" make --no-print-directory serve NP="$NP" PORT="$PORT" ${MF[@]+"${MF[@]}"}
	env PELCR_REV=1 "$@" make --no-print-directory serve NP="$NP" PORT="$PORT" ${MF[@]+"${MF[@]}"} > "$d/serve.log" 2>&1 &
	SERVE_PID=$!
	while ! grep -a -q 'waiting for frontends' "$d/serve.log"; do
		if ! kill -0 "$SERVE_PID" 2>/dev/null || [ "$t" -ge 1500 ]; then echo "the backend did not start: $d/serve.log"; return 1; fi
		sleep 0.2; t=$((t + 1))
	done
}
stop_backend() {
	[ -n "$SERVE_PID" ] || return 0
	kill_tree "$SERVE_PID"; sleep 1; kill_tree "$SERVE_PID"; wait "$SERVE_PID" 2>/dev/null; SERVE_PID=
	if pgrep -f -- "-serve $PORT" > /dev/null 2>&1; then
		echo "   ranks of the backend still alive after its stop: killed" | tee -a "$OUT/leftover.txt"
		pkill -f -- "-serve $PORT"; sleep 1; pkill -9 -f -- "-serve $PORT"
	fi
}
trap 'stop_backend; exit 130' INT TERM

n=$(basename "$FILE" .plcr)

# one run: config mode rep -> a row of results.csv, and the row printed
run_one() {
	local cfg=$1 mode=$2 rep=$3 label envs d t0 t1 peak rss pid row st
	label=${cfg%%|*}; envs=${cfg#*|}
	d=$OUT/$label-$mode-r$rep; mkdir -p "$d"
	# shellcheck disable=SC2086
	set -- ${envs//,/ }
	if [ "$mode" = local ]; then
		cmd env PELCR_REV=1 PELCR_COLD_SINK=count "$@" make --no-print-directory bench TESTFILE="$FILE" NPS="$NP" LIMIT="$LIMIT" OUTDIR="$d" ${MF[@]+"${MF[@]}"}
		env PELCR_REV=1 PELCR_COLD_SINK=count "$@" make --no-print-directory bench TESTFILE="$FILE" NPS="$NP" LIMIT="$LIMIT" OUTDIR="$d" \
			${MF[@]+"${MF[@]}"} > "$d/bench.out" 2>&1
		row=$(awk -v rec="$d/bench/$n.rec" -v txt="$d/bench-$n.txt" -v np="$NP" '
			/ edge compositions +:/ { c += $NF } / ADDREV compositions +:/ { a += $NF } / fires +:/ { f += $NF }
			/ trivial +:/ { split($0, x, ":"); split(x[2], y, " "); o += y[1] }
			/ ADDREV +: .* sent/ { split($0, x, ":"); k = split(x[2], y, ","); for (i = 1; i <= k; i++) { split(y[i], z, " ");
				if (y[i] ~ / sent/) rs += z[1]; if (y[i] ~ /forwarded/) rf += z[1]; if (y[i] ~ /not done/) rt += z[1]; if (y[i] ~ /missed/) rm += z[1] } }
			/ EOT +: .* alone/ { split($0, x, ":"); split(x[2], y, " "); ea += y[1]; eb += y[3] }
			/cold graph out of memory: [0-9]+ edges/ { for (i = 1; i <= NF; i++) if ($i == "edges,") ce += $(i - 1) }
			/ computation time +:/ { split($0, x, ":"); split(x[2], y, " "); if (y[1] + 0 > ct) ct = y[1] + 0 }
			END { getline r < rec; split(r, q, " "); st = (q[7] == "completed") ? "ok" : q[7]; if (q[8] != "") st = st "_" q[8]
			      pk = "-"; while ((getline line < txt) > 0) { split(line, w, " "); if (w[1] == np && w[2] != "status") pk = (w[2] == "completed") ? w[4] : w[5] }
			      printf "%s,%s,%d,%d,%d,%d,-,%d,%d,%d,%d,%d,%d,%d,%.3f,%.1f,%s,-", st, q[6], c, a, f, o, ce, rs, rf, rm, rt, ea, eb, ct, q[3] - q[2], pk }' \
			"$d/bench/$n-np$NP.log")
		# per rank: remote records per composition, max/mean compositions, mean queue, idle time; busy time
		# (computation minus idle, mean over the ranks), termination notices sent per rank, rank 0 polling them;
		# the end of the work (the last rank drained after work), receiving and sending, iterations with actions
		# (means over the ranks)
		row="$row,$(awk '/ edge compositions +:/ { c[n++] = $NF; t += $NF }
			/ messages to others +:/ { split($0, x, ":"); split(x[2], y, " "); r += y[1] }
			/ queue of actions +:/ { split($0, x, ":"); split(x[2], y, " "); q += y[1]; nq++ }
			/ computation time +:/ { split($0, x, ":"); split(x[2], y, " "); ctot += y[1] }
			/ idle time +:/ { split($0, x, "("); split(x[3], y, " "); i += y[1]; ni++; split($0, x, ":"); split(x[2], y, " "); itot += y[1] }
			/ termination notices +:/ { split($0, x, ":"); split(x[2], y, " "); ns += y[1]; nn++
				if ($0 ~ /^\(0\)/) { k = split(x[2], y, ","); for (j = 1; j <= k; j++) if (y[j] ~ /polling/) { split(y[j], z, " "); p0 = z[1] } } }
			/ work end +:/ { split($0, x, ":"); split(x[2], y, " "); if (y[1] + 0 > we) we = y[1] + 0 }
			/ loop iterations +:/ { split($0, x, ":"); k = split(x[2], y, ","); split(y[2], z, " "); wi += z[1]; nl++
				split(y[2], z, ";"); split(z[2], u, " "); rv += u[1]; split(y[3], u, " "); sd += u[1] }
			END { m = 0; for (k = 0; k < n; k++) if (c[k] > m) m = c[k]
			      printf "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s", t ? sprintf("%.3f", r / t) : "", (t && n) ? sprintf("%.2f", m * n / t) : "",
			             nq ? sprintf("%.1f", q / nq) : "", ni ? sprintf("%.1f", i / ni) : "",
			             ni ? sprintf("%.1f", (ctot - itot) / ni) : "", nn ? sprintf("%.0f", ns / nn) : "", p0,
			             nl ? sprintf("%.3f", we) : "", nl ? sprintf("%.2f", rv / nl) : "", nl ? sprintf("%.2f", sd / nl) : "",
			             nl ? sprintf("%.0f", wi / nl) : "" }' "$d/bench/$n-np$NP.log")"
		echo "$label,$mode,$FILE,$NP,$rep,$row,\"${envs//,/ }\",$d/bench/$n-np$NP.log" >> "$CSV"
	else
		start_backend "$d" "$@" || { echo "$label,$mode,$FILE,$NP,$rep,nostart,,,,,,,,,,,,,,,,,,,,,,,,,,,,,\"${envs//,/ }\",$d/serve.log" >> "$CSV"; stop_backend; return; }
		cmd env PELCR_REV=1 PELCR_FRONTEND_SINK=count "$@" make --no-print-directory run FILE="$FILE" BACKEND="localhost:$PORT" RUNDIR="$d"
		t0=$(date +%s.%N); peak=0
		env PELCR_REV=1 PELCR_FRONTEND_SINK=count "$@" make --no-print-directory run FILE="$FILE" BACKEND="localhost:$PORT" RUNDIR="$d" > "$d/run.out" 2>&1 &
		pid=$!
		while kill -0 "$pid" 2>/dev/null; do
			rss=$(rss_kb); [ "$rss" -gt "$peak" ] && peak=$rss
			if awk -v a="$t0" -v b="$(date +%s.%N)" -v l="$LIMIT" 'BEGIN { exit !(b - a > l) }'; then kill_tree "$pid"; echo timeout > "$d/timeout"; fi
			sleep 1
		done
		wait "$pid" 2>/dev/null; t1=$(date +%s.%N)
		row=$(awk -v wall="$(awk -v a="$t0" -v b="$t1" 'BEGIN { printf "%.1f", b - a }')" -v pk="$(awk -v p="$peak" 'BEGIN { printf "%.2f", p / 1048576 }')" '
			/edge compositions +:/ { split($0, x, ":"); split(x[2], y, " "); c = y[1] }
			/ADDREV compositions +:/ { split($0, x, ":"); split(x[2], y, " "); a = y[1] }
			/ fires +:/ { split($0, x, ":"); split(x[2], y, " "); f = y[1] }
			/ trivial +:/ { split($0, x, ":"); split(x[2], y, " "); o = y[1] }
			/family reductions +:/ { split($0, x, ":"); split(x[2], y, " "); fam = y[1] }
			/hot nodes left +:/ { split($0, x, ":"); split(x[2], y, " "); h = y[1]; seen = 1 }
			/elapsed time +:/ { split($0, x, ":"); split(x[2], y, " "); e = y[1] }
			/breakdown/ { for (i = 1; i <= NF; i++) if ($i == "failed") fl = $(i + 1) }
			/ADDREV of the term/ { split($0, x, ":"); k = split(x[2], y, ","); for (i = 1; i <= k; i++) { split(y[i], z, " ");
				if (y[i] ~ / sent/) rs = z[1]; if (y[i] ~ /forwarded/) rf = z[1]; if (y[i] ~ /missed/) rm = z[1]; if (y[i] ~ /too/) rt = z[1] }
				if (match($0, /EOT [0-9]+ alone, [0-9]+ with/)) { split(substr($0, RSTART, RLENGTH), z, " "); ea = z[2]; eb = z[4] } }
			/cold graph out of memory: [0-9]+ edges/ { for (i = 1; i <= NF; i++) if ($i == "edges,") ce = $(i - 1) }
			END { st = (seen && h + 0 == 0) ? "ok" : (seen ? "hot-left" : "noend")
			      printf "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s", st, fam, c, a, f, o, fl, ce, rs, rf, rm, rt, ea, eb, e, wall, pk, h }' "$d/$n.log")
		[ -f "$d/timeout" ] && row="timeout-$row"
		grep -a -q -E 'after the end of the term|still in the batch|ERROR|Segmentation' "$d/$n.log" "$d/serve.log" && row="FAULT-$row"
		# the useful time of the term (the backend: its first actions to the last useful step) in work_end_s, the busy
		# time per rank (mean) in busy_s
		ut=$(awk '/useful time +:/ { split($0, x, ":"); split(x[2], y, " "); u = y[1]; if (match($0, /rank [0-9.]+ s on average/)) {
			split(substr($0, RSTART, RLENGTH), z, " "); b = z[2] } } END { printf "%s,%s", b, u }' "$d/$n.log")
		echo "$label,$mode,$FILE,$NP,$rep,$row,,,,,${ut%%,*},,,${ut#*,},,,,\"${envs//,/ }\",$d/$n.log" >> "$CSV"
		stop_backend
	fi
	tail -1 "$CSV" | awk -F, '{ printf "   %-10s %-5s r%-2s %-10s families %4s compositions %12s ADDREV %11s missed %10s cold %11s time %8s s wall %7s s peak %7s GB\n", $1, $2, $5, $6, $7, $8, $9, $16, $13, $20, $21, $22 }'
}

# ---- the gate
if [ "${NOGATE:-0}" = 0 ] && [[ " $MODES " == *" fsink "* ]]; then
	echo "-- gate: $GATE_CONFIG, fsink, $FILE at NP=$NP (families $GATE_FAMILIES, at most $GATE_MAX s)"
	run_one "$GATE_CONFIG" fsink gate
	g=$(tail -1 "$CSV")
	gst=$(echo "$g" | cut -d, -f6); gfam=$(echo "$g" | cut -d, -f7); gt=$(echo "$g" | cut -d, -f20)
	if [ "$gst" != ok ] || { [ -n "$GATE_FAMILIES" ] && [ "$gfam" != "$GATE_FAMILIES" ]; } || \
	   ! awk -v t="$gt" -v m="$GATE_MAX" 'BEGIN { exit !(t != "" && t + 0 <= m) }'; then
		echo "gate failed (status $gst, families $gfam, time $gt s): the repetitions are not started" | tee "$OUT/gate-failed.txt"
		exit 3
	fi
	echo "   gate passed"
fi

# ---- the repetitions: the configurations one after the other, the ways alternated
for rep in $(seq 1 "$REPS"); do
	for cfg in $CONFIGS; do
		for mode in $MODES; do
			run_one "$cfg" "$mode" "$rep"
		done
	done
done

# ---- summary: median, min, max and spread of each configuration and way (the gate run is left out)
{
	echo "PELCR control of the execution: $(head -1 "$OUT/info.txt")"
	sed -n '2,$p' "$OUT/info.txt"
	echo
	echo "time: computation time with the same boundaries (plain run: start to end of the distributed computation,"
	echo "the slowest process; frontend: the term); wall: the launcher; spread: (max - min) / median."
	med() { cut -d, -f"$1" "$OUT/.sel" | grep -E '^[0-9.]+$' | sort -n | awk '{ v[NR] = $1 } END { if (NR == 0) { print "-"; exit } printf "%.15g\n", (NR % 2) ? v[(NR + 1) / 2] : (v[NR / 2] + v[NR / 2 + 1]) / 2 }'; }
	mn() { cut -d, -f"$1" "$OUT/.sel" | grep -E '^[0-9.]+$' | sort -n | head -1; }
	mx() { cut -d, -f"$1" "$OUT/.sel" | grep -E '^[0-9.]+$' | sort -n | tail -1; }
	printf '%-10s %-5s %4s %4s %6s %13s %13s %13s %7s %12s %10s %8s %8s %8s %8s\n' config way runs ok fam "comp median" "comp min" "comp max" spread "ADDREV med" "missed med" "time med" "time min" "time max" "peak GB"
	for cfg in $CONFIGS; do
		label=${cfg%%|*}
		for mode in $MODES; do
			awk -F, -v l="$label" -v m="$mode" '$1 == l && $2 == m && $5 != "gate"' "$CSV" > "$OUT/.sel"
			[ -s "$OUT/.sel" ] || continue
			runs=$(wc -l < "$OUT/.sel"); ok=$(awk -F, '$6 == "ok"' "$OUT/.sel" | wc -l)
			fam=$(cut -d, -f7 "$OUT/.sel" | sort -u | tr '\n' '/' | sed 's#/$##')
			cm=$(med 8); spread=$(awk -v a="$(mn 8)" -v b="$(mx 8)" -v c="$cm" 'BEGIN { if (c > 0) printf "%.1f%%", 100 * (b - a) / c; else print "-" }')
			printf '%-10s %-5s %4s %4s %6s %13s %13s %13s %7s %12s %10s %8s %8s %8s %8s\n' "$label" "$mode" "$runs" "$ok" "$fam" \
				"$cm" "$(mn 8)" "$(mx 8)" "$spread" "$(med 9)" "$(med 16)" "$(med 20)" "$(mn 20)" "$(mx 20)" "$(mx 22)"
		done
	done
	echo
	echo "plain runs, per rank (medians): remote records per composition, the most loaded rank over the mean"
	echo "(compositions), the queue of actions seen by the processed actions, idle time in % of the computation,"
	echo "busy time (computation minus idle, mean over the ranks), termination notices sent per rank, rank 0 polling them,"
	echo "end of the work (the last rank drained after work), seconds receiving and sending and iterations with actions"
	echo "(means over the ranks)."
	printf '%-10s %4s %10s %8s %8s %8s %9s %10s %10s %9s %9s %8s %11s\n' config runs "remote" "max/mean" "queue" "idle %" "busy s" \
		"notices" "rank0 s" "work end" "recv s" "send s" "iterations"
	for cfg in $CONFIGS; do
		label=${cfg%%|*}
		awk -F, -v l="$label" '$1 == l && $2 == "local" && $5 != "gate"' "$CSV" > "$OUT/.sel"
		[ -s "$OUT/.sel" ] || continue
		printf '%-10s %4s %10s %8s %8s %8s %9s %10s %10s %9s %9s %8s %11s\n' "$label" "$(wc -l < "$OUT/.sel")" "$(med 24)" "$(med 25)" \
			"$(med 26)" "$(med 27)" "$(med 28)" "$(med 29)" "$(med 30)" "$(med 31)" "$(med 32)" "$(med 33)" "$(med 34)"
	done
	echo
	echo "backend (fsink), medians: the useful time of the term (from its first actions in the backend to the last useful"
	echo "step of any rank), the term in the frontend, the busy time per rank (mean)."
	printf '%-10s %4s %12s %10s %9s\n' config runs "useful s" "term s" "busy s"
	for cfg in $CONFIGS; do
		label=${cfg%%|*}
		awk -F, -v l="$label" '$1 == l && $2 == "fsink" && $5 != "gate"' "$CSV" > "$OUT/.sel"
		[ -s "$OUT/.sel" ] || continue
		printf '%-10s %4s %12s %10s %9s\n' "$label" "$(wc -l < "$OUT/.sel")" "$(med 31)" "$(med 20)" "$(med 28)"
	done
	# PELCR_LATENCY=1: where the time of a message goes (the first fsink run of each configuration)
	for cfg in $CONFIGS; do
		label=${cfg%%|*}
		l=$(awk -F, -v l="$label" '$1 == l && $2 == "fsink" && $5 != "gate" { print $NF; exit }' "$CSV")
		[ -n "$l" ] && [ -f "$l" ] && grep -q 'backend latency' "$l" || continue
		echo "$label:"
		grep 'backend latency' "$l" | sed 's/^([0-9]*) backend /  /'
	done
	rm -f "$OUT/.sel"
	echo
	echo "Checks: families the same in every run; fsink: no hot node left, no fault of the protocol; the failed"
	echo "compositions of fsink (the products that are 0) the same in every run of a term."
	awk -F, 'NR > 1 { f[$7]++; if ($6 != "ok") bad++ ; if ($2 == "fsink" && $12 != "") fl[$12]++ }
		END { printf "  families:"; for (k in f) printf " %s (%d runs)", k, f[k]; printf "\n  runs not ok: %d\n", bad + 0
		      printf "  failed compositions in fsink:"; for (k in fl) printf " %s (%d runs)", k, fl[k]; printf "\n" }' "$CSV"
	[ -f "$OUT/leftover.txt" ] && echo "  ranks of a backend left alive after its stop: $(wc -l < "$OUT/leftover.txt")"
} > "$OUT/summary.txt"
cat "$OUT/summary.txt"
echo "results: $OUT"
