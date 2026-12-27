#!/bin/bash
# run.sh T MAXRSS_MB file args... : runs hvm with time limit and RSS cap
T=$1; M=$2; shift 2
H=/home/claude/hvm/hvm4/src/hvm
$H "$@" > out.$$ 2>&1 & P=$!
S=$(date +%s.%N); peak=0; why=""
while kill -0 $P 2>/dev/null; do
  r=$(awk '/VmRSS/{print int($2/1024)}' /proc/$P/status 2>/dev/null); r=${r:-0}
  [ $r -gt $peak ] && peak=$r
  if [ $r -gt $M ]; then kill -9 $P; why="KILLED rss>${M}MB"; break; fi
  e=$(echo "$(date +%s.%N) - $S" | bc); if (( $(echo "$e > $T" | bc) )); then kill -9 $P; why="KILLED time>${T}s"; break; fi
  sleep 0.05
done
wait $P 2>/dev/null; ec=$?
head -c ${OUTMAX:-600} out.$$; echo; rm -f out.$$
echo "[exit $ec peakRSS ${peak}MB $why]"
