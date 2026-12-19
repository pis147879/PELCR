#!/bin/bash
# The tests of PELCR in three classes; every run goes through a target of the Makefile.
#
#   A  readable result.  Pure terms and terms with choices: a backend (make serve NP=k) and the
#      frontend that reads back the normal form (make nf FILE=... BACKEND=..., make test-nd
#      BACKEND=...): the normal form must be the same for every NP and PELCR_REV.  Terms with
#      constants (the frontend does not take them yet): plain runs (make run FILE=... NP=k), the
#      Result line must be the same.  Stress: a short term with constants repeated many times on
#      several ranks (the race fixed by addrev-order.patch: segfault in RevArrive).
#   B  only the shared graph: make run FILE=... BACKEND=...: the frontend receives the whole final
#      graph (JSON and GML); the families must be the same for every NP and PELCR_REV.  B and C-front run
#      first on each backend, A-front after them (the garbage of its terms stays in the backend).
#   C  SINK, only counts.  C-front: the frontend counts the cold edges and drops them
#      (PELCR_COLD_SINK=count in the frontend: the edges still travel to it).  C-local: a plain MPI
#      job where every rank counts and drops its own cold edges (PELCR_COLD_SINK=count make bench).
#      A frontend that makes the ranks of the backend drop their cold edges locally does not exist
#      yet (agents/ROADMAP.md).
#
# Usage, from the root of the repository (build first, or let the script do it: NOBUILD=1 skips):
#   scripts/test_classes.sh                              small: NP 1 2 4, PELCR_REV 0 and 1
#   scripts/test_classes.sh compare OUT_REF OUT_NEW      compare two runs (e.g. 0882246 and the patch)
#   scripts/test_classes.sh summary OUT                  summary of a run again
# iulia (MPIRUNFLAGS and NDPELCR_PYTHON exported, see agents/ROADMAP.md "Test in tre classi"):
#   NPS="1 2 4 8 16 32 64 128" STRESS_NPS="4 8 16 32 64 128" OUT=OUTPUT/test-classes/iulia-patch scripts/test_classes.sh
#   CLASSES=C NPS="32 64 128" REVS=1 REPS=1 C_FRONT_FILES=dd5.plcr C_FILES=dd5.plcr C_NPS="16 32 64 128" LIMIT=10800 \
#     OUT=OUTPUT/test-classes/iulia-patch-dd5 scripts/test_classes.sh
#   CLASSES=C REVS=1 C_FRONT_FILES= C_FILES=dd6.plcr C_NPS=128 LIMIT=14400 OUT=OUTPUT/test-classes/iulia-patch-dd6 scripts/test_classes.sh
# Variables (default):
#   CLASSES ("A B C")  NPS ("1 2 4")  REVS ("0 1")  REPS (3: repetitions of B and C-front)
#   CLASSES may also name parts: A-front A-const A-stress B C-front C-local
#   NDRANDOM (20)  A_FILES  K_FILES (Result)  KG_FILES (constants, structured result: families only)
#   K_NPS ("1": the terms with constants run on one rank)
#   STRESS_FILES ("dd2succ.plcr")  STRESS_NPS ("4 8")  STRESS_REPS (30)  B_FILES ("dd3.plcr dd4.plcr")
#   C_FRONT_FILES ("dd4.plcr")  C_FILES ("dd4.plcr")  C_REVS ($REVS)  C_NPS ($NPS)  LIMIT (3600, make bench)
#   An empty list skips its tests (e.g. C_FRONT_FILES="").
#   RUN_LIMIT (900 s for each frontend or plain run)  PORT (7170)  OUT (OUTPUT/test-classes/<host>-<date>)
#   MPIRUNFLAGS, PELCR_REV_CAP, NDPELCR_PYTHON: passed on.  KEEPGRAPHS=1 keeps every JSON/GML of B.
# Output: $OUT/results.csv (one line per run), $OUT/summary.txt, the logs under $OUT.
# "hot nodes left" is a counter of the whole backend: the hot garbage of the earlier terms stays there (known
# limit, agents/ROADMAP.md), so it is reported (column hot of the summary) and is not a failure.

