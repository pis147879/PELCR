#!/bin/bash
# The fused runs (PELCR_SAFE=1, h/fused.h, agents/safe-fresh.md) against the machine without them, at one
# rank.  For every term three variants: the original atomization (PELCR_REV=0), ADDREV (the default), and
# ADDREV with the fused runs (PELCR_SAFE=1, with PELCR_SAFE_CHECK=1: every product with fused letters is
# checked against the product of the words written out, and the run stops at a difference).  Checks:
#   - the three variants give the same normal form (make nf; not for the runs stopped by FIRES);
#   - ADDREV and ADDREV with the fused runs make the same execution (agents/safe-fresh.md, Corollary 1):
#     compositions, fires, trivial, families, final nodes and the final graph, the fused runs written out.
# Measures: product steps, the fused letters (runs, entries, safe entries, safe runs kept whole, crossed in one
# step, copies annihilated, prefixes annihilated, dissolved, mixed annihilations), computation time, peak memory
# (GNU time).  Every command is printed.
#
#   scripts/prova-safe.sh
#   TERMS="dd2II p2222II" COMMON="PELCR_REV_CAP=32" scripts/prova-safe.sh
#
#   TERMS     dd2II p222II p2222II dd3II (dd2II = ((delta delta two) I) I, pNNNII = (((two two) two) I) I, ...;
#             or files of pelcrexamples/)
#   FIRES_dd3II  the budget of dd3 I I, which does not end (200000 fires); FIRES_<term> for any term
#   VARIANTS  "label|VAR=value,VAR=value ..." (rev0|PELCR_REV=0 rev| safe|PELCR_SAFE=1,PELCR_SAFE_CHECK=1)
#   COMPARE   two labels that must make the same execution (default the last two variants; "none" for none,
#             e.g. when the variants are limits of ADDREV: PELCR_REV_CAP above 32 needs PELCR_SAFE=1)
#   COMMON    variables for every run (e.g. PELCR_REV_CAP=32); OUT (OUTPUT/prova-safe-<date>); LOOP (1000000000)
#   KEEPGRAPHS=1 keeps the final graphs (JSON and GML): by default they are removed after their key is taken
#             (dd3 I I stopped at 200.000 fires with PELCR_REV_CAP=1023 writes about 5 GB of them)
# Writes $OUT/safe.csv and $OUT/summary.txt; exit status 1 if a check fails.
set -u
cd "$(dirname "$0")/.."
TERMS=${TERMS-dd2II p222II p2222II dd3II}
VARIANTS=${VARIANTS-rev0|PELCR_REV=0 rev| safe|PELCR_SAFE=1,PELCR_SAFE_CHECK=1}
COMMON=${COMMON-}
COMPARE=${COMPARE-}
OUT=${OUT-OUTPUT/prova-safe-$(date +%Y%m%d-%H%M%S)}
LOOP=${LOOP-1000000000}
FIRES_dd3II=${FIRES_dd3II-200000}
export PELCR_DISABLE_STATS_LOGS=${PELCR_DISABLE_STATS_LOGS-1}
mkdir -p "$OUT/terms"
cmd() { printf '+ %s\n' "$*"; }
TIME=$(command -v gtime || command -v /usr/bin/time || true)
# GNU time only (peak memory with -f); the time of macOS does not take -f: then no peak memory
[ -n "$TIME" ] && ! "$TIME" -f '%M' true > /dev/null 2>&1 && TIME=

term_text() {
	local d='#def delta = \x.(x)x ;' two='#def two = \f.\x.(f)(f)x ;' three='#def three = \f.\x.(f)(f)(f)x ;'
	case $1 in
	dd2II) printf '%s\n%s\n(((delta)(delta)two)\\x.x)\\y.y ;\n' "$d" "$two" ;;
	dd3II) printf '%s\n%s\n(((delta)(delta)three)\\x.x)\\y.y ;\n' "$d" "$three" ;;
	p222II) printf '%s\n((((two)two)two)\\x.x)\\y.y ;\n' "$two" ;;
	p2222II) printf '%s\n(((((two)two)two)two)\\x.x)\\y.y ;\n' "$two" ;;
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

stat() { grep -a -m1 -E "^\(0\) $2 *:" "$1" | sed -E 's/^[^:]*: *//; s/ .*//'; }

