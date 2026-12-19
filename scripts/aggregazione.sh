#!/bin/bash
# Aggregation of the messages between ranks (experiment of 2026-12-19): the same term with the current
# aggregation and with the PELCR_AGG_* variants of scripts/patches/aggregazione.patch. Every run goes
# through make bench, with ADDREV and the cold sink as for dd6.
#
# From the root of PELCR, after git pull, on iulia:
#     export MPIRUNFLAGS="--bind-to core --map-by core --mca btl_vader_eager_limit 65536 ..."
#     scripts/aggregazione.sh
# HEAD is copied into a temporary directory (git archive), the patch is applied and built there: the
# repository is not touched. Results in OUTPUT/aggregazione/<host>-<date>/: one make bench table per
# variant, the logs, and summary.txt (time, compositions, families, MPI messages per composition).
#
# Environment (all optional):
#   TESTFILE  (dd5.plcr)   NPS ("64 128")   LIMIT (3600 s per run)   MAKEHEAD (Makefile.iulia)
#   PELCR_REV (1)          VARIANTS ("default scan16 wait tickp"): the names below, in order
#   KEEPWORK=1 keeps the temporary build
# Variants (the patch reads PELCR_AGG_*; without them it behaves as HEAD):
#   default  the aggregation of today: timeout 60 local actions per destination, checked at every action
#            on all the destinations, every buffer sent at the end of each batch of 1000 actions
#   scan16   the timeouts checked every 16 actions instead of at every action
#   wait     scan16, and at the end of a batch a buffer is sent only if no local work is left
#   tickp    wait, and the initial timeout multiplied by the number of other ranks (each destination
#            receives about one action every size-1)
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
patch=$root/scripts/patches/aggregazione.patch
testfile=${TESTFILE:-dd5.plcr}
nps=${NPS:-64 128}
limit=${LIMIT:-3600}
makehead=${MAKEHEAD:-Makefile.iulia}
export PELCR_REV=${PELCR_REV:-1} PELCR_COLD_SINK=count
variants=${VARIANTS:-default scan16 wait tickp}
envof() {
	case $1 in
	default) echo "PELCR_AGG_SCAN=1" ;;
	scan16) echo "PELCR_AGG_SCAN=16" ;;
	wait) echo "PELCR_AGG_SCAN=16 PELCR_AGG_FLUSH=0" ;;
	tickp) echo "PELCR_AGG_SCAN=16 PELCR_AGG_FLUSH=0 PELCR_AGG_TICK_PER_RANK=1" ;;
	*) echo "unknown variant $1" >&2; exit 2 ;;
	esac
}
host=$(hostname -s)
out=$root/OUTPUT/aggregazione/$host-$(date +%Y%m%d-%H%M)
mkdir -p "$out"
work=$(mktemp -d "${TMPDIR:-/tmp}/pelcr-agg.XXXXXX")
[ "${KEEPWORK:-0}" = 1 ] || trap 'rm -rf "$work"' EXIT
git -C "$root" archive HEAD | tar -xf - -C "$work"
(cd "$work" && git apply "$patch") || { echo "the patch does not apply to HEAD ($(git -C "$root" rev-parse --short HEAD))"; exit 1; }
cp "$work/$makehead" "$work/Makefile.head"
mkdir -p "$work/LOGS"
(cd "$work" && make gcombustion > "$out/build.log" 2>&1) || { echo "build failed: $out/build.log"; exit 1; }
{
	echo "$host, $(date '+%Y-%m-%d %H:%M'), HEAD $(git -C "$root" rev-parse --short HEAD) + aggregazione.patch"
	echo "TESTFILE=$testfile NPS=$nps PELCR_REV=$PELCR_REV PELCR_COLD_SINK=count LIMIT=$limit MPIRUNFLAGS=${MPIRUNFLAGS:-}"
} > "$out/info.txt"
cat "$out/info.txt"
for v in $variants; do
	vars=$(envof "$v")
	echo "== $v ($vars)"
	(cd "$work" && env $vars make --no-print-directory bench TESTFILE="$testfile" NPS="$nps" LIMIT="$limit" \
		OUTDIR="$out/$v") < /dev/null | tee "$out/$v.out"
done
name=$(basename "$testfile" .plcr)
{
	cat "$out/info.txt"
	printf '\n%-8s %5s %-12s %9s %15s %7s %10s %10s\n' variant NP status elapsed_s compositions family msg/comp act/msg
	for v in $variants; do
		rec=$out/$v/bench/$name.rec
		[ -f "$rec" ] || continue
		while read -r np t0 t1 c n f st; do
			log=$out/$v/bench/$name-np$np.log
			m=$(awk '/SEND TO/ { for (i = 1; i <= NF; i++) { if ($i == "physical") { x = $(i + 3); gsub(",", "", x); ph += x }
				if ($i == "applicative") { x = $(i + 3); gsub(",", "", x); ap += x } } }
				END { printf "%s %s", ph + 0, ap + 0 }' "$log" 2>/dev/null)
			set -- $m
			awk -v v="$v" -v np="$np" -v st="$st" -v e="$(echo "$t1 - $t0" | bc)" -v c="$c" -v f="$f" -v ph="$1" -v ap="$2" \
				'BEGIN { printf "%-8s %5d %-12s %9.1f %15d %7s %10.3f %10.1f\n", v, np, st, e, c, f, (c > 0 ? ph / c : 0), (ph > 0 ? ap / ph : 0) }'
		done < "$rec"
	done
} > "$out/summary.txt"
echo; cat "$out/summary.txt"
echo "results: $out"
