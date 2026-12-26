#!/usr/bin/env bash
# Compare the pre-frontend/backend implementation with the current one.
# The baseline is archived into a temporary directory; no branch or worktree is changed.
set -u

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
EXAMPLES_DIR="${EXAMPLES_DIR:-$ROOT_DIR/pelcrexamples}"
OUT_DIR="${OUT_DIR:-$ROOT_DIR/LOGS/architecture-compare-$(date +%Y%m%d-%H%M%S)}"
BASELINE_REF="${BASELINE_REF:-2978254^}"
TIMEOUT="${TIMEOUT:-100}"
TIMEOUT_KILL_AFTER="${TIMEOUT_KILL_AFTER:-10}"
BASELINE_NP="${BASELINE_NP:-256}"
WORKERS="${WORKERS:-1}"
BACKEND_NP="${BACKEND_NP:-256}"
SINK_MODE="${SINK_MODE:-fsink}"
GMP_EXE="${GMP_EXE:-}"
GMP_SHARED="${GMP_SHARED:-}"
MACHINE="${MACHINE:-$(hostname -s 2>/dev/null || hostname)}"
PELCR_REV="${PELCR_REV:-1}"
PELCR_RUNS="${PELCR_RUNS:-1}"
DD6_GATE_NP="${DD6_GATE_NP:-$BACKEND_NP}"
DD6_GATE_TIMEOUT="${DD6_GATE_TIMEOUT:-120}"
DD6_GATE_MAX_SECONDS="${DD6_GATE_MAX_SECONDS:-110}"
SKIP_DD6_GATE="${SKIP_DD6_GATE:-0}"
BACKEND_GATE_TIMEOUT="${BACKEND_GATE_TIMEOUT:-120}"
BACKEND_GATE_MAX_SECONDS="${BACKEND_GATE_MAX_SECONDS:-110}"
SKIP_BACKEND_DD6_GATE="${SKIP_BACKEND_DD6_GATE:-0}"

print_cmd() {
  printf '[PELCR CMD]'
  printf ' %q' "$@"
  printf '\n'
}
MPIRUNFLAGS="${MPIRUNFLAGS:---use-hwthread-cpus --map-by hwthread --bind-to hwthread --mca btl_vader_eager_limit 65536 --mca btl_vader_max_send_size 65536 --mca btl_vader_segment_size 536870912 --mca btl_vader_free_list_max 65536}"

BASELINE_DIR="$OUT_DIR/baseline-checkout"
BASELINE_SUMMARY="$OUT_DIR/baseline.csv"
CURRENT_DIR="$OUT_DIR/current"
COMPARE="$OUT_DIR/comparison.csv"

