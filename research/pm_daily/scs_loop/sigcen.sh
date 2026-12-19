#!/bin/bash
for D in /work/pm_ref/224/chrono_logs/2026*; do d=$(basename $D); grep -a -h " trk SIG " $D/*.log | sed "s/^/$d\t/"; done \
  | /opt/anaconda3/envs/crucible/bin/python /work/gt79x/ff43/sigcen.py > /work/status/raw/sigcen.txt 2>&1; echo done >> /work/status/raw/sigcen.txt
