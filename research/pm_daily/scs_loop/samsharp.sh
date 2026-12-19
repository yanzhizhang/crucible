#!/bin/bash
# Backs: FITTED_CONSTANTS E1. sam_sharp.py sharp (23 dailies, ZZXC then ZZTS) and cal (our XTP dailies, use days 1109..1120). One core.
PY=/opt/anaconda3/envs/crucible/bin/python; O=/work/status/raw/samsharp; mkdir -p $O; T=/work/gt79x/ff43
for f in ZZXC ZZTS; do taskset -c 30 $PY $T/sam_sharp.py --fam $f --mode sharp --targets 20261215,20261216,20261217 --daily /work/pm_ref/23/scs_hstats_r/HS300 --out $O/sharp_$f.txt > $O/sharp_$f.log 2>&1; echo "sharp $f rc=$?"; done
for f in ZZXC ZZTS; do taskset -c 30 $PY $T/sam_sharp.py --fam $f --mode cal --targets 20261109,20261110,20261111,20261112,20261113,20261116,20261117,20261118,20261119,20261120 --daily /work/tw/xtp/daily --fmt tw --out $O/cal_$f.txt > $O/cal_$f.log 2>&1; echo "cal $f rc=$?"; done
echo "$(date +%T) done samsharp (/work/status/raw/samsharp)" >> /work/status/jobq_ends.log
