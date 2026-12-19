#!/bin/bash
# Backs: docs/STATUS.md SZB staging audit. 1207 replay with the only two hstats files that differ from 224's prodfiles
# (ZZSQ / ZZDS 20261202 samplerS.nc, ours = an older copy) replaced by 224's; then the per-exchange offset vs 224 and vs xj.
set -u; T=20261207; P=20261204; F=/work/gt79x/ff43; PY=/opt/anaconda3/envs/crucible/bin/python; R=/work/pmrun/ph/${T}f2
echo "$(date +%T) f2 start"; bash $F/phday.sh stage $T $P f2 >/dev/null 2>&1
for fam in ZZSQ ZZDS; do f=hstats/sod/HS300/$fam/20261202/samplerS.nc; command rm -f $R/prodfiles/$f; command cp -f /work/pm_ref/224/prodfiles/$f $R/prodfiles/$f; md5sum $R/prodfiles/$f | cut -c1-12; done
( cd /work/crucible; LAKE=/work/tickaudit_lake_xtp PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base 50" bash research/pm_daily/pmhost/run_day.sh $R $T $R/sids.txt -- \
  --index 399300.SZ,399905.SZ,000300.SH --snap-source xtp --local-source xtp --local-floor-ns 1000000 > $R/run_day.out 2>&1; echo "rc=$?" >> $R/run_day.out )
find $R -type f -name "*buffer*" -delete 2>/dev/null
$PY $F/cex.py $T f2; $PY $F/la.py $T $R | tail -1 | cut -c1-200
echo "$(date +%T) f2 done"
