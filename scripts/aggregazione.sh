#!/bin/bash
# Aggregation of the messages between ranks and placement of the new nodes (experiment of 2026-12-19):
# the same term with the current behaviour and with the PELCR_AGG_* and PELCR_PLACE variants of
# scripts/patches/aggregazione.patch. Every run goes through make bench, with the cold sink as for dd6;
# PELCR_REV=0 gives the same work at every NP, so the times compare the efficiency alone.
#
# From the root of PELCR, after git pull, on iulia:
#     export MPIRUNFLAGS="--bind-to core --map-by core --mca btl_vader_eager_limit 65536 ..."
#     scripts/aggregazione.sh
# HEAD is copied into a temporary directory (git archive) and built there: the repository is not
# touched. On a HEAD before 20 December the patch is applied first; from 20 December LightProcess9 and the
# scan of the timeouts are in the sources (default), and the patch no longer applies and is not needed.
# Results in OUTPUT/aggregazione/<host>-<date>/: one make bench table per
# variant, the logs, and summary.txt (time, compositions, families, MPI messages per composition).
#
# Environment (all optional):
#   TESTFILE  (dd5.plcr)   NPS ("64 128")   LIMIT (3600 s per run)   MAKEHEAD (Makefile.mac on macOS, else Makefile.iulia)
#   PELCR_REV (1)          VARIANTS ("old default tickp placetickp"): the names below, in order
#   KEEPWORK=1 keeps the temporary build
#   COLDFILES=1 writes the final graph of each variant in OUTPUT/.../<variant>/cold (PELCR_COLD_SINK=<dir>,
#               one file per rank: about 1 GB per 20 M cold edges) instead of only counting it
# Variants (environment variables PELCR_AGG_* and PELCR_PLACE*):
#   old      the behaviour before 20 December: LightProcess7, timeouts of 60 local actions per destination
#            checked at every action on all the destinations, every buffer sent at the end of a batch, the
#            new nodes oriented by the order of arrival (PELCR_MIRROR=0)
#   default  no variable: the defaults of the build (from 20 December LightProcess9, scan16 and
#            PELCR_MIRROR=3; with the patch on an older HEAD, the old behaviour)
#   scan16, wait and tickp keep the old placement (PELCR_PLACE=0), as measured on 19 December:
#   scan16   the timeouts checked every 16 actions instead of at every action (scan<k>: every k actions)
#   wait     scan16, and at the end of a batch a buffer is sent only if no local work is left
#   tickp    wait, and the initial timeout multiplied by the number of other ranks (each destination
#            receives about one action every size-1)
#   place    scan16, and the node created by a combustion goes to the rank of one of its two sources
#            (here if one is here), unless the round-robin rank of LightProcess7 is known to have less
#            than half of the local load (PELCR_PLACE=5, PELCR_PLACE_RATIO=50): fewer edges between ranks
#   placetickp  place and tickp together
#   mirror<k>   the defaults and PELCR_MIRROR=k, the orientation of the new nodes (2026-12-20, in the
#               sources with 3 as default; scripts/patches/orientamento.patch on an older HEAD): 0 by
#               the order of arrival, 1 every new node mirrored, 2 at random (PELCR_MIRROR_SEED), 3 by
#               the sides of the node of the fire
#   oldmirror<k> old and PELCR_MIRROR=k
#   onepref<k>  the defaults and PELCR_ONEPREF=k (same patch): which edge the optimization of one removes
#               when both residuals are one; 1 XJ, 2 the edge on the RIGHT of the node of the fire
#   canon       the defaults, PELCR_MIRROR=3 and PELCR_ONEPREF=2: both choices independent of the order
#   anyside     the defaults and PELCR_REV_ANYSIDE=1 (scripts/patches/addrev-lato.patch, applied when it is
#               not in the sources): a unary edge asks its ADDREV from either side of its source and waits
#               for the answer; the source accepts if it holds no ADDREV on its other side
#   oldanyside  old and PELCR_REV_ANYSIDE=1
#   cap<k>      the defaults and PELCR_REV_CAP=k: ADDREV also for B up to k letters (default 8, at most
#               MAXLETTERS/2; with 32 dd4 stops with "weight too long in WeightConcat")
#   catene      the defaults with scripts/patches/catene-unari.patch (2026-12-21, applied when it is not in
#               the sources): a chain of a repeated unary w(i,l) is one letter of the weights, so the weights
#               stay short and the limit on B no longer binds. With the patch every variant of the series is
#               built with it: nocatene (PELCR_RUNS=0) gives the behaviour of the sources in the same build
#   nocatene    PELCR_RUNS=0
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
patch=$root/scripts/patches/aggregazione.patch
testfile=${TESTFILE:-dd5.plcr}
nps=${NPS:-64 128}
limit=${LIMIT:-3600}
makehead=${MAKEHEAD:-$([ "$(uname)" = Darwin ] && echo Makefile.mac || echo Makefile.iulia)}
export PELCR_REV=${PELCR_REV:-1} PELCR_COLD_SINK=count
variants=${VARIANTS:-old default tickp placetickp}
envof() {
	case $1 in
	old) echo "PELCR_PLACE=0 PELCR_AGG_SCAN=1 PELCR_MIRROR=0" ;;
	default) echo "" ;;
	scan[0-9]*) echo "PELCR_PLACE=0 PELCR_AGG_SCAN=${1#scan}" ;;
	wait) echo "PELCR_PLACE=0 PELCR_AGG_SCAN=16 PELCR_AGG_FLUSH=0" ;;
	tickp) echo "PELCR_PLACE=0 PELCR_AGG_SCAN=16 PELCR_AGG_FLUSH=0 PELCR_AGG_TICK_PER_RANK=1" ;;
	place) echo "PELCR_AGG_SCAN=16 PELCR_PLACE=5 PELCR_PLACE_RATIO=50" ;;
	placetickp) echo "PELCR_AGG_SCAN=16 PELCR_AGG_FLUSH=0 PELCR_AGG_TICK_PER_RANK=1 PELCR_PLACE=5 PELCR_PLACE_RATIO=50" ;;
	mirror[0-9]*) echo "PELCR_MIRROR=${1#mirror}" ;;
	oldmirror[0-9]*) echo "PELCR_PLACE=0 PELCR_AGG_SCAN=1 PELCR_MIRROR=${1#oldmirror}" ;;
	onepref[0-9]*) echo "PELCR_ONEPREF=${1#onepref}" ;;
	canon) echo "PELCR_MIRROR=3 PELCR_ONEPREF=2" ;;
	anyside) echo "PELCR_REV_ANYSIDE=1" ;;
	oldanyside) echo "PELCR_PLACE=0 PELCR_AGG_SCAN=1 PELCR_MIRROR=0 PELCR_REV_ANYSIDE=1" ;;
	cap[0-9]*) echo "PELCR_REV_CAP=${1#cap}" ;;
	catene) echo "" ;;
	nocatene) echo "PELCR_RUNS=0" ;;
	*) echo "unknown variant $1" >&2; exit 2 ;;
	esac
}
host=$(hostname -s)
out=$root/OUTPUT/aggregazione/$host-$(date +%Y%m%d-%H%M%S)
mkdir -p "$out"
work=$(mktemp -d "${TMPDIR:-/tmp}/pelcr-agg.XXXXXX")
[ "${KEEPWORK:-0}" = 1 ] || trap 'rm -rf "$work"' EXIT
git -C "$root" archive HEAD | tar -xf - -C "$work"
if grep -q LightProcess9 "$work/distribution.c"; then
	applied="(LightProcess9 and the scan of the timeouts in the sources)"