set -u
cd "$(dirname "$0")/.." || exit 2

summary() {
	local out=$1
	{
	printf 'PELCR tests in classes: %s\n' "$(head -1 "$out/info.txt" 2>/dev/null)"
	sed -n '2,$p' "$out/info.txt" 2>/dev/null
	echo
	echo "Correctness: for every test, families and results must be the same for every NP and PELCR_REV."
	echo "hot: the most hot nodes left in the backend after the term (garbage of the earlier terms included)."
	echo "A/nf: only the normal form decides; its families are shown but can differ (the garbage of a term with"
	echo "cancellation goes on in the backend after the end of the term and enters the counters of the next ones)."
	awk -F, 'NR > 1 {
		k = $1 "," $2 "," $3; if (!(k in n)) o[++m] = k; n[k]++
		if ($7 != "ok") { bad[k]++; why[k] = why[k] " " $7 "(rev" $4 ",np" $5 ")" }
		if ($8 != "-" && $8 != "") if (!((k, $8) in fs)) { fs[k, $8] = 1; f[k] = f[k] " " $8; if ($2 != "nf") nf[k]++ }
		if ($12 != "-" && $12 != "") if (!((k, $12) in rs)) { rs[k, $12] = 1; r[k] = r[k] " " $12; nr[k]++ }
		if ($11 ~ /^[0-9]+$/) { if (!(k in hot) || $11 + 0 > hot[k] + 0) hot[k] = $11 + 0 }
	}
	END {
		printf "%-7s %-9s %-26s %5s %4s %4s %-11s %s\n", "verdict", "class", "file", "runs", "bad", "hot", "families", "results"
		for (i = 1; i <= m; i++) { k = o[i]; split(k, a, ",")
			v = (bad[k] || nf[k] > 1 || nr[k] > 1) ? "FAIL" : "PASS"; if (v == "FAIL") fails++
			res = r[k]; if (length(res) > 60) res = substr(res, 1, 57) "..."
			printf "%-7s %-9s %-26s %5d %4d %4s %-11s %s\n", v, a[1] "/" a[2], a[3], n[k], bad[k] + 0, (k in hot) ? hot[k] : "-", f[k], res
			if (bad[k]) printf "        not ok:%s\n", substr(why[k], 1, 300) }
		printf "\n%d tests, %d FAIL\n", m, fails + 0 }' "$out/results.csv"
	echo
	echo "Work (completed runs): compositions and final nodes (front-sink: cold edges counted), mean [min..max], elapsed s (mean)."
	awk -F, 'NR > 1 && $7 == "ok" && $9 != "-" && ($1 == "B" || $1 == "C" || $2 == "stress") {
		k = $1 "/" $2 "," $3 "," $4 "," $5; if (!(k in n)) o[++m] = k; n[k]++
		c[k] += $9; if (!(k in lo) || $9 < lo[k]) lo[k] = $9; if ($9 > hi[k]) hi[k] = $9
		if ($10 != "-") { nd[k] += $10; nn[k]++ }; e[k] += $13; ar[k] += $14; op[k] += $15 }
	END { printf "%-12s %-14s %4s %4s %4s %32s %12s %9s %12s %12s\n", "class", "file", "rev", "np", "runs", "compositions", "final nodes", "elapsed", "ADDREV", "one-opt"
		for (i = 1; i <= m; i++) { k = o[i]; split(k, a, ",")
			printf "%-12s %-14s %4s %4s %4d %12d [%d..%d] %12s %9.2f %12d %12d\n", a[1], a[2], a[3], a[4], n[k], c[k] / n[k], lo[k], hi[k],
				nn[k] ? sprintf("%d", nd[k] / nn[k]) : "-", e[k] / n[k], ar[k] / n[k], op[k] / n[k] } }' "$out/results.csv"
	} > "$out/summary.txt"
	cat "$out/summary.txt"
}

