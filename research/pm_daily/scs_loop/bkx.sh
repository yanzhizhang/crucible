#!/bin/bash
# Backs: docs/specs/SAMPLERS.md book families. book families on XTP: engine dump r1..r4 (A2's envs) on the XTP lake for the given days -> /work/gt79x/E/c/bkx/rN/<D>.parquet,
# then bkfam.py vs the SCS dailies (exchange-second and receive reads). usage: bkx.sh <D>...
PY=/opt/anaconda3/envs/crucible/bin/python; C=/work/zqtc/chainA; A=/work/zqtc/static/dump_a2; Z=/work/gt79x/E/c/bkx; cd /work/crucible
mkdir -p $Z/log
for D in "$@"; do
  for R in r1 r2 r3 r4; do
    case $R in
      r1) E="CRUCIBLE_ZZQO_DUMP=1 CRUCIBLE_ZZUC_DUMP=1 CRUCIBLE_ZZHI_DUMP=1 CRUCIBLE_ZZFQ_DUMP=1 CRUCIBLE_ZZIE_DUMP=4 CRUCIBLE_AOS_GATE=day CRUCIBLE_AOS_SIZE=all CRUCIBLE_ZZFQ_HL=300";;
      r2) E="CRUCIBLE_ZZIE_DUMP=5";; r3) E="CRUCIBLE_ZZIE_DUMP=6 CRUCIBLE_ZZIE_DUMP_Q=10";; r4) E="CRUCIBLE_ZZIE_DUMP=6 CRUCIBLE_ZZDW_DUMP=1";;
    esac
    mkdir -p $Z/$R; [ -s $Z/$R/$D.parquet ] && continue
    w=$Z/work/$D$R; command rm -rf $w; mkdir -p $w; t0=$(date +%s)
    env $E CRUCIBLE_CED_STORE=/work/crucible_data/store/ced CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_DUCKDB_MEM=100GB CRUCIBLE_UNHOLD=1 \
      CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv timeout 5400 \
      $PY research/engine/run_cpp.py --date $D --universe thr:$C/u/u_$D.parquet --lake /work/tickaudit_lake_xtp --snap-source xtp \
      --local-source xtp --sod-prod $C/mir --matrix $A/feat_$R.csv --matrix-only --out $w --work $w/work --threads 12 > $Z/log/${R}_$D.log 2>&1
    rc=$?; [ $rc = 0 ] && command mv -f $w/matrix_$D.parquet $Z/$R/$D.parquet
    echo "$R $D rc=$rc $(( $(date +%s) - t0 ))s" >> $Z/log/bkx.log; command rm -rf $w
  done
  $PY /work/gt79x/ff43/bkfam.py $D $Z s 2>&1 | grep -v -i warn | grep -v join_asof > $Z/log/grade_${D}_s.txt
  $PY /work/gt79x/ff43/bkfam.py $D $Z lsod 0.022 2>&1 | grep -v -i warn | grep -v join_asof > $Z/log/grade_${D}_lsod.txt
  echo "$D graded $(date +%T)" >> $Z/log/bkx.log
done
