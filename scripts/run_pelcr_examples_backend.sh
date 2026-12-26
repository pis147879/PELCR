#!/usr/bin/env bash
# Run PELCR examples through several backend/frontend workers.
# Light pure terms are distributed in parallel; FFI terms run direct at NP=1.
# Optional GMP pass: set GMP_EXE to a separately built GMP executable.
set -u

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
EXAMPLES_DIR="${EXAMPLES_DIR:-$ROOT_DIR/pelcrexamples}"
OUT_DIR="${OUT_DIR:-$ROOT_DIR/LOGS/backend-example-tests-$(date +%Y%m%d-%H%M%S)}"
EXE="${EXE:-$ROOT_DIR/build/combustion.linux}"
GMP_EXE="${GMP_EXE:-}"
GMP_SHARED="${GMP_SHARED:-}"
NORMAL_SHARED="${NORMAL_SHARED:-$ROOT_DIR/shared.so}"
WORKERS="${WORKERS:-4}"
BACKEND_NP="${BACKEND_NP:-4}"
BASE_PORT="${BASE_PORT:-7370}"
TIMEOUT="${TIMEOUT:-100}"
TIMEOUT_KILL_AFTER="${TIMEOUT_KILL_AFTER:-10}"
SINK_MODE="${SINK_MODE:-fsink}"
RUN_HEAVY="${RUN_HEAVY:-1}"
MACHINE="${MACHINE:-$(hostname -s 2>/dev/null || hostname)}"
PELCR_REV="${PELCR_REV:-1}"
PELCR_RUNS="${PELCR_RUNS:-1}"
ONLY_FILE="${ONLY_FILE:-}"

print_cmd() {
  printf '[PELCR CMD]'
  printf ' %q' "$@"
  printf '\n'
}

mkdir -p "$OUT_DIR/workers" "$OUT_DIR/direct-ffi" "$OUT_DIR/gmp-ffi"
SUMMARY="$OUT_DIR/summary.csv"
printf 'file,machine,mode,worker,backend_np,status,real_seconds,family_sum,log\n' > "$SUMMARY"
printf 'machine=%s workers=%s backend_np=%s sink=%s timeout=%s gmp_exe=%s\n' \
  "$MACHINE" "$WORKERS" "$BACKEND_NP" "$SINK_MODE" "$TIMEOUT" "${GMP_EXE:-none}" > "$OUT_DIR/info.txt"

[ -x "$EXE" ] || { echo "missing executable: $EXE" >&2; exit 1; }
case "$WORKERS" in ''|*[!0-9]*) echo "WORKERS must be positive" >&2; exit 2;; esac
case "$BACKEND_NP" in ''|*[!0-9]*) echo "BACKEND_NP must be positive" >&2; exit 2;; esac
[ "$WORKERS" -gt 0 ] || exit 2
[ "$BACKEND_NP" -gt 0 ] || exit 2

backend_pids=()
kill_tree() {
  local pid="$1" child
  for child in $(pgrep -P "$pid" 2>/dev/null); do kill_tree "$child"; done
  kill -TERM "$pid" 2>/dev/null || true
}
stop_backend() {
  local worker="$1" pid="${backend_pids[$worker]:-}"
  [ -n "$pid" ] || return 0
  kill -TERM -- "-$pid" 2>/dev/null || kill_tree "$pid"
  sleep 1
  kill -KILL -- "-$pid" 2>/dev/null || true
  wait "$pid" 2>/dev/null || true
  backend_pids[$worker]=
}
cleanup() {
  local worker
  for worker in "${!backend_pids[@]}"; do stop_backend "$worker"; done
}
trap cleanup EXIT INT TERM

needs_direct() {
  local file="$1"
  grep -Eq '(^|[^[:alnum:]_])#(uselib|use|include|xcall)([^[:alnum:]_]|$)' "$file" && return 0
  grep -Eq '(^|[^[:alnum:]_])xfunction[[:space:]]*\(' "$file" && return 0
  grep -Eq '(^|[^[:alnum:]_])(not|Not|succ|Succ|pred|Pred|iszero|add|Add|mult|Mult|and|And|or|Or)[[:space:]]*\(' "$file" && return 0
  grep -Eq '(^|[^[:alnum:]_])>[[:space:]]*\(' "$file" && return 0
  return 1
}

