#!/bin/bash
# Backs: TW ("two worlds"). Day-chained PM replays on one feed's lake: day D seeded with this world's end of D-1 (14 day keys
# cleared by strip14.py, as chain_days.sh); the first day seeded with 224's own sod seed. Staged inputs = dc_day.sh's staging,
# then every file 224's copy has (/work/pm_ref/224/prodfiles) pointed at that copy. usage: tw_chain.sh <xtp|datayes> <cpu-base> [from] [to] [wait-pattern]
set -u; F=$1; CB=$2; FROM=${3:-20261103}; TO=${4:-20261217}; W=/work/tw/$F; PY=/opt/anaconda3/envs/crucible/bin/python
REF=/work/pm_ref/224/prodfiles; STRIP=/work/gt79x/ff43/strip14.py; mkdir -p $W/run $W/seed $W/alpha
[ -n "${5:-}" ] && while pgrep -f "$5" > /dev/null; do sleep 30; done
if [ $F = xtp ]; then L=/work/tickaudit_lake_xtp; X="--snap-source xtp --local-source xtp --local-floor-ns 1000000"; else L=/work/tickaudit_lake; X=""; fi
DAYS=$(ls $REF/h/HS300/sod/p1_intrading_dcp | sed 's/\.jz$//' | awk -v a=$FROM -v b=$TO '$1>=a && $1<=b')
ALL=$(ls $REF/h/HS300/sod/p1_intrading_dcp | sed 's/\.jz$//'); SEED=""
[ -s $W/seed/next_seed.txt ] && SEED=$(cat $W/seed/next_seed.txt)   # resume
for D in $DAYS; do
  [ -s $W/seed/end_$D.jz ] && continue
  P=$(echo "$ALL" | awk -v d=$D '$1<d' | tail -1); R=$W/run/$D; command rm -rf $R; mkdir -p $R
  echo "$(date +%T) $D prev $P seed ${SEED:-224 sod}" >> $W/chain.log
  RDIR=$R DUMPCP=1 bash /work/tw/stage_body.sh $D $P lake > $R/stage.log 2>&1
  ( cd $R/prodfiles && find . \( -type l -o -type f \) | while read f; do [ -e $REF/$f ] && ln -sfn $REF/$f $f; done )
  J=$(cd $R/prodfiles && find -L . -path "*sod*p1_intrading_dcp/$D.jz" | head -1)
  if [ -n "$SEED" ]; then command rm -f $R/prodfiles/$J; command cp -f $SEED $R/prodfiles/$J; fi
  ( cd /work/crucible; LAKE=$L PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base $CB" bash research/pm_daily/pmhost/run_day.sh $R $D $R/sids.txt -- \
    --index 399300.SZ,399905.SZ,000300.SH $X > $R/run_day.out 2>&1; echo "rc=$?" >> $R/run_day.out )
  find $R -type f -name "*buffer*" -delete 2>/dev/null; command rm -rf $R/stream
  if [ ! -s $R/dump_end.jz ]; then echo "$(date +%T) $D NO DUMP ($(tail -1 $R/run_day.out)): chain stops" >> $W/chain.log; exit 1; fi
  command cp -f $R/dump_end.jz $W/seed/end_$D.jz; command cp -f $R/exec/alpha.parquet $W/alpha/$D.parquet 2>/dev/null
  $PY $STRIP $W/seed/end_$D.jz $W/seed/after_$D.jz > $W/seed/strip_$D.log 2>&1 || { echo "$D strip failed" >> $W/chain.log; exit 1; }
  SEED=$W/seed/after_$D.jz; echo $SEED > $W/seed/next_seed.txt
  echo "$(date +%T) $D done $(tail -1 $R/run_day.out) alpha $(md5sum < $W/alpha/$D.parquet 2>/dev/null | cut -c1-10)" >> $W/chain.log
done
echo "$(date +%T) CHAIN_DONE" >> $W/chain.log
