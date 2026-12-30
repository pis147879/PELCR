#!/bin/bash
# BOHM 1.1 (Asperti et al., the Bologna Optimal Higher-order Machine) on the terms compared with PELCR,
# reproducible from nothing: clone https://github.com/asperti/BOHM1.1, check out BOHM_REF, build, run each
# term with the statistics on, and write one CSV row per term.  This is how the comparison of 2026-12-12
# (agents/MEMORY.md, "Confronti con BOHM, HVM4 e HVM2/Bend") was made, in the cloud workspace, with the
# checkout in /tmp/bohm/src.
#
# BOHM reduces to the weak head normal form: dd-n alone stops after 19 interactions with #<function>.  The
# terms are forced with I I (dd-n I I); their families are those of PELCR on the normal form of dd-n plus
# n + 2 (dd2..dd6: 18, 39, 78, 141, 234).
#
# Usage (from the root of the PELCR repository, or anywhere):
#   scripts/run_bohm.sh                      the default terms: dd2..dd6 I I and 2 2 2 2 I I
#   TERMS="dd2II dd3II" scripts/run_bohm.sh  a subset; a term is dd<n>II (n = 2..8), 2222II, or raw:<BOHM term>
#   TERMS="dd2II; raw:(three three I I)" ... separate with ';' when a raw term has spaces (BOHM syntax:
#   applications always in parentheses, left associative; definitions delta I two..six are loaded)
# Variables (default): BOHM_DIR ($HOME/opt/BOHM1.1)  BOHM_REF (52d826a)  LIMIT (120 s for a term, with timeout)
#   OUT (OUTPUT/bohm/<host>-<date>, with -nosafe when NOSAFE=1)  CC (gcc).
#   NOSAFE (0): 1 builds a copy in $BOHM_DIR-nosafe where lo_redex never applies the safe operators
#   (Asperti-Chroboczek): two consecutive control operators are no longer merged into one with the sum of
#   their levels, and a safe operator of level 0 is no longer erased.  Same terms, same statistics: the
#   difference shows what the safe operators give to BOHM (agents/MEMORY.md, 2026-12-30).  Needs git, make, a C compiler, flex and bison (-ll -ly).
# Output: $OUT/results.csv (term, interactions, APP-LAMBDA redexes = families, fan interactions,
#   optimization rules, unsafe rules, max index, max nodes, BOHM reduction time, wall s, peak RSS MB, status)
#   and $OUT/<term>.log.  Every command is printed before it runs.

set -u
BOHM_DIR=${BOHM_DIR:-$HOME/opt/BOHM1.1}
BOHM_REF=${BOHM_REF:-52d826a}
LIMIT=${LIMIT:-120}
CC=${CC:-gcc}
HOST=$(hostname -s 2>/dev/null || hostname)
NOSAFE=${NOSAFE:-0}
SUFFIX=; [ "$NOSAFE" = 1 ] && SUFFIX=-nosafe
OUT=${OUT:-OUTPUT/bohm/$HOST-$(date +%Y%m%d-%H%M%S)$SUFFIX}
TERMS=${TERMS:-dd2II dd3II dd4II dd5II dd6II 2222II}

cmd() { printf '[BOHM CMD]'; printf ' %q' "$@"; printf '\n'; }
# GNU time gives wall time and peak RSS (Linux); without it (macOS) only BOHM's own reduction time
TIMEV=(); /usr/bin/time -v true > /dev/null 2>&1 && TIMEV=(/usr/bin/time -v)
TO=(); if command -v timeout > /dev/null; then TO=(timeout "$LIMIT"); elif command -v gtimeout > /dev/null; then TO=(gtimeout "$LIMIT"); fi
run() { cmd "$@"; "$@"; }

if [ ! -d "$BOHM_DIR/.git" ]; then
	mkdir -p "$(dirname "$BOHM_DIR")"
	run git clone https://github.com/asperti/BOHM1.1 "$BOHM_DIR" || exit 2