is_heavy() {
  case "$(basename "$1")" in
    2dd4.plcr|dd5.plcr|dd6.plcr|difficult.plcr|fact.plcr|kdd.plcr|matrixnew.plcr) return 0;;
    *) return 1;;
  esac
}

sink_env() {
  case "$SINK_MODE" in
    none) ;;
    front) printf 'PELCR_COLD_SINK=count';;
    fsink) printf 'PELCR_FRONTEND_SINK=count';;
    *) echo "SINK_MODE must be none, front or fsink" >&2; return 2;;
  esac
}

record() {
  local file="$1" mode="$2" worker="$3" np="$4" status="$5" real="$6" log="$7" family
  family="$(awk '/family reductions/ { f += $NF } END { print f + 0 }' "$log" 2>/dev/null)"
  printf '%s,%s,%s,%s,%s,%s,%.2f,%s,%s\n' \
    "$(basename "$file")" "$MACHINE" "$mode" "$worker" "$np" "$status" "$real" "$family" "$log" >> "$SUMMARY"
}

start_backend() {
  local worker="$1" port="$2" log="$OUT_DIR/workers/w${worker}-backend.log" pid n
  print_cmd env PELCR_REV="$PELCR_REV" make --no-print-directory serve NP="$BACKEND_NP" PORT="$port" '>' "$log" '&'
  if command -v setsid >/dev/null 2>&1; then
    setsid env PELCR_REV="${PELCR_REV:-1}" make --no-print-directory serve NP="$BACKEND_NP" PORT="$port" > "$log" 2>&1 &
  else
    env PELCR_REV="${PELCR_REV:-1}" make --no-print-directory serve NP="$BACKEND_NP" PORT="$port" > "$log" 2>&1 &
  fi
  pid="$!"
  backend_pids[$worker]="$pid"
  for n in $(seq 1 300); do
    grep -a -q 'waiting for frontends' "$log" && return 0
    kill -0 "$pid" 2>/dev/null || return 1
    sleep 0.2
  done
  return 1
}

run_backend() {
  local file="$1" worker="$2" port="$3" base dir log start end rc status
  base="$(basename "$file" .plcr)"
  dir="$OUT_DIR/workers/w${worker}/$base"
  log="$dir/$base.log"
  mkdir -p "$dir"
  start="$(date +%s.%N)"
  print_cmd timeout -k "$TIMEOUT_KILL_AFTER" "$TIMEOUT" env PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" "$(sink_env)" "$EXE" -- -loop 1 -readback "$dir/$base.json" -gml "$dir/$base.gml" -frontend "localhost:$port"
  printf '#setdir "%s" ; #open "%s"\n' "$(basename "$EXAMPLES_DIR")" "$(basename "$file")" |
    timeout -k "$TIMEOUT_KILL_AFTER" "$TIMEOUT" env \
      PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" $(sink_env) "$EXE" -- -loop 1 -readback "$dir/$base.json" -gml "$dir/$base.gml" \
      -frontend "localhost:$port" > "$log" 2>&1
  rc="$?"
  end="$(date +%s.%N)"
  status=ok
  [ "$rc" -eq 124 ] && status=TIMEOUT
  grep -a -q -E 'ERROR|Segmentation|after the end of the term|still in the batch' "$log" && status=FAIL:$rc
  [ "$SINK_MODE" = none ] && [ ! -s "$dir/$base.json" ] && status=FAIL:$rc
  record "$file" backend "$worker" "$BACKEND_NP" "$status" \
    "$(awk -v a="$start" -v b="$end" 'BEGIN { printf "%.2f", b-a }')" "$log"
  [ "$status" = ok ]
}

run_direct() {
  local file="$1" mode="$2" exe="$3" dir="$OUT_DIR/direct-ffi" base log start end rc status
  [ "$mode" = gmp ] && dir="$OUT_DIR/gmp-ffi"
  base="$(basename "$file" .plcr)"
  log="$dir/$base.log"
  mkdir -p "$dir"
  start="$(date +%s.%N)"
  print_cmd timeout -k "$TIMEOUT_KILL_AFTER" "$TIMEOUT" env PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" "$exe" -- -loop 1
  printf '#setdir "%s" ; #open "%s"\n' "$(basename "$EXAMPLES_DIR")" "$(basename "$file")" |
    timeout -k "$TIMEOUT_KILL_AFTER" "$TIMEOUT" env PELCR_REV="$PELCR_REV" PELCR_RUNS="$PELCR_RUNS" "$exe" -- -loop 1 > "$log" 2>&1
  rc="$?"; end="$(date +%s.%N)"; status=ok
  [ "$rc" -eq 124 ] && status=TIMEOUT
  [ "$rc" -ne 0 ] && [ "$rc" -ne 124 ] && status=FAIL:$rc
  record "$file" "$mode-ffi" direct 1 "$status" \
    "$(awk -v a="$start" -v b="$end" 'BEGIN { printf "%.2f", b-a }')" "$log"
}