compare() {
	local ref=$1 new=$2
	echo "reference: $ref ($(head -1 "$ref/info.txt"))"
	echo "new:       $new ($(head -1 "$new/info.txt"))"
	awk -F, 'FNR == 1 { file++; next }
	{ k = $1 "," $2 "," $3; t = (file == 1) ? "r" : "n"; if (!(k in seen)) o[++m] = k; seen[k] = 1
	  n[t, k]++; if ($7 != "ok") bad[t, k]++
	  if ($8 != "-") if (!((t, k, $8) in fs)) { fs[t, k, $8] = 1; f[t, k] = f[t, k] " " $8 }
	  if ($12 != "-") if (!((t, k, $12) in rs)) { rs[t, k, $12] = 1; r[t, k] = r[t, k] " " $12 }
	  if ($7 == "ok" && $9 != "-") { w = k "," $4 "," $5; if (!(w in ws)) { ws[w] = 1; ow[++mw] = w }; c[t, w] += $9; nc[t, w]++ } }
	END {
		printf "%-9s %-26s %13s %13s  %s\n", "class", "file", "bad ref/new", "runs ref/new", "families / results (ref | new)"
		for (i = 1; i <= m; i++) { k = o[i]; split(k, a, ",")
			d = (f["r", k] != f["n", k] || r["r", k] != r["n", k]) ? "  DIFFERENT" : ""
			printf "%-9s %-26s %6d/%-6d %6d/%-6d %s | %s%s\n", a[1] "/" a[2], a[3], bad["r", k] + 0, bad["n", k] + 0,
				n["r", k] + 0, n["n", k] + 0, f["r", k] "" (r["r", k] != "" ? " " substr(r["r", k], 1, 30) : ""),
				f["n", k] "" (r["n", k] != "" ? " " substr(r["n", k], 1, 30) : ""), d }
		printf "\nmean compositions, new / reference\n"
		for (i = 1; i <= mw; i++) { w = ow[i]; split(w, a, ",")
			if (nc["r", w] && nc["n", w] && a[1] != "A")
				printf "%-9s %-16s rev %s np %4s: %12d / %12d = %.3f\n", a[1] "/" a[2], a[3], a[4], a[5],
					c["n", w] / nc["n", w], c["r", w] / nc["r", w], (c["n", w] / nc["n", w]) / (c["r", w] / nc["r", w]) } }' \
		"$ref/results.csv" "$new/results.csv"
}

case "${1:-}" in
summary) summary "$2"; exit 0 ;;
compare) compare "$2" "$3"; exit 0 ;;
"") ;;
*) sed -n '2,40p' "$0"; exit 2 ;;
esac

CLASSES=${CLASSES:-A B C}
NPS=${NPS:-1 2 4}
REVS=${REVS:-0 1}
REPS=${REPS:-3}
NDRANDOM=${NDRANDOM:-20}
A_FILES=${A_FILES-d2.plcr d4.plcr 2I.plcr dd2.plcr ki.plcr k2i.plcr fibonacci.plcr}
K_FILES=${K_FILES-10square.plcr 20square.plcr 4square.plcr 5square.plcr foursquare.plcr fivesquare.plcr tensquare.plcr \
4checksum.plcr 20checksum.plcr 200checksum.plcr 4product.plcr brute_force.plcr doublelist.plcr extsucc.plcr jfig2.plcr \
longid.plcr matrix.plcr matrix2.plcr pure.plcr s0.plcr s1.plcr sharedfunccalls.plcr succ.plcr Crypto/pkzipBrute.plcr \
d4addone.plcr d4checksum.plcr dcm2005.plcr BruteTest.plcr dd2succ.plcr}
KG_FILES=${KG_FILES-scan.plcr d3triple_f.plcr 121triple_f.plcr}
K_NPS=${K_NPS:-1}
STRESS_FILES=${STRESS_FILES-dd2succ.plcr}
STRESS_NPS=${STRESS_NPS-4 8}
STRESS_REPS=${STRESS_REPS:-30}
B_FILES=${B_FILES-dd3.plcr dd4.plcr}
C_FRONT_FILES=${C_FRONT_FILES-dd4.plcr}
C_FILES=${C_FILES-dd4.plcr}
C_REVS=${C_REVS:-$REVS}
C_NPS=${C_NPS:-$NPS}
LIMIT=${LIMIT:-3600}
RUN_LIMIT=${RUN_LIMIT:-900}
PORT=${PORT:-7170}
KEEPGRAPHS=${KEEPGRAPHS:-0}
HOST=$(hostname -s 2>/dev/null || hostname)
GITREV=$(git rev-parse --short HEAD 2>/dev/null || echo nogit)
OUT=${OUT:-OUTPUT/test-classes/$HOST-$(date +%Y%m%d-%H%M)-$GITREV}
PEX=pelcrexamples
MF=()
[ -n "${MPIRUNFLAGS:-}" ] && MF=("MPIRUNFLAGS=$MPIRUNFLAGS")
[ -n "${PELCR_REV_CAP:-}" ] && export PELCR_REV_CAP
[ -n "${NDPELCR_PYTHON:-}" ] && export NDPELCR_PYTHON
# want A-const: true when CLASSES has A-const or A (A = A-front A-const A-stress, C = C-front C-local)
want() { case " $CLASSES " in *" $1 "*|*" ${1%%-*} "*) return 0;; esac; return 1; }
mkdir -p "$OUT"
CSV=$OUT/results.csv
echo "class,test,file,rev,np,rep,status,families,compositions,final_nodes,hot_left,result,elapsed_s,addrev_compositions,one_optimizations,log" > "$CSV"