mkdir -p "$OUT_DIR"
case "$OUT_DIR" in
  /*) ;;
  *) OUT_DIR="$ROOT_DIR/$OUT_DIR" ;;
esac
BASELINE_DIR="$OUT_DIR/baseline-checkout"
BASELINE_SUMMARY="$OUT_DIR/baseline.csv"
CURRENT_DIR="$OUT_DIR/current"
COMPARE="$OUT_DIR/comparison.csv"
printf 'baseline_ref=%s\ntimeout=%s\nbaseline_np=%s\nbackend_np=%s\nworkers=%s\nPELCR_REV=%s\nPELCR_RUNS=%s\nmachine=%s\n' \
  "$BASELINE_REF" "$TIMEOUT" "$BASELINE_NP" "$BACKEND_NP" "$WORKERS" "$PELCR_REV" "$PELCR_RUNS" "$MACHINE" > "$OUT_DIR/info.txt"

case "$BASELINE_NP:$BACKEND_NP:$WORKERS" in
  *[!0-9:]*|*::*|0:*|*:0:*|*:0) echo 'NP and WORKERS must be positive integers' >&2; exit 2;;
esac
[ -x "$ROOT_DIR/build/combustion.linux" ] || { echo "missing current executable: $ROOT_DIR/build/combustion.linux" >&2; exit 1; }

run_dd6_gate() {
  local gate_dir="$OUT_DIR/dd6-gate" summary row status elapsed
  mkdir -p "$gate_dir"
  print_cmd env PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" PELCR_COLD_SINK=count make --no-print-directory bench TESTFILE=dd6.plcr NPS="$DD6_GATE_NP" LIMIT="$DD6_GATE_TIMEOUT" OUTDIR="$gate_dir"
  (cd "$ROOT_DIR" && env PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" PELCR_COLD_SINK=count \
    make --no-print-directory bench TESTFILE=dd6.plcr NPS="$DD6_GATE_NP" LIMIT="$DD6_GATE_TIMEOUT" OUTDIR="$gate_dir") \
    > "$gate_dir/bench.log" 2>&1 || true
  summary="$gate_dir/bench-dd6.txt"
  row="$(awk -v np="$DD6_GATE_NP" '$1 == np { print; exit }' "$summary" 2>/dev/null)"
  status="$(awk '{ print $2 }' <<< "$row")"
  elapsed="$(awk '{ print $3 }' <<< "$row")"
  printf 'np=%s,status=%s,elapsed_seconds=%s,max_seconds=%s\n' "$DD6_GATE_NP" "$status" "$elapsed" "$DD6_GATE_MAX_SECONDS" \
    > "$gate_dir/result.txt"
  [ "$status" = completed ] || return 1
  awk -v elapsed="$elapsed" -v max="$DD6_GATE_MAX_SECONDS" 'BEGIN { exit !(elapsed <= max) }'
}

run_dd6_backend_gate() {
  local gate_dir="$OUT_DIR/dd6-backend-gate" summary row status elapsed
  mkdir -p "$gate_dir"
  print_cmd env ONLY_FILE=dd6.plcr EXAMPLES_DIR="$EXAMPLES_DIR" OUT_DIR="$gate_dir/run" \
    WORKERS=1 BACKEND_NP="$BACKEND_NP" TIMEOUT="$BACKEND_GATE_TIMEOUT" SINK_MODE=fsink \
    PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" bash scripts/run_pelcr_examples_backend.sh
  (cd "$ROOT_DIR" && env ONLY_FILE=dd6.plcr EXAMPLES_DIR="$EXAMPLES_DIR" OUT_DIR="$gate_dir/run" \
    WORKERS=1 BACKEND_NP="$BACKEND_NP" TIMEOUT="$BACKEND_GATE_TIMEOUT" SINK_MODE=fsink \
    PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" bash scripts/run_pelcr_examples_backend.sh) \
    > "$gate_dir/run.log" 2>&1 || true
  summary="$gate_dir/run/summary.csv"
  row="$(awk -F, '$1 == "dd6.plcr" { print; exit }' "$summary" 2>/dev/null)"
  status="$(awk -F, '{ print $6 }' <<< "$row")"
  elapsed="$(awk -F, '{ print $7 }' <<< "$row")"
  printf 'np=%s,status=%s,elapsed_seconds=%s,max_seconds=%s,sink=PELCR_FRONTEND_SINK=count\n' \
    "$BACKEND_NP" "$status" "$elapsed" "$BACKEND_GATE_MAX_SECONDS" > "$gate_dir/result.txt"
  [ "$status" = ok ] || return 1
  awk -v elapsed="$elapsed" -v max="$BACKEND_GATE_MAX_SECONDS" 'BEGIN { exit !(elapsed <= max) }'
}

if [ "$SKIP_BACKEND_DD6_GATE" != 1 ]; then
  echo "Running dd6 backend gate at NP=$BACKEND_NP (limit ${BACKEND_GATE_MAX_SECONDS}s, frontend sink count)"
  if ! run_dd6_backend_gate; then
    echo "dd6 backend gate failed or exceeded ${BACKEND_GATE_MAX_SECONDS}s; full battery not started" >&2
    exit 3
  fi
fi
if [ "$SKIP_DD6_GATE" != 1 ]; then
  echo "Running dd6 local reference gate at NP=$DD6_GATE_NP (limit ${DD6_GATE_MAX_SECONDS}s)"
  if ! run_dd6_gate; then
    echo "dd6 local reference gate failed or exceeded ${DD6_GATE_MAX_SECONDS}s; full battery not started" >&2
    exit 3
  fi
fi

needs_direct() {
  local file="$1"
  grep -Eq '(^|[^[:alnum:]_])#(uselib|use|include|xcall)([^[:alnum:]_]|$)' "$file" && return 0
  grep -Eq '(^|[^[:alnum:]_])xfunction[[:space:]]*\(' "$file" && return 0
  grep -Eq '(^|[^[:alnum:]_])(not|Not|succ|Succ|pred|Pred|iszero|add|Add|mult|Mult|and|And|or|Or)[[:space:]]*\(' "$file" && return 0
  grep -Eq '(^|[^[:alnum:]_])[>][[:space:]]*\(' "$file" && return 0
  return 1
}

family_sum() { awk '/family reductions/ { f += $NF } END { print f + 0 }' "$1" 2>/dev/null; }

is_problematic() {
  case "$(basename "$1")" in
    2dd4.plcr|dd5.plcr|dd6.plcr|difficult.plcr|fact.plcr|kdd.plcr|matrixnew.plcr) return 0;;
    *) return 1;;
  esac
}

printf 'file,machine,mode,np,status,real_seconds,family_sum,log\n' > "$BASELINE_SUMMARY"

echo "Archiving baseline $BASELINE_REF"
mkdir -p "$BASELINE_DIR"
git -C "$ROOT_DIR" archive "$BASELINE_REF" | tar -x -C "$BASELINE_DIR"
[ -e "$BASELINE_DIR/Makefile.head" ] || ln -s Makefile.iulia "$BASELINE_DIR/Makefile.head"
echo "Building baseline in $BASELINE_DIR"
(cd "$BASELINE_DIR" && make --no-print-directory gcombustion shared) > "$OUT_DIR/baseline-build.log" 2>&1 || {
  echo "baseline build failed; see $OUT_DIR/baseline-build.log" >&2
  exit 1
}
BASELINE_EXE="$BASELINE_DIR/build/combustion.linux"
[ -x "$BASELINE_EXE" ] || { echo "missing baseline executable: $BASELINE_EXE" >&2; exit 1; }

run_baseline() {
  local file="$1" base dir log start end rc status np mpi_input mode
  base="$(basename "$file" .plcr)"
  dir="$OUT_DIR/baseline-runs/$base"
  log="$dir/$base.log"
  mkdir -p "$dir"
  np="$BASELINE_NP"
  mode=baseline
  if needs_direct "$file"; then
    np=1
    mode=baseline-ffi
  fi
  start="$(date +%s.%N)"
  mpi_input="#setdir \"pelcrexamples\" ; #open \"$(basename "$file")\""
  print_cmd cd "$BASELINE_DIR" '&&' printf '%s\n' "$mpi_input" '|' timeout -k "$TIMEOUT_KILL_AFTER" "$TIMEOUT" mpirun $MPIRUNFLAGS -np "$np" "$BASELINE_EXE" -- -loop 1
  (cd "$BASELINE_DIR" && printf '%s\n' "$mpi_input" | timeout -k "$TIMEOUT_KILL_AFTER" "$TIMEOUT" \
    mpirun $MPIRUNFLAGS -np "$np" "$BASELINE_EXE" -- -loop 1) > "$log" 2>&1
  rc="$?"
  end="$(date +%s.%N)"
  status=ok
  [ "$rc" -eq 124 ] && status=TIMEOUT
  [ "$rc" -ne 0 ] && [ "$rc" -ne 124 ] && status="FAIL:$rc"
  printf '%s,%s,%s,%s,%s,%.2f,%s,%s\n' "$base.plcr" "$MACHINE" "$mode" "$np" "$status" \
    "$(awk -v a="$start" -v b="$end" 'BEGIN { printf "%.2f", b-a }')" "$(family_sum "$log")" "$log" >> "$BASELINE_SUMMARY"
}

echo "Running baseline battery"
ordered_files=()
for file in "$EXAMPLES_DIR"/*.plcr; do [ -f "$file" ] && ! is_problematic "$file" && ordered_files+=("$file"); done
for file in "$EXAMPLES_DIR"/*.plcr; do [ -f "$file" ] && is_problematic "$file" && ordered_files+=("$file"); done
for file in "${ordered_files[@]}"; do run_baseline "$file"; done

echo "Running current frontend/backend battery"
mkdir -p "$CURRENT_DIR"
print_cmd env OUT_DIR="$CURRENT_DIR" WORKERS="$WORKERS" BACKEND_NP="$BACKEND_NP" TIMEOUT="$TIMEOUT" \
  PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" SINK_MODE="$SINK_MODE" MACHINE="$MACHINE" \
  bash scripts/run_pelcr_examples_backend.sh
(cd "$ROOT_DIR" && OUT_DIR="$CURRENT_DIR" WORKERS="$WORKERS" BACKEND_NP="$BACKEND_NP" \
  TIMEOUT="$TIMEOUT" TIMEOUT_KILL_AFTER="$TIMEOUT_KILL_AFTER" SINK_MODE="$SINK_MODE" \
  PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" \
  GMP_EXE="$GMP_EXE" GMP_SHARED="$GMP_SHARED" MACHINE="$MACHINE" \
  bash scripts/run_pelcr_examples_backend.sh) > "$OUT_DIR/current-run.log" 2>&1 || true

printf 'file,machine,baseline_mode,baseline_np,baseline_status,baseline_seconds,current_mode,current_np,current_status,current_seconds,speedup,current_log,baseline_log\n' > "$COMPARE"
awk -F, 'NR > 1 { b[$1]=$0 } END { for (k in b) print b[k] }' "$BASELINE_SUMMARY" | sort > "$OUT_DIR/baseline-index.csv"
awk -F, 'NR > 1 { c[$1]=$0 } END { for (k in c) print c[k] }' "$CURRENT_DIR/summary.csv" | sort > "$OUT_DIR/current-index.csv"
while IFS=, read -r file machine bmode bnp bstatus bsec bfamily blog; do
  [ -n "$file" ] || continue
  line="$(awk -F, -v f="$file" '$1 == f { print; exit }' "$OUT_DIR/current-index.csv")"
  IFS=, read -r _ cmachine cmode worker cnp cstatus csec _ clog <<EOF
$line
EOF
  [ -n "$line" ] || { cmachine="$MACHINE"; cmode=missing; cnp=0; cstatus=missing; csec=0; clog=; }
  speedup="$(awk -v b="$bsec" -v c="$csec" 'BEGIN { if (c > 0) printf "%.3f", b/c; else print "" }')"
  printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n' "$file" "$MACHINE" "$bmode" "$bnp" "$bstatus" "$bsec" \
    "$cmode" "$cnp" "$cstatus" "$csec" "$speedup" "$clog" "$blog" >> "$COMPARE"
done < "$BASELINE_SUMMARY"

printf 'comparison=%s\nbaseline_summary=%s\ncurrent_summary=%s\n' "$COMPARE" "$BASELINE_SUMMARY" "$CURRENT_DIR/summary.csv"