run_worker() {
  local worker="$1" list="$2" port=$((BASE_PORT + worker)) file
  [ -s "$list" ] || return 0
  start_backend "$worker" "$port" || return 1
  while IFS= read -r file; do
    if ! run_backend "$file" "$worker" "$port"; then
      stop_backend "$worker"
      start_backend "$worker" "$port" || return 1
    fi
  done < "$list"
}

files=()
for file in "$EXAMPLES_DIR"/*.plcr; do [ -f "$file" ] && files+=( "$file" ); done
if [ -n "$ONLY_FILE" ]; then
  filtered=()
  for file in "${files[@]}"; do [ "$(basename "$file")" = "$ONLY_FILE" ] && filtered+=("$file"); done
  files=("${filtered[@]}")
fi
lists=()
for worker in $(seq 0 $((WORKERS - 1))); do
  lists[$worker]="$OUT_DIR/workers/w${worker}.list"
  : > "${lists[$worker]}"
done
heavy_list="$OUT_DIR/workers/heavy.list"
ffi_list="$OUT_DIR/workers/ffi.list"
: > "$heavy_list"; : > "$ffi_list"

worker=0
for file in "${files[@]}"; do
  if needs_direct "$file"; then
    printf '%s\n' "$file" >> "$ffi_list"
  elif is_heavy "$file"; then
    printf '%s\n' "$file" >> "$heavy_list"
  else
    printf '%s\n' "$file" >> "${lists[$worker]}"
    worker=$(( (worker + 1) % WORKERS ))
  fi
done

pids=()
for worker in $(seq 0 $((WORKERS - 1))); do
  run_worker "$worker" "${lists[$worker]}" & pids+=( "$!" )
done
run_ffi_pass() {
  local mode="$1" exe="$2" file
  while IFS= read -r file; do run_direct "$file" "$mode" "$exe"; done < "$ffi_list"
}

ffi_done=0
run_ffi_pass ffi "$EXE" & ffi_pid="$!"
if [ -n "$GMP_EXE" ] && [ -x "$GMP_EXE" ]; then
  wait "$ffi_pid" || true
  ffi_done=1
  if [ -n "$GMP_SHARED" ] && [ -f "$GMP_SHARED" ] && [ -f "$NORMAL_SHARED" ]; then
    cp "$NORMAL_SHARED" "$OUT_DIR/shared-normal.so"
    cp "$GMP_SHARED" "$NORMAL_SHARED"
    run_ffi_pass gmp "$GMP_EXE"
    cp "$OUT_DIR/shared-normal.so" "$NORMAL_SHARED"
  else
    echo "GMP pass skipped: set GMP_SHARED to the matching GMP shared library" >&2
  fi
fi

failed=0
for pid in "${pids[@]}"; do wait "$pid" || failed=$((failed + 1)); done
if [ "$ffi_done" -eq 0 ]; then wait "$ffi_pid" || failed=$((failed + 1)); fi
if [ "$RUN_HEAVY" != 0 ] && [ -s "$heavy_list" ]; then
  run_worker "$WORKERS" "$heavy_list" || failed=$((failed + 1))
fi
{ head -1 "$SUMMARY"; tail -n +2 "$SUMMARY" | sort -t, -k7,7n; } > "$OUT_DIR/summary-by-elapsed.csv"
awk -F, 'NR > 1 { count[$6]++ } END { for (s in count) print s, count[s] }' "$SUMMARY" | sort > "$OUT_DIR/status-counts.txt"
printf 'summary=%s\nstatus_counts=%s\n' "$SUMMARY" "$OUT_DIR/status-counts.txt"
[ "$failed" -eq 0 ]
