#!/bin/bash
# The speculative product (PELCR_SPEC=1, symbolic.c) against the classical one, at one rank.
# For every term and configuration two runs, PELCR_SPEC=0 and PELCR_SPEC=1, must give the same
# execution: compositions, fires, trivial, families, final nodes, Result and the weights of the final
# graph.  Only the steps of the product change.  Every command is printed.
#
#   scripts/prova-spec.sh
#   TERMS="dd2II dd4" CONFIGS="hold|PELCR_REV=1,PELCR_HOLD=1" scripts/prova-spec.sh
#
#   TERMS    dd2s dd2II dd3 dd4 p222s p33s p44s p2222II p333 p44 (the terms of Safe-PELCR,
#            code/speculative/measure.py), or files of pelcrexamples/
#   CONFIGS  "label|VAR=value,VAR=value ..." (default: rev0, rev, hold, rev-noruns, hold-noruns; PELCR_HOLD is on
#            by default since 2026-12-30, so the configurations without hold say PELCR_HOLD=0)
#   OUT      OUTPUT/prova-spec-<date>; LOOP (1000000000)
# Writes $OUT/spec.csv and $OUT/summary.txt; exit status 1 if a run differs.
set -u
cd "$(dirname "$0")/.."
TERMS=${TERMS-dd2s dd2II dd3 dd4 p222s p33s p44s p2222II p333 p44}
CONFIGS=${CONFIGS-rev0|PELCR_REV=0,PELCR_HOLD=0 rev|PELCR_REV=1,PELCR_HOLD=0 hold|PELCR_REV=1,PELCR_HOLD=1 rev-noruns|PELCR_REV=1,PELCR_HOLD=0,PELCR_RUNS=0 hold-noruns|PELCR_REV=1,PELCR_HOLD=1,PELCR_RUNS=0}
OUT=${OUT-OUTPUT/prova-spec-$(date +%Y%m%d-%H%M%S)}
LOOP=${LOOP-1000000000}
mkdir -p "$OUT/terms"
cmd() { printf '+ %s\n' "$*"; }

term_text() {
	local d='#def delta = \x.(x)x ;' two='#def two = \f.\x.(f)(f)x ;' three='#def three = \f.\x.(f)(f)(f)x ;'
	local four='#def four = \f.\x.(f)(f)(f)(f)x ;'
	case $1 in
	dd2s) printf '%s\n%s\n(((delta)(delta)two)\\x.succ(x))0 ;\n' "$d" "$two" ;;
	dd2II) printf '%s\n%s\n(((delta)(delta)two)\\x.x)\\y.y ;\n' "$d" "$two" ;;
	dd3) printf '%s\n%s\n(delta)(delta)three ;\n' "$d" "$three" ;;
	dd4) printf '%s\n%s\n(delta)(delta)four ;\n' "$d" "$four" ;;
	p222s) printf '%s\n((((two)two)two)\\x.succ(x))0 ;\n' "$two" ;;
	p33s) printf '%s\n(((three)three)\\x.succ(x))0 ;\n' "$three" ;;
	p44s) printf '%s\n(((four)four)\\x.succ(x))0 ;\n' "$four" ;;
	p2222II) printf '%s\n(((((two)two)two)two)\\x.x)\\y.y ;\n' "$two" ;;
	p333) printf '%s\n(three)(three)three ;\n' "$three" ;;
	p44) printf '%s\n(four)four ;\n' "$four" ;;
	*) return 1 ;;
	esac
	printf '#quit ;\n'
}

# the final graph up to the names of the nodes: sorted (sides, sign, weight) of the edges
graph_key() {
	python3 -c '
import json, hashlib, sys
J = json.load(open(sys.argv[1]))
E = sorted((e["target_side"], e["source_side"], e["sign"], e["weight"]) for e in J["edges"])
print(hashlib.md5(repr(E).encode()).hexdigest()[:12])' "$1" 2>/dev/null || echo -
}

stat() { grep -m1 -E "^\(0\) $2 *:" "$1" | sed -E 's/^[^:]*: *//; s/ .*//'; }

echo "term,config,spec,compositions,fires,trivial,families,final_nodes,result,graph,steps,blocks,crossed,stopped" > "$OUT/spec.csv"
bad=0
for t in $TERMS; do
	if term_text "$t" > "$OUT/terms/$t.plcr"; then f=$OUT/terms/$t.plcr; else f=pelcrexamples/$t.plcr; fi
	[ -f "$f" ] || { echo "no term $t"; bad=1; continue; }
	n=$(basename "$f" .plcr)
	for c in $CONFIGS; do
		label=${c%%|*}; vars=${c#*|}; vars=${vars//,/ }
		for s in 0 1; do
			d=$OUT/$t-$label-spec$s
			cmd env $vars PELCR_SPEC=$s make --no-print-directory run FILE="$f" RUNDIR="$d" LOOP="$LOOP"
			env $vars PELCR_SPEC=$s make --no-print-directory run FILE="$f" RUNDIR="$d" LOOP="$LOOP" > "$d.out" 2>&1
			l=$d/$n.log
			st=$(grep -m1 '^(0) product steps' "$l")
			steps=$(echo "$st" | sed -E 's/^[^:]*: *([0-9]+).*/\1/')
			bl=$(echo "$st" | sed -nE 's/.*PELCR_SPEC: ([0-9]+) blocks[^,]*, ([0-9]+) w in them, ([0-9]+) blocks stopped.*/\1,\2,\3/p')
			res=$(grep -h 'Result:' "$l" | sed 's/Result: *//' | tr -d ' ' | tr '\n' ' ' | sed 's/ $//')
			echo "$t,$label,$s,$(stat "$l" 'edge compositions'),$(stat "$l" 'fires'),$(stat "$l" 'trivial'),$(stat "$l" 'family reductions'),$(stat "$l" 'final nodes'),${res:--},$(graph_key "$d/$n.json"),$steps,${bl:-0,0,0}" >> "$OUT/spec.csv"
		done
	done
done

python3 - "$OUT/spec.csv" > "$OUT/summary.txt" <<'EOF'
import csv, sys
rows = list(csv.DictReader(open(sys.argv[1])))
same = ('compositions', 'fires', 'trivial', 'families', 'final_nodes', 'result', 'graph')
print(f"{'term':9s} {'config':12s} {'execution':9s} {'compositions':>12s} {'steps spec=0':>13s} {'steps spec=1':>13s} {'change':>7s} {'blocks':>7s} {'w crossed':>9s}")
bad = 0
for a, b in zip(rows[0::2], rows[1::2]):
    ok = all(a[k] == b[k] for k in same) and a['graph'] != '-'
    bad += not ok
    s0, s1 = int(a['steps'] or 0), int(b['steps'] or 0)
    ch = f"{100.0 * (s1 - s0) / s0:+.0f}%" if s0 else '-'
    print(f"{a['term']:9s} {a['config']:12s} {'same' if ok else 'DIFFERENT':9s} {a['compositions']:>12s} {s0:13d} {s1:13d} {ch:>7s} {b['blocks']:>7s} {b['crossed']:>9s}")
print(f"\n{len(rows) // 2} pairs, {bad} different")
sys.exit(1 if bad else 0)
EOF
st=$?
cat "$OUT/summary.txt"
[ $st -eq 0 ] && [ $bad -eq 0 ]
