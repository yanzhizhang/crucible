#!/bin/bash
for D in /work/pm_ref/224/chrono_logs/2026*; do d=$(basename $D)
  grep -a -h -E "\[WARNING\] \[(alpha\.cpp:(134|125|139)|engine\.cpp:(233|225)|w\.cpp:184)\]" $D/*.log | sed "s/^/$d\t/"
done | /opt/anaconda3/envs/crucible/bin/python /work/gt79x/ff43/warncen.py > /work/status/raw/warncen.txt 2>&1
echo done >> /work/status/raw/warncen.txt
