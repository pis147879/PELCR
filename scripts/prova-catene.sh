#!/bin/bash
# The full round of tests for the chains of a repeated unary as one letter of the weights (in the sources
# since 2026-12-21; on an older HEAD scripts/patches/catene-unari.patch is applied).  HEAD is copied into a
# temporary directory (git archive), the patch applied there if needed, and built (scripts/test_classes.sh builds gcombustion, shared and crypto); the repository is not
# touched.  Parts, in order (PARTS):
#   nocatene  classes A, B, C of scripts/test_classes.sh with PELCR_RUNS=0: the behaviour of the sources,
#             same build (the reference)
#   catene    the same tests with the chains
#   compare   scripts/test_classes.sh compare nocatene catene: the normal forms, the Result lines and the
#             families must be the same; confronto.txt
#   dd5       class C on dd5.plcr with the chains (C-front and C-local, PELCR_REV=1)
#   dd6       class C-local on dd6.plcr with the chains (PELCR_REV=1)
#
# From the root of PELCR, after git pull, in tmux or with nohup (it takes hours):
#     export MPIRUNFLAGS="--use-hwthread-cpus --map-by hwthread --bind-to hwthread --mca btl_vader_eager_limit 65536 \
#       --mca btl_vader_max_send_size 65536 --mca btl_vader_segment_size 536870912 --mca btl_vader_free_list_max 65536"
#     scripts/prova-catene.sh
# Environment (all optional):
#   PARTS ("nocatene catene compare dd5 dd6")   NPS ("1 2 4 8 16 32 64 128")   STRESS_NPS ("4 8 16 32 64 128")
#   DD5_NPS ("16 32 64 128")   DD6_NPS ("64 128 256")   MAKEHEAD (Makefile.mac on macOS, else Makefile.iulia)
#   KEEPWORK=1 keeps the copy
# Results: OUTPUT/prova-catene/<host>-<date>/: nocatene/, catene/, confronto.txt, dd5/, dd6/ (each with the
# summary.txt and results.csv of scripts/test_classes.sh), info.txt.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
patch=$root/scripts/patches/catene-unari.patch
parts=${PARTS:-nocatene catene compare dd5 dd6}
nps=${NPS:-1 2 4 8 16 32 64 128}
stress_nps=${STRESS_NPS:-4 8 16 32 64 128}
dd5_nps=${DD5_NPS:-16 32 64 128}
dd6_nps=${DD6_NPS:-64 128 256}
makehead=${MAKEHEAD:-$([ "$(uname)" = Darwin ] && echo Makefile.mac || echo Makefile.iulia)}
host=$(hostname -s)
out=$root/OUTPUT/prova-catene/$host-$(date +%Y%m%d-%H%M%S)
mkdir -p "$out"
work=$(mktemp -d "${TMPDIR:-/tmp}/pelcr-catene.XXXXXX")
[ "${KEEPWORK:-0}" = 1 ] || trap 'rm -rf "$work"' EXIT
git -C "$root" archive HEAD | tar -xf - -C "$work"
if grep -q CompressWord "$work/symbolic.c"; then
	applied="(the chains in the sources)"
elif (cd "$work" && git apply "$patch"); then
	applied="+ catene-unari.patch"
else
	echo "catene-unari.patch does not apply to HEAD ($(git -C "$root" rev-parse --short HEAD))"; exit 1
fi
cp "$work/$makehead" "$work/Makefile.head"
mkdir -p "$work/LOGS"
{
	echo "$host, $(date '+%Y-%m-%d %H:%M'), HEAD $(git -C "$root" rev-parse --short HEAD) $applied"
	echo "PARTS=$parts NPS=$nps STRESS_NPS=$stress_nps DD5_NPS=$dd5_nps DD6_NPS=$dd6_nps MAKEHEAD=$makehead"
	echo "MPIRUNFLAGS=${MPIRUNFLAGS:-}"
} > "$out/info.txt"
cat "$out/info.txt"
built=0
nobuild() { if [ $built = 1 ]; then echo 1; else built=1; echo 0; fi; }
for p in $parts; do
	echo "== $p ($(date '+%H:%M'))"
	case $p in
	nocatene)
		(cd "$work" && PELCR_RUNS=0 NOBUILD=$(nobuild) NPS="$nps" STRESS_NPS="$stress_nps" OUT="$out/nocatene" \
			scripts/test_classes.sh > "$out/nocatene.out" 2>&1)
		tail -3 "$out/nocatene/summary.txt" 2>/dev/null ;;
	catene)
		(cd "$work" && PELCR_RUNS=1 NOBUILD=$(nobuild) NPS="$nps" STRESS_NPS="$stress_nps" OUT="$out/catene" \
			scripts/test_classes.sh > "$out/catene.out" 2>&1)
		tail -3 "$out/catene/summary.txt" 2>/dev/null ;;
	compare)
		(cd "$work" && scripts/test_classes.sh compare "$out/nocatene" "$out/catene" > "$out/confronto.txt" 2>&1)
		tail -15 "$out/confronto.txt" ;;
	dd5)
		(cd "$work" && PELCR_RUNS=1 NOBUILD=$(nobuild) CLASSES=C REVS=1 REPS=1 C_FRONT_FILES=dd5.plcr C_FILES=dd5.plcr \
			NPS="$dd5_nps" C_NPS="$dd5_nps" LIMIT=10800 OUT="$out/dd5" scripts/test_classes.sh > "$out/dd5.out" 2>&1)
		tail -12 "$out/dd5/summary.txt" 2>/dev/null ;;
	dd6)
		(cd "$work" && PELCR_RUNS=1 NOBUILD=$(nobuild) CLASSES=C-local REVS=1 C_FRONT_FILES= C_FILES=dd6.plcr \
			C_NPS="$dd6_nps" LIMIT=14400 OUT="$out/dd6" scripts/test_classes.sh > "$out/dd6.out" 2>&1)
		tail -8 "$out/dd6/summary.txt" 2>/dev/null ;;
	*) echo "unknown part $p" ;;
	esac
done
echo "results: $out"
