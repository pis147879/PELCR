#!/bin/bash
# The graphs of pelcrexamples/inputs (GML written by hand for the old COMBUSTION, 2001-2004: the ELL family
# of the PPDP 2000 and TOCL experiments and the dd graphs) under several configurations: one run of
# `make run` for every graph and configuration, then one CSV row.  Every command is printed.
#
#   scripts/prova-inputs.sh
#   GRAPHS="expexp3 expexp3bis" CONFIGS="hold|PELCR_REV=1,PELCR_HOLD=1" LIMIT=600 scripts/prova-inputs.sh
#   GRAPHS=expexp3bis NP=4 CONFIGS="spin|PELCR_HOLD=1,PELCR_SERVE_SLEEP=0" scripts/prova-inputs.sh
#
#   GRAPHS   names in pelcrexamples/inputs (default: every .plcr there)
#   CONFIGS  "label|VAR=value,VAR=value ..." (default: rev0, rev, hold; PELCR_HOLD is on by default since
#            2026-12-30, so rev0 and rev say PELCR_HOLD=0)
#   NP (1)   LIMIT seconds for a run (120)   LOGMAX_KB largest file a run may write (1048576: a syntax error
#            loops on stderr); the statistics logs of LOGS/ are off (PELCR_DISABLE_STATS_LOGS=1, as for exp4
#            they pass 1 GB in three minutes and the limit would stop the run)
#   OUT      OUTPUT/prova-inputs-<date>
# Writes $OUT/results.csv (graph, config, np, status, seconds, compositions, fires, families, final nodes)
# and $OUT/<graph>-<config>.log; the GML and JSON of the final graph are not kept.
set -u
cd "$(dirname "$0")/.."
DIR=pelcrexamples/inputs
GRAPHS=${GRAPHS-$(cd $DIR && ls *.plcr | sed 's/\.plcr$//' | tr '\n' ' ')}
CONFIGS=${CONFIGS-rev0|PELCR_REV=0,PELCR_HOLD=0 rev|PELCR_REV=1,PELCR_HOLD=0 hold|PELCR_REV=1,PELCR_HOLD=1}
NP=${NP-1}
LIMIT=${LIMIT-120}
LOGMAX_KB=${LOGMAX_KB-1048576}
OUT=${OUT-OUTPUT/prova-inputs-$(date +%Y%m%d-%H%M%S)}
TIMEOUT=timeout; command -v timeout > /dev/null || TIMEOUT=gtimeout
export PELCR_DISABLE_STATS_LOGS=${PELCR_DISABLE_STATS_LOGS-1}
mkdir -p "$OUT/run"
echo "$(hostname), $(date '+%Y-%m-%d %H:%M'), HEAD $(git rev-parse --short HEAD 2>/dev/null); NP=$NP LIMIT=$LIMIT PELCR_DISABLE_STATS_LOGS=$PELCR_DISABLE_STATS_LOGS" | tee "$OUT/info.txt"
echo "graph,config,np,status,seconds,compositions,fires,families,final_nodes" > "$OUT/results.csv"
for g in $GRAPHS; do
	[ -f "$DIR/$g.plcr" ] || { echo "$DIR/$g.plcr: not found"; continue; }
	for c in $CONFIGS; do
		label=${c%%|*}
		vars=$(echo "${c#*|}" | tr ',' ' ')
		[ "$vars" = "$label" ] && vars=
		d=$OUT/run/$g-$label
		echo "+ env $vars $TIMEOUT $LIMIT make --no-print-directory run FILE=inputs/$g.plcr NP=$NP RUNDIR=$d"
		t0=$(date +%s.%N)
		( ulimit -f "$LOGMAX_KB"; env $vars $TIMEOUT "$LIMIT" make --no-print-directory run FILE="inputs/$g.plcr" NP="$NP" \
			RUNDIR="$d" > "$d.out" 2>&1 )
		rc=$?
		t1=$(date +%s.%N)
		cp "$d/$g.log" "$OUT/$g-$label.log" 2> /dev/null || : > "$OUT/$g-$label.log"
		rm -rf "$d"
		awk -v g="$g" -v c="$label" -v np="$NP" -v rc="$rc" -v t0="$t0" -v t1="$t1" '
			/final nodes/ { n += $NF; seen = 1 } /edge compositions/ { k += $NF } /^\([0-9]+\) fires/ { f += $NF }
			/family reductions/ { m += $NF } /ERROR|malformed/ { err = 1 }
			END { st = (rc == 124) ? "timeout" : (rc != 0) ? "exit " rc : (err ? "error" : (seen ? "ok" : "no statistics"))
			      if (!seen) { n = k = f = m = "" }
			      printf "%s,%s,%s,%s,%.2f,%s,%s,%s,%s\n", g, c, np, st, t1 - t0, k, f, m, n }' \
			"$OUT/$g-$label.log" | tee -a "$OUT/results.csv"
	done
done
echo "results: $OUT/results.csv"
