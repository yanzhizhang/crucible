#!/bin/bash
# Backs: TWE gate. Is events.bin / chan.bin byte-deterministic on the unchanged path? xtp 1104 twice in /work/crucible (be6555f), --keep.
PY=/opt/anaconda3/envs/crucible/bin/python; REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp; D=20261104; G=/work/twe/det
command rm -rf $G; mkdir -p $G; cd /work/crucible
for r in a b; do ( CRUCIBLE_LAKE_CACHE=off CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv \
  taskset -c 8-25,48,49,72,73 $PY research/engine/run_cpp.py --date $D --universe pm:$SOD/$D.jz --prev $SOD/$D.jz --lake /work/tickaudit_lake_xtp \
  --snap-source xtp --local-source xtp --sod-prod $REF --out $G/$r --work $G/$r/work --threads 12 --keep > $G/$r.log 2>&1 ) & sleep 5; done; wait
for f in events.bin levels.bin chan.bin egopen.bin state.json; do echo "$f $(md5sum < $(find $G/a -name $f | head -1) | cut -c1-12) $(md5sum < $(find $G/b -name $f | head -1) | cut -c1-12)"; done > $G/det.txt
$PY /work/gt79x/ff43/evdet.py $(find $G/a -name events.bin) $(find $G/b -name events.bin) >> $G/det.txt 2>&1
find $G -name events.bin -o -name levels.bin | xargs command rm -f
echo "$(date +%T) done twe/det events determinism $(grep differing $G/det.txt | head -1)" >> /work/status/jobq_ends.log
