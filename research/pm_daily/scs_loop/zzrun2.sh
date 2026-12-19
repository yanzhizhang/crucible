#!/bin/bash
# Backs: STATUS SZB. Replay 1207 (XTP lake) with the staged seed edited by zzedit.py. usage: zzrun.sh <suffix> <SZ|SH> <rm|zero|scale=D> <cpu-base> [key suffixes]
set -u; T=20261207; P=20261204; SUF=$1; EX=$2; MODE=$3; CB=$4; F=/work/gt79x/ff43; PY=/opt/anaconda3/envs/crucible/bin/python; R=/work/pmrun/ph/${T}$SUF
echo "$(date +%T) $SUF start"
bash $F/phday.sh stage $T $P $SUF >/dev/null 2>&1
J=$(cd $R/prodfiles && find -L . -path "*sod*p1_intrading_dcp/$T.jz" | head -1); [ -n "$J" ] || exit 2
command cp -fL $R/prodfiles/$J $R/seed_staged.jz
$PY $F/zzedit.py $R/seed_staged.jz $R/seed_hyb.jz $EX $MODE zzup. ${5:-}
command rm -f $R/prodfiles/$J; command cp -f $R/seed_hyb.jz $R/prodfiles/$J
( cd /work/crucible; LAKE=/work/tickaudit_lake_xtp PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base $CB" bash research/pm_daily/pmhost/run_day.sh $R $T $R/sids.txt -- \
  --index 399300.SZ,399905.SZ,000300.SH --snap-source xtp --local-source xtp --local-floor-ns 1000000 > $R/run_day.out 2>&1; echo "rc=$?" >> $R/run_day.out )
find $R -type f -name "*buffer*" -delete 2>/dev/null
echo "$(date +%T) $SUF done $(tail -1 $R/run_day.out)"; $PY $F/cex.py $T $SUF 2>&1 | tail -6