dirty=$(git status --porcelain -- '*.c' 'h/*.h' parser.y les.fl 'Makefile*' 2>/dev/null | awk '{printf " %s", $2}')
{
	echo "$HOST, $(date '+%Y-%m-%d %H:%M'), HEAD $GITREV${dirty:+, sources changed:$dirty}"
	echo "CLASSES=$CLASSES NPS=$NPS REVS=$REVS REPS=$REPS PELCR_REV_CAP=${PELCR_REV_CAP:-default} MPIRUNFLAGS=${MPIRUNFLAGS:-}"
	echo "A_FILES=$A_FILES NDRANDOM=$NDRANDOM K_NPS=$K_NPS STRESS=$STRESS_FILES x$STRESS_REPS at NP $STRESS_NPS"
	echo "B_FILES=$B_FILES C_FRONT_FILES=$C_FRONT_FILES C_FILES=$C_FILES C_REVS=$C_REVS C_NPS=$C_NPS LIMIT=$LIMIT"
} > "$OUT/info.txt"
cat "$OUT/info.txt"

if [ "${NOBUILD:-0}" = 0 ]; then
	make --no-print-directory gcombustion > "$OUT/build.log" 2>&1 || { echo "build failed: $OUT/build.log"; exit 1; }
	if want A-const || want A-stress; then
		make --no-print-directory shared crypto >> "$OUT/build.log" 2>&1 || echo "make shared crypto failed: terms with constants will fail"
	fi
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

# stats LOG: families compositions final_nodes hot_left elapsed, from the output of make run
stats() {
	awk '
	/ADDREV compositions +:/ { split($0, a, ":"); split(a[2], b, " "); ar += b[1] }
	/trivial +:/ { split($0, a, ":"); split(a[2], b, " "); o += b[1] }
	/^no final graph/ { stop = 1 }   # make run then repeats the tail of the log
	stop { next }
	/ ranks: final nodes/ { gsub(",", ""); for (i = 1; i <= NF; i++) { if ($i == "nodes") n += $(i + 1); if ($i == "compositions") c += $(i + 1); if ($i == "reductions") f += $(i + 1) }; seen = 1; next }
	/final nodes +:/ { n += $NF }
	/edge compositions +:/ { split($0, a, ":"); split(a[2], b, " "); c += b[1]; seen = 1 }
	/family reductions +:/ { split($0, a, ":"); split(a[2], b, " "); f += b[1]; seen = 1 }
	/hot nodes left +:/ { split($0, a, ":"); split(a[2], b, " "); h += b[1]; hs = 1 }
	/^elapsed time/ { e = $(NF - 1) }
	END { if (!seen) print "- - - - " (e == "" ? "-" : e) " - -"; else print f + 0, c + 0, n + 0, (hs ? h : "-"), (e == "" ? "-" : e), ar + 0, o + 0 }' "$1"
}

