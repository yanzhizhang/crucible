#!/bin/bash
# Backs: TWE (fast-track TW on our engine). Engine day chain on one feed's lake: day D seeded (--prev) with our own engine end
# state of D-1; 1103 with 224's sod/1103.jz. Per day: eng_vs_jz vs 224's sod/<D+1>.jz, all / SH / SZ (twe_split.py). On the use
# days also the 209-col matrix -> PM's model (predict_tk5m) -> twe_cmp.py vs 224's alpha. CPUs: 8-25,48,49,72,73 (outside the
# pmhost blocks 74/50/26 = base..base+21). usage: twe_chain.sh <xtp|datayes> [from] [to]
set -u; F=$1; FROM=${2:-20261103}; TO=${3:-20261217}; W=/work/twe/$F; PY=/opt/anaconda3/envs/crucible/bin/python
REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp; G=/work/gt79x/ff43; CPUS=8-25,48,49,72,73
USE=" 20261203 20261207 20261208 20261215 20261216 20261217 "; PM=/work/crucible_data/prod_models; FEAT=$PM/lgb_fn_v1_209_cte.csv; mkdir -p $W/state $W/cmp $W/alpha
if [ $F = xtp ]; then L=/work/tickaudit_lake_xtp; SRC=xtp; else L=/work/tickaudit_lake; SRC=datayes; fi
ALL=$(ls $SOD | sed 's/\.jz$//'); DAYS=$(echo "$ALL" | awk -v a=$FROM -v b=$TO '$1>=a && $1<=b'); cd /work/crucible
for D in $DAYS; do
  [ -s $W/state/engine_$D.json.gz ] && continue
  P=$(echo "$ALL" | awk -v d=$D '$1<d' | tail -1); N=$(echo "$ALL" | awk -v d=$D '$1>d' | head -1)
  PREV=$W/state/engine_$P.json.gz; [ -s $PREV ] || PREV=$SOD/$D.jz
  O=$W/run/$D; command rm -rf $O; mkdir -p $O; t0=$(date +%s); MX=""
  [[ "$USE" == *" $D "* ]] && MX="--matrix $FEAT"
  CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv timeout 5400 \
    taskset -c $CPUS $PY research/engine/run_cpp.py --date $D --universe pm:$SOD/$D.jz --prev $PREV --lake $L --snap-source $SRC \
    --local-source $SRC --sod-prod $REF $MX --out $O --work $O/work --threads 16 > $O/engine.log 2>&1; rc=$?; command rm -rf $O/work
  sec=$(( $(date +%s) - t0 ))
  if [ $rc != 0 ] || [ ! -s $O/engine_$D.json.gz ]; then echo "$(date +%T) $D FAIL rc=$rc ${sec}s" >> $W/chain.log
    echo "$(date +%T) FAIL twe/$F $D rc=$rc" >> /work/status/jobq_ends.log; exit 1; fi
  command mv -f $O/engine_$D.json.gz $W/state/
  [ -n "$N" ] && [ -s $SOD/$N.jz ] && $PY $G/twe_split.py $W/state/engine_$D.json.gz $SOD/$N.jz $W/cmp/$D > $W/cmp/$D.log 2>&1
  if [ -n "$MX" ] && [ -s $O/matrix_$D.parquet ]; then
    M=$(ls -d $PM/tk5m/2026?? 2>/dev/null | awk -v m=${D:0:6} '{n=$0; sub(".*/","",n)} n<=m {x=$0} END{print x}')
    taskset -c $CPUS $PY research/train/predict_tk5m.py --panel $O/matrix_$D.parquet --models $M --featfile $FEAT --out $W/alpha/$D.parquet > $O/predict.log 2>&1 \
      && $PY $G/twe_cmp.py $D $W/alpha/$D.parquet > $W/cmp/alpha_$D.txt 2>&1
    echo "$D models $M" >> $W/cmp/alpha_$D.txt
  fi
  echo "$(date +%T) $D done ${sec}s $(head -c 300 $W/cmp/$D.sum 2>/dev/null | tr '\n' ' ')" >> $W/chain.log
  echo "$(date +%T) done twe/$F $D $sec" >> /work/status/jobq_ends.log
done
echo "$(date +%T) CHAIN_DONE" >> $W/chain.log; echo "$(date +%T) done twe/$F chain complete" >> /work/status/jobq_ends.log
