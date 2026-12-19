#!/bin/bash
# Backs: docs/STATUS.md XJ 1210 / 1211 (224 ran with its date stuck at 20261209). stale-date test v2: PM on 224 ran with its cfg date stuck at S (20261209) on true day T. Stage T normally (prev P), stage S
# (prev S1) beside it, then replace every dated prodfile of T's stage by S's file (T -> S, P -> S1 in the path), the seed too.
# pmhost runs with the TRUE day (its clock must match the market). Grade vs T's 224 answer.
# usage: stale2.sh <T> <P> <S> <S1> <cpu base>
set -u; T=$1; P=$2; S=$3; S1=$4; B=$5; F=/work/gt79x/ff43; PY=/opt/anaconda3/envs/crucible/bin/python; R=/work/pmrun/ph/${T}st2; RS=/work/pmrun/ph/${S}st2s
echo "$(date +%T) stale2 $T as $S start"
bash $F/phday.sh stage $T $P st2 >/dev/null 2>&1; bash $F/phday.sh stage $S $S1 st2s >/dev/null 2>&1
n=0; m=0
while IFS= read -r f; do
  g=$(echo "$f" | sed "s/$T/$S/g; s/$P/$S1/g"); n=$((n + 1))
  if [ -e "$RS/prodfiles/$g" ]; then command cp -fL "$RS/prodfiles/$g" "$R/prodfiles/$f"; m=$((m + 1)); else echo "no $S counterpart: $f"; fi
done < <(cd $R/prodfiles && find -L . -type f \( -path "*$T*" -o -path "*$P*" \) | sed 's#^\./##')
echo "dated files $n, replaced $m"
( cd /work/crucible; LAKE=/work/tickaudit_lake_xtp PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base $B" bash research/pm_daily/pmhost/run_day.sh $R $T $R/sids.txt -- \
  --index 399300.SZ,399905.SZ,000300.SH --snap-source xtp --local-source xtp --local-floor-ns 1000000 > $R/run_day.out 2>&1; echo "rc=$?" >> $R/run_day.out )
$PY $F/la.py $T $R > /work/status/raw/xj/la_${T}_stale.txt 2>&1
find $R $RS -type f -name "*buffer*" -delete 2>/dev/null
echo "$T stale2 $(date +%T) la: $(tail -1 /work/status/raw/xj/la_${T}_stale.txt | cut -c1-200)" >> /work/status/raw/xj/xj.done
echo "$(date +%T) done"