record() { # class test file rev np rep status fam comp nodes hot result elapsed log
	local IFS=,
	echo "$*" >> "$CSV"
}

status_of() { # rc log
	if [ "$1" = 124 ]; then echo timeout
	elif grep -a -q -E 'signal 11|Segmentation|exited on signal|SIGSEGV' "$2"; then echo crash
	elif [ "$1" != 0 ]; then echo "error$1"
	else echo ok; fi
}

SERVE_PID=
start_backend() { # np rev port
	local np=$1 rev=$2 port=$3 log=$OUT/serve-rev$2-np$1.log t=0
	env PELCR_REV="$rev" make --no-print-directory serve NP="$np" PORT="$port" ${MF[@]+"${MF[@]}"} > "$log" 2>&1 &
	SERVE_PID=$!
	while ! grep -a -q 'waiting for frontends' "$log"; do
		if ! kill -0 "$SERVE_PID" 2>/dev/null || [ "$t" -ge 600 ]; then
			echo "backend NP=$np PELCR_REV=$rev did not start: $log"; kill_tree "$SERVE_PID"; SERVE_PID=; return 1; fi
		sleep 0.2; t=$((t + 1))
	done
}
stop_backend() {
	[ -n "$SERVE_PID" ] || return 0
	kill_tree "$SERVE_PID"; sleep 1; kill_tree "$SERVE_PID"; wait "$SERVE_PID" 2>/dev/null; SERVE_PID=
}
trap 'stop_backend; exit 130' INT TERM

backend_alive() { [ -n "$SERVE_PID" ] && kill -0 "$SERVE_PID" 2>/dev/null && ! grep -a -q -E 'signal|Segmentation|aborted' "$OUT/serve-rev$1-np$2.log"; }

port=$PORT

