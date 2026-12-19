#!/bin/bash
# Backs: TWE stop-time check. 1103 per feed with --stop 54600 (15:10, PM's timer) instead of 54149.919, seeded with 224's sod/1103;
# its end state vs 224's sod/1104 and vs the chain's 15:02:30 engine_1103 (twe_split, all / SH / SZ); stopcmp.py sums it up.
set -u; PY=/opt/anaconda3/envs/crucible/bin/python; REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp; G=/work/gt79x/ff43
D=20261103; cd /work/crucible
for F in xtp datayes; do
  O=/work/twe/stop/$F; mkdir -p $O; if [ $F = xtp ]; then L=/work/tickaudit_lake_xtp; else L=/work/tickaudit_lake; fi
  CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv taskset -c 8-25,48,49,72,73 \
    $PY research/engine/run_cpp.py --date $D --universe pm:$SOD/$D.jz --prev $SOD/$D.jz --lake $L --snap-source $F --local-source $F \
    --sod-prod $REF --stop 54600 --out $O --work $O/work --threads 12 > $O/engine.log 2>&1; command rm -rf $O/work
  $PY $G/twe_split.py $O/engine_$D.json.gz $SOD/20261104.jz $O/v224 > /dev/null 2>&1
  $PY $G/twe_split.py $O/engine_$D.json.gz /work/twe/$F/state/engine_$D.json.gz $O/v1502 > /dev/null 2>&1
  $PY $G/stopcmp.py /work/twe/$F/cmp/${D} $O/v224 $O/v1502 > $O/summary.txt 2>&1
  echo "$(date +%T) done twe/stop1510 $F $(head -n 1 $O/summary.txt)" >> /work/status/jobq_ends.log
done
