#!/bin/bash
# Backs: SZ cancel-side fix (lake.py f1). Lake-input engine runs on capture days, before (/work/crucible) and after (a tree copy
# with the fix), each graded against PM's capture; then cxcmp.py: every column whose exact / close share moved.
set -u; PY=/opt/anaconda3/envs/crucible/bin/python; W=/work/crucible_data; O=/work/twe/cxfix; G=/work/gt79x/ff43; mkdir -p $O
TB=$O/tree; mkdir -p $TB; rsync -a --delete --exclude data --exclude .git /work/crucible/ $TB/
sed -i 's|\[f("lastQty", 1e2), "0.0", no_cx\]|[f("lastQty", 1e2), "CASE WHEN bidApplSeqNum <> 0 THEN 1.0 ELSE -1.0 END", no_cx]|' $TB/research/engine/lake.py
grep -c "bidApplSeqNum <> 0" $TB/research/engine/lake.py > $O/patched.txt
for D in ${DAYS:-20261203 20261204}; do
  L=$(awk -F'\t' -v d=$D '$1==d' /work/gradeloop/days.tsv | head -1); [ -n "$L" ] || { echo "$D not in days.tsv" >> $O/log; continue; }
  SP=$(echo "$L" | cut -f3); U=$(echo "$L" | cut -f4); CAP=$(echo "$L" | cut -f5); AL=$(echo "$L" | cut -f6)
  for V in before after; do
    R=/work/crucible; [ $V = after ] && R=$TB; X=$O/$V/$D; mkdir -p $X
    ( cd $R && CRUCIBLE_LAKE_CACHE=off CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=$W/private/runtime_consts.tsv taskset -c ${CPUS:-8-23} $PY research/engine/run_cpp.py \
        --date $D --universe pm:$U --prev $U --lake /work/tickaudit_lake --sod-prod $SP --matrix $W/prod_models/lgb_fn_v1_209_cte.csv \
        --out $X --work $X/work --threads 16 --write-matrix > $X/engine.log 2>&1; echo "$D $V engine rc=$?" >> $O/log; rm -rf $X/work
      $PY research/pm_capture/grade.py --capture $CAP --alpha $AL --matrix $X/matrix_$D.parquet --date $D --out $X/grade > $X/grade.log 2>&1; echo "$D $V grade rc=$?" >> $O/log )
  done
  $PY $G/cxcmp.py $O/before/$D/grade $O/after/$D/grade >> $O/summary.txt 2>&1
done; echo "$(date +%T) done twe/cxfix ($O/summary.txt)" >> /work/status/jobq_ends.log
