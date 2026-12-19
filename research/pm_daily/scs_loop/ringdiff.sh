#!/bin/bash
# Backs: SZ offset input check. 1207's ring FILES from lake_rings (xtp lake, as pmhost xj; index args as phday) -> run_cpp --rings,
# against run_cpp --lake on the same tree, then evring.py. Everything under /work/twe/ringdiff; no shm.
set -u; D=20261207; W=/work/twe/ringdiff; PY=/opt/anaconda3/envs/crucible/bin/python; G=/work/gt79x/ff43; C=8-25,48,49,72,73
REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp; LAKE=${LAKE:-/work/tickaudit_lake_xtp}
mkdir -p $W/rings; cd /work/crucible
[ -s $W/rings/datayes_shares_buffer ] || taskset -c $C $PY research/engine/lake_rings.py --date $D --lake $LAKE --sids /work/pmrun/ph/${D}xj/sids.txt \
  --out $W/rings ${RINGARGS:---snap-source xtp --local-source xtp} --index 399300.SZ,399905.SZ,000300.SH > $W/lake_rings.log 2>&1
grep -E "^md:" $W/lake_rings.log | cut -c1-200 > $W/summary.txt; echo "xj run: $(grep -E '^md:' /work/pmrun/ph/${D}xj/lake_rings.log | cut -c1-60)" >> $W/summary.txt
for M in ring lake; do
  O=$W/$M; mkdir -p $O; [ -n "$(find $O/work -name events.bin 2>/dev/null | head -1)" ] && { echo "$M kept" >> $W/summary.txt; continue; }; A="--lake $LAKE --snap-source xtp --local-source xtp"
  [ $M = ring ] && A="--rings $W/rings/datayes_shares_buffer,$W/rings/datayes_shares_order_transaction_buffer"
  CRUCIBLE_LAKE_CACHE=off CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv taskset -c $C \
    $PY research/engine/run_cpp.py --date $D --universe pm:$SOD/$D.jz --prev $SOD/$D.jz $A --sod-prod $REF --out $O --work $O/work --threads 12 --keep > $O/engine.log 2>&1
  echo "$M rc=$? $(tail -n 2 $O/engine.log | tr '\n' ' ' | cut -c1-200)" >> $W/summary.txt
done
taskset -c 30 $PY $G/evring.py $(find $W/ring/work -name events.bin | head -1) $(find $W/lake/work -name events.bin | head -1) 1,2,300750,600000 >> $W/summary.txt 2>&1
echo "$(date +%T) done twe/ringdiff ($W/summary.txt)" >> /work/status/jobq_ends.log
