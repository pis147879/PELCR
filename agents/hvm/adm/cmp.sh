#!/bin/bash
# cmp.sh: PELCR (cur, single process, REV 1/0) vs HVM4 wall time on admissible terms
export OMPI_ALLOW_RUN_AS_ROOT=1 OMPI_ALLOW_RUN_AS_ROOT_CONFIRM=1
P=/home/claude/w/PELCR; H=/home/claude/hvm/hvm4/src/hvm; S=/tmp/claude-0/s/838361613334/scratchpad
OUT=/home/claude/hvm/adm/cmp.txt; : > $OUT
for sp in 2,2,2 3,3 3,2,2 2,2,2,2 2,2,3,3 4,4 2,2,3,2 2,2,2,3 3,3,3 2,2,2,2,2 4,4,4 5,5; do
  f=/home/claude/hvm/adm/plcr/p_$(echo $sp | tr , -).plcr
  for rev in 1 0; do
    best=999; bl=""
    for r in 1 2; do
      cd $P; s=$(date +%s.%N)
      printf '#setdir "%s" ; #open "%s"\n' $(dirname $f) $(basename $f) | PELCR_REV=$rev PELCR_DISABLE_STATS_LOGS=1 timeout 60 build/combustion.linux -- -loop 10000000 > $S/c.log 2>&1 &
      W=$!; peak=0
      while kill -0 $W 2>/dev/null; do r=$(ps -C combustion.linux -o rss= | sort -n | tail -1); r=$(( ${r:-0} / 1024 )); [ $r -gt $peak ] && peak=$r
        [ $r -gt 5000 ] && { pkill -9 -f combustion.linux; break; }; sleep 0.1; done
      wait $W; rc=$?
      e=$(date +%s.%N); t=$(echo "$e - $s" | bc)
      comp=$(grep -a -m1 "edge compositions" $S/c.log | grep -o "[0-9]*" | tail -1)
      if (( $(echo "$t < $best" | bc) )); then best=$t; bl="$t rc=$rc comp=${comp:-?} peak=${peak}MB"; fi
      [ $rc != 0 ] && break; (( $(echo "$t > 10" | bc) )) && break
    done
    echo "$sp pelcr_rev$rev $bl" >> $OUT
  done
  hb=999
  for r in 1 2 3; do s=$(date +%s.%N); $H /home/claude/hvm/adm/b_${sp}_II.hvm -s -C1 > $S/h.log 2>&1; e=$(date +%s.%N); t=$(echo "$e - $s" | bc); (( $(echo "$t < $hb" | bc) )) && hb=$t; done
  echo "$sp hvm4 $hb $(head -1 $S/h.log | cut -c1-12) $(grep -o 'Itrs: [0-9]*' $S/h.log)" >> $OUT
done
echo ALLDONE >> $OUT