echo "term,variant,status,compositions,fires,trivial,families,final_nodes,nf,graph,steps,runs,entries,safe_entries,kept,crossed,copies,prefixes,dissolved,mixed,checked,seconds,peak_kb" > "$OUT/safe.csv"
for t in $TERMS; do
	if term_text "$t" > "$OUT/terms/$t.plcr"; then f=$OUT/terms/$t.plcr; else f=pelcrexamples/$t.plcr; fi
	[ -f "$f" ] || { echo "no term $t"; continue; }
	n=$(basename "$f" .plcr)
	fv=FIRES_$n; fires=${!fv-0}
	for v in $VARIANTS; do
		label=${v%%|*}; vars="$COMMON ${v#*|}"; vars=${vars//,/ }
		d=$OUT/$t-$label
		if [ "$fires" = 0 ]; then target=nf; else target=run; fi
		cmd env $vars make --no-print-directory $target FILE="$f" RUNDIR="$d" LOOP="$LOOP" FIRES="$fires"
		if [ -n "$TIME" ]; then
			env $vars "$TIME" -f 'peak_kb %M' make --no-print-directory $target FILE="$f" RUNDIR="$d" LOOP="$LOOP" \
				FIRES="$fires" > "$d.out" 2>&1
		else
			env $vars make --no-print-directory $target FILE="$f" RUNDIR="$d" LOOP="$LOOP" FIRES="$fires" > "$d.out" 2>&1
		fi
		rc=$?
		l=$d/$n.log
		st=ok; [ $rc -eq 0 ] || st=exit$rc
		grep -a -q 'PELCR_SAFE_CHECK' "$l" "$d.out" 2>/dev/null && st=CHECK_FAILED
		nf=$(grep -a -m1 'normal form:' "$d.out" | sed 's/^ *normal form: *//' | cksum | awk '{print "nf" $1}')
		grep -a -q 'normal form:' "$d.out" || nf=-
		steps=$(grep -a -m1 '^(0) product steps' "$l" | sed -E 's/^[^:]*: *([0-9]+).*/\1/')
		fr=$(grep -a -m1 '^(0) fused runs' "$l" |
			sed -nE 's/.*: ([0-9]+) runs, ([0-9]+) entries \(([0-9]+) safe\).*, ([0-9]+) safe runs kept whole.*/\1,\2,\3,\4/p')
		fp=$(grep -a -m1 '^(0) fused letters in products' "$l" |
			sed -nE 's/.*: ([0-9]+) crossed in one step, ([0-9]+) copies annihilated, ([0-9]+) prefixes annihilated, ([0-9]+) dissolved, ([0-9]+) mixed annihilations(, ([0-9]+) products checked)?.*/\1,\2,\3,\4,\5,\7/p')
		secs=$(stat "$l" 'computation time')
		peak=$(grep -a -m1 '^peak_kb' "$d.out" | awk '{print $2}')
		echo "$t,$label,$st,$(stat "$l" 'edge compositions'),$(stat "$l" 'fires'),$(stat "$l" 'trivial'),$(stat "$l" 'family reductions'),$(stat "$l" 'final nodes'),$nf,$(graph_key "$d/$n.json"),${steps:--},${fr:--,-,-,-},${fp:--,-,-,-,-,-},${secs:--},${peak:--}" >> "$OUT/safe.csv"
		[ "${KEEPGRAPHS:-0}" = 1 ] || rm -f "$d/$n.json" "$d/$n.gml"
	done
done

python3 - "$OUT/safe.csv" "$VARIANTS" "$COMPARE" > "$OUT/summary.txt" <<'EOF'
import csv, sys
rows = list(csv.DictReader(open(sys.argv[1])))
labels = [v.split('|')[0] for v in sys.argv[2].split()]
compare = sys.argv[3].split() if sys.argv[3] else labels[-2:]
if compare == ['none'] or len(compare) != 2:
    compare = []
same = ('compositions', 'fires', 'trivial', 'families', 'final_nodes', 'graph')
terms = []
for r in rows:
    if r['term'] not in terms:
        terms.append(r['term'])
bad = 0
print(f"{'term':8s} {'variant':6s} {'status':12s} {'compositions':>12s} {'steps':>9s} {'s/Mcomp':>8s} {'peak MB':>8s} "
      f"{'runs':>6s} {'entries':>7s} {'safe':>5s} {'kept':>5s} {'crossed':>8s} {'copies':>7s} {'prefix':>6s} {'dissolved':>9s} {'mixed':>6s}")
for t in terms:
    g = {r['variant']: r for r in rows if r['term'] == t}
    for lab in labels:
        r = g.get(lab)
        if not r:
            continue
        try:
            spm = f"{float(r['seconds']) / (int(r['compositions']) / 1e6):.3f}"
        except (ValueError, ZeroDivisionError):
            spm = '-'
        mb = f"{int(r['peak_kb']) / 1024:.0f}" if r['peak_kb'] not in ('', '-') else '-'
        print(f"{t:8s} {lab:6s} {r['status']:12s} {r['compositions']:>12s} {r['steps']:>9s} {spm:>8s} {mb:>8s} "
              f"{r['runs']:>6s} {r['entries']:>7s} {r['safe_entries']:>5s} {r['kept']:>5s} {r['crossed']:>8s} {r['copies']:>7s} "
              f"{r['prefixes']:>6s} {r['dissolved']:>9s} {r['mixed']:>6s}")
    notes = []
    st = [g[l]['status'] for l in labels if l in g]
    if any(s != 'ok' for s in st):
        notes.append('runs not ok: ' + ' '.join(f"{l}={g[l]['status']}" for l in labels if l in g))
        bad += 1
    nfs = {g[l]['nf'] for l in labels if l in g and g[l]['nf'] != '-'}
    if len(nfs) > 1:
        notes.append('DIFFERENT normal forms')
        bad += 1
    elif nfs:
        notes.append('same normal form')
    if compare and compare[0] in g and compare[1] in g:
        a, b = g[compare[0]], g[compare[1]]
        diff = [k for k in same if a[k] != b[k]]
        if diff or a['graph'] == '-':
            notes.append(f"{compare[0]} and {compare[1]}: DIFFERENT execution ({', '.join(diff) or 'no final graph'})")
            bad += 1
        else:
            notes.append(f"{compare[0]} and {compare[1]}: same execution")
    print(f"{'':8s} " + '; '.join(notes))
    print()
print(f"{len(terms)} terms, {bad} checks failed")
sys.exit(1 if bad else 0)
EOF
st=$?
cat "$OUT/summary.txt"
exit $st
