#!/bin/bash
# Backs: docs/STATUS.md XJ (SZ break, exchange-level feature check). Engine 209-column matrix (PM's featFile order) on the XTP lake
# for the given days -> /work/gt79x/E/c/m209/<D>.parquet. usage: m209.sh <D>...
PY=/opt/anaconda3/envs/crucible/bin/python; C=/work/zqtc/chainA; Z=/work/gt79x/E/c/m209; cd /work/crucible; mkdir -p $Z/log
FEAT=/work/pmrun/ph/20261214xj/prodfiles/models/lgb_fn_v1_209_cte.csv
for D in "$@"; do
  [ -s $Z/$D.parquet ] && continue
  w=$Z/work/$D; command rm -rf $w; mkdir -p $w; t0=$(date +%s)
  CRUCIBLE_CED_STORE=/work/crucible_data/store/ced CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_DUCKDB_MEM=100GB CRUCIBLE_UNHOLD=1 \
    CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv timeout 5400 \
    $PY research/engine/run_cpp.py --date $D --universe thr:$C/u/u_$D.parquet --lake /work/tickaudit_lake_xtp --snap-source xtp \
    --local-source xtp --sod-prod $C/mir --matrix $FEAT --matrix-only --out $w --work $w/work --threads 12 > $Z/log/$D.log 2>&1
  rc=$?; [ $rc = 0 ] && command mv -f $w/matrix_$D.parquet $Z/$D.parquet
  echo "$D rc=$rc $(( $(date +%s) - t0 ))s" >> $Z/log/m209.log; command rm -rf $w
done