fi
run git -C "$BOHM_DIR" checkout -q "$BOHM_REF" || exit 2
# -fcommon: the sources define the same globals in several files (needed by gcc 10 and later);
# -w: the 1990s sources give many warnings.  The target bohm does not run the example of make all.
run make -C "$BOHM_DIR" CC="$CC" CFLAGS="-O2 -w -fcommon" bohm > /dev/null || exit 2
B=$BOHM_DIR/bohm
if [ "$NOSAFE" = 1 ]; then
	NS_DIR=$BOHM_DIR-nosafe
	run rm -rf "$NS_DIR"
	run cp -R "$BOHM_DIR" "$NS_DIR"
	# the two places of lo_redex (reducer.c) guarded by num_safe: the erasure of a TRIANGLE of level 0 and
	# the merge of temp with next; a constant 0 in front of each condition turns them off
	NSPATCH='s/while \(temp->name == TRIANGLE && temp->nlevel\[1\] == 0/while (0 && temp->name == TRIANGLE && temp->nlevel[1] == 0/;
		s/if\s*\n(\s*)\(\(temp->name == TRIANGLE \|\| temp->name == FAN \|\|/if\n$1(0 && (temp->name == TRIANGLE || temp->name == FAN ||/'
	cmd perl -0pi -e "$NSPATCH" "$NS_DIR/reducer.c"
	perl -0pi -e "$NSPATCH" "$NS_DIR/reducer.c" || exit 2
	[ "$(grep -c '(0 && ' "$NS_DIR/reducer.c")" = 2 ] || { echo "NOSAFE: reducer.c of $BOHM_REF not as expected"; exit 2; }
	run make -C "$NS_DIR" CC="$CC" CFLAGS="-O2 -w -fcommon" bohm > /dev/null || exit 2
	B=$NS_DIR/bohm
fi
mkdir -p "$OUT"
{
	echo "$HOST, $(date '+%Y-%m-%d %H:%M'), BOHM $(git -C "$BOHM_DIR" rev-parse --short HEAD), $($CC --version | head -1)"
	echo "TERMS=$TERMS LIMIT=$LIMIT NOSAFE=$NOSAFE"
} | tee "$OUT/info.txt"

DEFS='def delta = \x.(x x);;
def I = \x.x;;
def two = \f.\x.(f (f x));;
def three = \f.\x.(f (f (f x)));;
def four = \f.\x.(f (f (f (f x))));;
def five = \f.\x.(f (f (f (f (f x)))));;
def six = \f.\x.(f (f (f (f (f (f x))))));;'

DEFS="$DEFS
def seven = \\f.\\x.(f (f (f (f (f (f (f x)))))));;
def eight = \\f.\\x.(f (f (f (f (f (f (f (f x))))))));;"

term_of() {
	case "$1" in
	dd2II) echo "((delta (delta two)) I I)" ;;
	dd3II) echo "((delta (delta three)) I I)" ;;
	dd4II) echo "((delta (delta four)) I I)" ;;
	dd5II) echo "((delta (delta five)) I I)" ;;
	dd6II) echo "((delta (delta six)) I I)" ;;
	dd7II) echo "((delta (delta seven)) I I)" ;;
	dd8II) echo "((delta (delta eight)) I I)" ;;
	dd7II) echo "((delta (delta (\\f.\\x.(f (f (f (f (f (f (f x))))))))) I I)" ;;
	dd8II) echo "((delta (delta (\\f.\\x.(f (f (f (f (f (f (f (f x)))))))))) I I)" ;;
	2222II) echo "(two two two two I I)" ;;
	raw:*) echo "${1#raw:}" ;;
	*) return 1 ;;
	esac
}

echo "term,interactions,families,fan_interactions,optimization_rules,unsafe_rules,max_index,max_nodes,bohm_time_s,wall_s,peak_rss_mb,status,result" > "$OUT/results.csv"
# terms separated by spaces, or by ';' when a raw term contains spaces
if [[ $TERMS == *';'* ]]; then IFS=';' read -ra TL <<< "$TERMS"; else read -ra TL <<< "$TERMS"; fi
for t in "${TL[@]}"; do
	t=$(echo "$t" | sed 's/^ *//; s/ *$//')
	[ -n "$t" ] || continue
	bt=$(term_of "$t") || { echo "unknown term $t"; continue; }
	name=$(echo "$t" | tr -c 'A-Za-z0-9_\n-' '_' | cut -c1-60)
	# #info "yyyy" answers yes to the four menus of statistics in batch mode (README of BOHM: #info;;)
	printf '#info "yyyy";;\n%s\n%s;;\n#quit;;\n' "$DEFS" "$bt" > "$OUT/$name.in"
	echo "[BOHM CMD] ${TO[*]} ${TIMEV[*]} $B < $OUT/$name.in"
	${TO[@]+"${TO[@]}"} ${TIMEV[@]+"${TIMEV[@]}"} "$B" < "$OUT/$name.in" > "$OUT/$name.log" 2>&1
	rc=$?
	awk -v t="$t" -v rc="$rc" '
		/Total number of interactions:/ { it = $NF } /APP-LAMBDA redexes:/ { fam = $NF }
		/^FAN-Interactions:/ { split($0, x, ":"); fan = x[2] } /^Optimization-Rules:/ { split($0, x, ":"); opt = x[2] }
		/^Unsafe-Rules:/ { split($0, x, ":"); uns = x[2] } /^Max index:/ { split($0, x, ":"); mi = x[2] }
		/Max. number of nodes seen/ { mn = $NF } /Reduction done in/ { split($4, x, ":"); split($5, y, ":"); bt = x[1] + y[1] }
		/Elapsed \(wall clock\)/ { n = split($NF, w, ":"); wall = (n == 3) ? w[1] * 3600 + w[2] * 60 + w[3] : w[1] * 60 + w[2] }
		/Maximum resident set size/ { rss = int($NF / 1024) }
		/^ +[^ ]/ && !/:/ && res == "" { res = $1 }
		END { st = (rc == 0 && it != "") ? "ok" : ((rc == 124) ? "timeout" : "exit " rc)
		      printf "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n", t, it, fam, fan, opt, uns, mi, mn, bt, wall, rss, st, res }' \
		"$OUT/$name.log" | tee -a "$OUT/results.csv"
done
echo "results: $OUT/results.csv"
