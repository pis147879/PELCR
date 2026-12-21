#!/bin/bash
# The step viewer for any term (agents/visore/LEGGIMI.md). Launched by the Makefile:
#   make visore FILE=dd2.plcr                         one run, the defaults (PELCR_REV=1)
#   make visore FILE=dd2.plcr A='PELCR_MIRROR=0' B=   two runs: A with PELCR_MIRROR=0, B with the defaults
#   make visore FILE=lean/dd2.lean                    a file in the syntax of Lean 4
#   make visore EXPR='(\x.(x)x)\y.y'   or   LEANEXPR='(fun x => x x) (fun y => y)'
#   FIRES=N     stop each run after N compositions (big terms: the dump has the whole graph at every step)
#   PATCHES='scripts/patches/x.patch ...'   applied to the sources before visore.patch (an experiment)
#   TITLE='...' the title of the page; NAME=... the name of the page (default: the term and the runs)
# A and B are lists of environment variables, as in aggregazione.sh; PELCR_REV=1 unless they say
# otherwise. The sources are HEAD (git archive) with visore.patch, built once in a folder outside the
# repository (git apply inside it would skip the files: VISOREBUILD, default $TMPDIR/pelcr-visore), made
# again when HEAD, the patches or Makefile.head change; the page goes to
# OUTPUT/visore/<name>.html, the dumps are deleted (KEEP=1 keeps them, gzipped).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
here=$root/agents/visore
out=$root/OUTPUT/visore
mkdir -p "$out"
FILE=${FILE:-} EXPR=${EXPR:-} LEANEXPR=${LEANEXPR:-} FIRES=${FIRES:-0} PATCHES=${PATCHES:-}
if [ -z "$FILE$EXPR$LEANEXPR" ]; then
	echo "usage: make visore FILE=dd2.plcr [A='PELCR_MIRROR=0'] [B=] [FIRES=N] [PATCHES=...] (see agents/visore/LEGGIMI.md)"; exit 2
fi
# a file given as a path from the root of the repository is passed as an absolute path
if [ -n "$FILE" ] && [ -f "$root/$FILE" ]; then FILE=$root/$FILE; fi

# ---- the build: HEAD + PATCHES + visore.patch, once -------------------------------------------------
[ -f "$root/Makefile.head" ] || { echo "Makefile.head is missing in $root (the configuration of this machine)"; exit 2; }
key=$( { git -C "$root" rev-parse HEAD; for p in $PATCHES "$here/visore.patch" "$root/Makefile.head"; do
	q=$p; [ -f "$q" ] || q=$root/$p; cat "$q"; done; } | (shasum 2>/dev/null || sha1sum) | cut -c1-12)
build=${VISOREBUILD:-${TMPDIR:-/tmp}/pelcr-visore-$(id -u)}
if [ "$(cat "$build/.key" 2>/dev/null)" != "$key" ]; then
	echo "visore: building HEAD $(git -C "$root" rev-parse --short HEAD)${PATCHES:+ + $PATCHES} + visore.patch in $build"
	rm -rf "$build"; mkdir -p "$build"
	case "$(cd "$build" && pwd)/" in "$root"/*) echo "visore: the build folder must be outside the repository"; exit 2;; esac
	git -C "$root" archive HEAD | tar -xf - -C "$build"
	cp "$root/Makefile.head" "$build/"
	for p in $PATCHES; do
		q=$p; [ -f "$q" ] || q=$root/$p
		(cd "$build" && git apply "$q") || { echo "visore: $p does not apply to HEAD"; rm -rf "$build"; exit 1; }
	done
	(cd "$build" && git apply "$here/visore.patch") || { echo "visore: visore.patch does not apply (on HEAD${PATCHES:+ + $PATCHES})"; rm -rf "$build"; exit 1; }
	mkdir -p "$build/LOGS"
	(cd "$build" && make gcombustion > build.log 2>&1) || { echo "visore: the build failed, see $build/build.log"; tail -20 "$build/build.log"; exit 1; }
	echo "$key" > "$build/.key"
fi

# ---- the runs -------------------------------------------------------------------------------------------
term=$( if [ -n "$FILE" ]; then basename "${FILE%.*}"; elif [ -n "$EXPR" ]; then echo term; else echo leanterm; fi )
slug() { printf '%s' "$1" | sed 's/PELCR_//g' | tr -c 'A-Za-z0-9_.-' '-' | sed 's/--*/-/g; s/^-//; s/-$//'; }
specs=()
if [ "${A+set}" = set ] && [ "${B+set}" = set ]; then specs=("$A" "$B")
elif [ "${A+set}" = set ]; then specs=("$A")
elif [ "${B+set}" = set ]; then specs=("$B")
else specs=(""); fi
name=${NAME:-$term$(for p in $PATCHES; do printf -- '-%s' "$(basename "${p%.patch}")"; done)$(for s in "${specs[@]}"; do printf -- '-%s' "$(slug "${s:-default}")"; done)}
args=()
labels=()
for i in "${!specs[@]}"; do
	s=${specs[$i]}
	dump=$out/$name-$i.jsonl
	rm -f "$dump"
	echo "visore: run $((i + 1)) of ${#specs[@]}: ${s:-the defaults} (PELCR_REV=1 unless set)"
	( cd "$build" && env -u PELCR_COLD_SINK PELCR_REV=1 $s PELCR_STEPDUMP="$dump" \
	    make --no-print-directory run FILE="$FILE" EXPR="$EXPR" LEANEXPR="$LEANEXPR" FIRES="$FIRES" NP=1 \
	    RUNDIR="$out/run" ) | grep -a -E 'edge compositions|family reductions|elapsed' || true
	[ -s "$dump" ] || { echo "visore: no dump from run $((i + 1)), see $out/run/"; exit 1; }
	args+=("$dump" "${s:-defaults}")
	labels+=("${s:-defaults}")
done
what=$( if [ -n "$FILE" ]; then basename "$FILE"; elif [ -n "$EXPR" ]; then echo "$EXPR"; else echo "$LEANEXPR"; fi )
title=${TITLE:-"$what${PATCHES:+ (+ $PATCHES)}, 1 rank: $(IFS='|'; echo "${labels[*]}" | sed 's/|/ contro /')"}
python3 "$here/build_viewer.py" "$out/$name.html" "$title" "${args[@]}"
for i in "${!specs[@]}"; do
	if [ "${KEEP:-0}" = 1 ]; then gzip -f "$out/$name-$i.jsonl"; else rm -f "$out/$name-$i.jsonl"; fi
done
echo "visore: $out/$name.html ($(du -h "$out/$name.html" | cut -f1))"