# ---- A, B, C-front: one backend for every NP and PELCR_REV, its frontends one after the other
need_backend=
want A-front && need_backend=1
want B && [ -n "$B_FILES" ] && need_backend=1
want C-front && [ -n "$C_FRONT_FILES" ] && need_backend=1
if [ -n "$need_backend" ]; then
for rev in $REVS; do
for np in $NPS; do
	port=$((port + 1))
	start_backend "$np" "$rev" "$port" || { record A backend - "$rev" "$np" 1 nostart - - - - - - "$OUT/serve-rev$rev-np$np.log"; continue; }
	be=localhost:$port
	echo "-- backend NP=$np PELCR_REV=$rev on port $port"
	if want B && backend_alive "$rev" "$np"; then
		for f in $B_FILES; do
			n=$(basename "$f" .plcr)
			for rep in $(seq 1 "$REPS"); do
				d=$OUT/B/$n/rev$rev-np$np-r$rep; mkdir -p "$d"; log=$d/$n.out
				run_limited "$RUN_LIMIT" "$log" make --no-print-directory run FILE="$f" BACKEND="$be" RUNDIR="$d"; rc=$?
				st=$(status_of $rc "$log")
				[ -f "$d/$n.json" ] || { [ "$st" = ok ] && st=nograph; }
				set -- $(stats "$log")
				edges=-; [ -f "$d/$n.gml" ] && edges=$(grep -a -c -E '^[[:space:]]*edge' "$d/$n.gml")
				record B graph "$f" "$rev" "$np" "$rep" "$st" "$1" "$2" "$3" "$4" - "$5" "$6" "$7" "$log"
				echo "   B $f r$rep: $st families $1 compositions $2 final nodes $3 edges $edges"
				if [ "$KEEPGRAPHS" != 1 ] && ! { [ "$rep" = 1 ] && [ "$np" = "${NPS%% *}" ]; }; then rm -f "$d/$n.json" "$d/$n.gml"; fi
				backend_alive "$rev" "$np" || break 2
			done
		done
	fi
	if want C-front && backend_alive "$rev" "$np"; then
		for f in $C_FRONT_FILES; do
			n=$(basename "$f" .plcr)
			for rep in $(seq 1 "$REPS"); do
				d=$OUT/C/front-$n/rev$rev-np$np-r$rep; mkdir -p "$d"; log=$d/$n.out
				run_limited "$RUN_LIMIT" "$log" env PELCR_COLD_SINK=count make --no-print-directory run FILE="$f" BACKEND="$be" RUNDIR="$d"; rc=$?
				set -- $(stats "$log")
				# no final graph with the sink, so make run ends with 1: the term is over when the frontend prints
				# the statistics of the backend (hot nodes left)
				if [ "$rc" = 124 ]; then st=timeout; elif [ "$4" != "-" ] && ! grep -a -q ERROR "$log"; then st=ok; else st=$(status_of 1 "$log"); fi
				cold=$(grep -a -o -E 'cold graph out of memory: [0-9]+ edges' "$d/$n.log" 2>/dev/null | tail -1 | awk '{print $6}')
				record C front-sink "$f" "$rev" "$np" "$rep" "$st" "$1" "$2" "${cold:--}" "$4" - "$5" "$6" "$7" "$log"
				echo "   C front-sink $f r$rep: $st families $1 compositions $2 cold edges counted ${cold:--}"
				backend_alive "$rev" "$np" || break 2
			done
		done
	fi
	if want A-front && backend_alive "$rev" "$np"; then
		d=$OUT/A/rev$rev-np$np; mkdir -p "$d"
		run_limited "$RUN_LIMIT" "$d/test-nd.log" make --no-print-directory test-nd BACKEND="$be" NDRANDOM="$NDRANDOM"; rc=$?
		st=$(status_of $rc "$d/test-nd.log")
		ok=$(grep -a -o "'ok': [0-9]*" "$d/test-nd.log" | tail -1 | awk '{print $2}')
		tot=$(grep -a -o -E "^[0-9]+ terms in" "$d/test-nd.log" | tail -1 | awk '{print $1}')
		[ "$st" = ok ] && [ "${ok:-0}" != "${tot:-x}" ] && st=wrong
		record A test-nd "random$NDRANDOM" "$rev" "$np" 1 "$st" - - - - "ok=${ok:-0}/${tot:-?}" - - - "$d/test-nd.log"
		echo "   A test-nd: $st ok=${ok:-0}/${tot:-?}"
		for f in $A_FILES; do
			n=$(basename "$f" .plcr); log=$d/$n.nf.log
			run_limited "$RUN_LIMIT" "$log" make --no-print-directory nf FILE="$f" BACKEND="$be" RUNDIR="$d"; rc=$?
			st=$(status_of $rc "$log")
			nfh=$(grep -a 'normal form:' "$log" | sed 's/^ *normal form: *//' | cksum | awk '{print "nf" $1}')
			grep -a -q 'normal form:' "$log" || { nfh=-; [ "$st" = ok ] && st=noreadback; }
			set -- $(stats "$log")
			record A nf "$f" "$rev" "$np" 1 "$st" "$1" "$2" "$3" "$4" "$nfh" "$5" "$6" "$7" "$log"
			[ "$KEEPGRAPHS" = 1 ] || rm -f "$d/$n.json" "$d/$n.gml"
			backend_alive "$rev" "$np" || break
		done
		echo "   A nf: $(awk -F, -v r="$rev" -v p="$np" '$1 == "A" && $2 == "nf" && $4 == r && $5 == p {printf "%s:%s ", $3, $7}' "$CSV")"
	fi
	backend_alive "$rev" "$np" || { echo "   the backend died: $OUT/serve-rev$rev-np$np.log"; record A backend - "$rev" "$np" 1 crash - - - - - - - - "$OUT/serve-rev$rev-np$np.log"; }
	stop_backend
done
done
fi

