#!/bin/bash
# Backs: SAMPLERS.md over-days roll (SAM S1/S3). sam_roll.py per family vs 224's samplerS and 23's repulled samplerS. Rerun after the 23 hstats-r dailies 1111..1123 were added (N = 22 testable).
cd /work/crucible; PY=/opt/anaconda3/envs/crucible/bin/python; O=/work/status/raw/sam2; mkdir -p $O
for fam in ZZWA ZZXC ZZTS ZZQO ZZAL ZZMS; do
  for src in 224:/work/pm_ref/224/prodfiles/hstats/sod/HS300 23:/work/pm_ref/23/hstats_repull_20261219/HS300; do
    t=${src#*:}/$fam/20261217/samplerS.nc; [ -e $t ] || { echo "$fam ${src%%:*} no target"; continue; }
    for up in 20261216 20261217; do
      $PY research/pm_daily/sam_roll.py --fam $fam --target $t --upto $up --out $O/${fam}_${src%%:*}_$up.txt > $O/${fam}_${src%%:*}_$up.log 2>&1
      echo "$fam ${src%%:*} upto $up rc=$? $(head -3 $O/${fam}_${src%%:*}_$up.txt 2>/dev/null | tr '\n' ' ' | cut -c1-200)"
    done
  done
done > $O/summary.txt
echo done >> $O/summary.txt