elif (cd "$work" && git apply "$patch"); then
	applied="+ aggregazione.patch"
else
	echo "the patch does not apply to HEAD ($(git -C "$root" rev-parse --short HEAD))"; exit 1
fi
case " $variants " in
*mirror*|*onepref*|*canon*)
	if grep -q OneRemovesXJ "$work/combustion.c"; then
		:
	elif (cd "$work" && git apply "$root/scripts/patches/orientamento.patch"); then
		applied="$applied + orientamento.patch"
	else
		echo "orientamento.patch does not apply to HEAD"; exit 1
	fi ;;
esac
case " $variants " in
*catene*)
	if grep -q CompressWord "$work/symbolic.c"; then
		:
	elif (cd "$work" && git apply "$root/scripts/patches/catene-unari.patch"); then
		applied="$applied + catene-unari.patch"
	else
		echo "catene-unari.patch does not apply to HEAD"; exit 1
	fi ;;
esac
case " $variants " in
*anyside*)
	if grep -q RevAnySide "$work/rev.c"; then
		:
	elif (cd "$work" && git apply "$root/scripts/patches/addrev-lato.patch"); then
		applied="$applied + addrev-lato.patch"
	else
		echo "addrev-lato.patch does not apply to HEAD"; exit 1
	fi ;;