# ---- A with constants (plain runs): K_FILES compared on the Result line, KG_FILES (a structured result:
# Result prints only the last constant created) on the families; then the stress test
if want A-const; then
	for rev in $REVS; do
	for np in $K_NPS; do
		d=$OUT/A/const-rev$rev-np$np; mkdir -p "$d"
		for f in $K_FILES $KG_FILES; do
			test=const; case " $KG_FILES " in *" $f "*) test=const-graph;; esac
			n=$(basename "$f" .plcr); log=$d/$n.out
			run_limited "$RUN_LIMIT" "$log" env PELCR_REV="$rev" make --no-print-directory run FILE="$f" NP="$np" RUNDIR="$d" ${MF[@]+"${MF[@]}"}; rc=$?
			st=$(status_of $rc "$log")
			res=$(grep -a -h 'Result:' "$d/$n.log" 2>/dev/null | awk '{printf "%s%s", s, $2; s = "/"}')
			[ "$test" = const-graph ] && res=
			set -- $(stats "$log")
			record A "$test" "$f" "$rev" "$np" 1 "$st" "$1" "$2" "$3" - "${res:--}" "$5" "$6" "$7" "$log"
			rm -f "$d/$n.json" "$d/$n.gml"
		done
		echo "-- A constants PELCR_REV=$rev NP=$np: $(awk -F, -v r="$rev" -v p="$np" '$2 ~ /^const/ && $4 == r && $5 == p {n++; if ($7 == "ok") k++; else b = b " " $3 ":" $7} END {print k + 0 "/" n " ok" b}' "$CSV")"
	done
	done
fi
if want A-stress; then
	for rev in $REVS; do
	for np in $STRESS_NPS; do
		for f in $STRESS_FILES; do
			n=$(basename "$f" .plcr); d=$OUT/A/stress-$n/rev$rev-np$np; mkdir -p "$d"
			for rep in $(seq 1 "$STRESS_REPS"); do
				log=$d/r$rep.out
				run_limited "$RUN_LIMIT" "$log" env PELCR_REV="$rev" make --no-print-directory run FILE="$f" NP="$np" RUNDIR="$d" ${MF[@]+"${MF[@]}"}; rc=$?
				st=$(status_of $rc "$log")
				res=$(grep -a -h 'Result:' "$d/$n.log" 2>/dev/null | awk '{printf "%s%s", s, $2; s = "/"}')
				[ "$st" != ok ] && cp "$d/$n.log" "$d/r$rep.log" 2>/dev/null
				set -- $(stats "$log")
				record A stress "$f" "$rev" "$np" "$rep" "$st" "$1" "$2" "$3" - "${res:--}" "$5" "$6" "$7" "$log"
			done
			echo "-- A stress $f PELCR_REV=$rev NP=$np: $(awk -F, -v r="$rev" -v p="$np" -v f="$f" '$2 == "stress" && $3 == f && $4 == r && $5 == p {n++; if ($7 == "ok") k++; else b = b " " $7} END {print k + 0 "/" n " ok" b}' "$CSV")"
		done
	done
	done
fi

# ---- C-local: every rank counts and drops its cold edges (make bench)
if want C-local; then
	for rev in $C_REVS; do
		for f in $C_FILES; do
			n=$(basename "$f" .plcr); d=$OUT/C/local-rev$rev; mkdir -p "$d"
			env PELCR_REV="$rev" PELCR_COLD_SINK=count make --no-print-directory bench TESTFILE="$f" NPS="$C_NPS" LIMIT="$LIMIT" OUTDIR="$d" ${MF[@]+"${MF[@]}"} \
				> "$d/$n.bench.out" 2>&1
			# make bench records "np t0 t1 compositions nodes family status..." for each NP
			awk -v rev="$rev" -v f="$f" -v lg="$d/bench/$n" '{
				st = $7; for (i = 8; i <= NF; i++) st = st "_" $i; s = (st == "completed") ? "ok" : st
				printf "C,local-sink,%s,%s,%s,1,%s,%s,%s,-,-,-,%.2f,-,-,%s-np%s.log\n", f, rev, $1, s, $6, $4, $3 - $2, lg, $1 }' \
				"$d/bench/$n.rec" >> "$CSV"
			echo "-- C local-sink $f PELCR_REV=$rev: $(awk -F, -v r="$rev" -v f="$f" '$2 == "local-sink" && $3 == f && $4 == r {printf "np%s:%s(%s) ", $5, $7, $8}' "$CSV")"
		done
	done
fi

echo
summary "$OUT"
echo "results: $CSV"
