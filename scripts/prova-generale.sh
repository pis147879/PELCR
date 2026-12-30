#!/bin/bash
# General comparison of configurations of the backend on several terms and sizes (2026-12-30): for every term
# and NP it runs scripts/prova-hold.sh in fsink mode, then gathers one table: the useful time and the
# compositions of every run, the medians, and the time and the time per million compositions against the first
# configuration.  It is meant to decide which options become the default: a configuration is better on a term
# only if its median is lower and its runs do not overlap those of the first configuration.
#
#   scripts/prova-generale.sh
#   FILES="dd6.plcr dd7.plcr" NPS="1 64 127" REPS=3 scripts/prova-generale.sh
#
#   FILES     the terms ("dd5.plcr dd6.plcr dd7.plcr"; dd3II and the larger dd-n I I do not end)
#   NPS       the sizes of the backend ("1 16 64 127"); 127 ranks and the frontend fill the 128 cores of iulia
#   CONFIGS   as for prova-hold.sh; the first is the reference
#             ("default| pause|PELCR_SERVE_SPIN=0 spin|PELCR_SERVE_SLEEP=0"; since 2026-12-30 the default is
#             PELCR_HOLD=1 with PELCR_SERVE_SPIN=2000, and pause is the backend of before: hold, pause of 20 us)
#   REPS      runs per configuration (3); LIMIT seconds for a run (900)
#   MPIRUNFLAGS (--bind-to core --map-by core); OUT (OUTPUT/prova-generale-<date>)
# Every command is printed (by prova-hold.sh).  The table is $OUT/summary.txt, the rows $OUT/all.csv.
set -u
cd "$(dirname "$0")/.."
FILES=${FILES-dd5.plcr dd6.plcr dd7.plcr}
NPS=${NPS-1 16 64 127}
CONFIGS=${CONFIGS-default| pause|PELCR_SERVE_SPIN=0 spin|PELCR_SERVE_SLEEP=0}
REPS=${REPS-3}
LIMIT=${LIMIT-900}
MPIRUNFLAGS=${MPIRUNFLAGS-"--bind-to core --map-by core"}
OUT=${OUT-OUTPUT/prova-generale-$(date +%Y%m%d-%H%M%S)}
mkdir -p "$OUT"
echo "$(hostname), $(date '+%Y-%m-%d %H:%M'), HEAD $(git rev-parse --short HEAD 2>/dev/null); FILES=$FILES NPS=$NPS REPS=$REPS MPIRUNFLAGS=$MPIRUNFLAGS" | tee "$OUT/info.txt"
echo "CONFIGS=$CONFIGS" | tee -a "$OUT/info.txt"
echo "file,np,config,rep,status,families,compositions,useful_s,busy_s" > "$OUT/all.csv"

for f in $FILES; do
	[ -f "pelcrexamples/$f" ] || { echo "no pelcrexamples/$f"; continue; }
	for np in $NPS; do
		d=$OUT/${f%.plcr}-np$np
		echo "== $f NP=$np"
		FILE=$f NP=$np REPS=$REPS MODES=fsink NOGATE=1 LIMIT=$LIMIT MPIRUNFLAGS="$MPIRUNFLAGS" CONFIGS="$CONFIGS" OUT=$d \
			scripts/prova-hold.sh > "$d.log" 2>&1
		[ -f "$d/results.csv" ] || { echo "   no results: $d.log"; continue; }
		# results.csv of prova-hold.sh: 1 config, 2 mode, 4 np, 5 rep, 6 status, 7 families, 8 compositions,
		# 28 busy_s, 31 work_end_s (the useful time in fsink)
		awk -F, -v f="$f" 'NR > 1 && $2 == "fsink" && $5 != "gate" { printf "%s,%s,%s,%s,%s,%s,%s,%s,%s\n", f, $4, $1, $5, $6, $7, $8, $31, $28 }' \
			"$d/results.csv" >> "$OUT/all.csv"
		grep -E 'families:|runs not ok' "$d.log" | sed 's/^/   /'
	done
done

python3 - "$OUT/all.csv" "$CONFIGS" > "$OUT/summary.txt" <<'EOF'
import csv, sys, statistics as st
rows = list(csv.DictReader(open(sys.argv[1])))
configs = [c.split('|')[0] for c in sys.argv[2].split()]
ref = configs[0]
def num(x):
    try: return float(x)
    except: return None
groups = {}
for r in rows:
    u, c = num(r['useful_s']), num(r['compositions'])
    if u is None or c is None or r['status'] not in ('ok', 'OK', ''):
        continue
    groups.setdefault((r['file'], int(r['np']), r['config']), []).append((u, c))
print(f"useful time (median of the runs, s) and time per million compositions; against {ref}: 'better' only if the")
print("median is lower and the slowest run is faster than the fastest run of the reference\n")
print(f"{'term':12s} {'NP':>4s} {'config':10s} {'runs':>4s} {'useful s':>9s} {'min..max':>17s} {'M comp':>8s} {'s/Mcomp':>8s} {'vs ref':>7s}  verdict")
for (f, np) in sorted({(k[0], k[1]) for k in groups}):
    base = groups.get((f, np, ref))
    for c in configs:
        g = groups.get((f, np, c))
        if not g:
            continue
        us = [u for u, _ in g]; cs = [x for _, x in g]
        mu = st.median(us); mc = st.median(cs) / 1e6
        spm = st.median([u / (x / 1e6) for u, x in g if x])
        verdict = ''
        if base and c != ref:
            bu = [u for u, _ in base]
            ratio = mu / st.median(bu)
            verdict = 'better' if (mu < st.median(bu) and max(us) < min(bu)) else ('worse' if (mu > st.median(bu) and min(us) > max(bu)) else 'within the spread')
            vs = f"{100 * (ratio - 1):+.1f}%"
        else:
            vs = ''
        print(f"{f:12s} {np:4d} {c:10s} {len(g):4d} {mu:9.2f} {min(us):8.2f}..{max(us):<8.2f} {mc:8.1f} {spm:8.4f} {vs:>7s}  {verdict}")
    print()
EOF
cat "$OUT/summary.txt"