esac
cp "$work/$makehead" "$work/Makefile.head"
mkdir -p "$work/LOGS"
(cd "$work" && make gcombustion > "$out/build.log" 2>&1) || { echo "build failed: $out/build.log"; exit 1; }
{
	echo "$host, $(date '+%Y-%m-%d %H:%M'), HEAD $(git -C "$root" rev-parse --short HEAD) $applied"
	echo "TESTFILE=$testfile NPS=$nps PELCR_REV=$PELCR_REV PELCR_COLD_SINK=count LIMIT=$limit MPIRUNFLAGS=${MPIRUNFLAGS:-}"
} > "$out/info.txt"
cat "$out/info.txt"
for v in $variants; do
	vars=$(envof "$v")
	echo "== $v ($vars)"
	if [ "${COLDFILES:-0}" = 1 ]; then
		mkdir -p "$out/$v/cold"
		vars="$vars PELCR_COLD_SINK=$out/$v/cold"
	fi
	(cd "$work" && env ${vars:+$vars} make --no-print-directory bench TESTFILE="$testfile" NPS="$nps" LIMIT="$limit" \
		OUTDIR="$out/$v") < /dev/null | tee "$out/$v.out"
done
name=$(basename "$testfile" .plcr)
{
	cat "$out/info.txt"
	printf '\n%-10s %5s %-12s %9s %15s %7s %10s %10s %10s %9s\n' variant NP status elapsed_s compositions family remote/comp msg/comp act/msg max/mean
	for v in $variants; do
		rec=$out/$v/bench/$name.rec
		[ -f "$rec" ] || continue
		while read -r np t0 t1 c n f st; do
			log=$out/$v/bench/$name-np$np.log
			m=$(awk '/SEND TO/ { for (i = 1; i <= NF; i++) { if ($i == "physical") { x = $(i + 3); gsub(",", "", x); ph += x }
				if ($i == "applicative") { x = $(i + 3); gsub(",", "", x); ap += x } } }
				/edge compositions/ { n++; s += $NF; if ($NF > mx) mx = $NF }
				END { printf "%s %s %s", ph + 0, ap + 0, (n && s ? mx / (s / n) : 0) }' "$log" 2>/dev/null)
			set -- $m
			awk -v v="$v" -v np="$np" -v st="$st" -v e="$(echo "$t1 - $t0" | bc)" -v c="$c" -v f="$f" -v ph="$1" -v ap="$2" -v b="$3" \
				'BEGIN { printf "%-10s %5d %-12s %9.1f %15d %7s %10.2f %10.3f %10.1f %9.2f\n", v, np, st, e, c, f, (c > 0 ? ap / c : 0), (c > 0 ? ph / c : 0), (ph > 0 ? ap / ph : 0), b }'
		done < "$rec"
	done
} > "$out/summary.txt"
echo; cat "$out/summary.txt"
echo "results: $out"
