#!/bin/bash
# cap.sh T MB cmd... : run cmd (process tree) with time limit and total-RSS cap
T=$1; M=$2; shift 2
setsid "$@" > /tmp/claude-0/s/838361613334/scratchpad/cap.$$ 2>&1 & P=$!
S=$SECONDS; peak=0; why=""
while kill -0 $P 2>/dev/null; do
  r=$(ps -s $P -o rss= 2>/dev/null | awk '{s+=$1} END{print int(s/1024)}'); [ ${r:-0} -gt $peak ] && peak=$r
  [ ${r:-0} -gt $M ] && { kill -9 -- -$P; why="KILLED rss>${M}MB"; break; }
  [ $((SECONDS-S)) -ge $T ] && { kill -9 -- -$P; why="KILLED time>${T}s"; break; }
  sleep 0.05; done
wait $P 2>/dev/null; ec=$?
head -c ${OUTMAX:-500} /tmp/claude-0/s/838361613334/scratchpad/cap.$$ | tr '\n' ' '; rm -f /tmp/claude-0/s/838361613334/scratchpad/cap.$$
echo " [exit $ec peak ${peak}MB $why]"
