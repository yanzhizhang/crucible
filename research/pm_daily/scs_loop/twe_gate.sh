#!/bin/bash
# Backs: TWE export speedup gate (crucible 2b53c13). In a copy of /work/crucible with the new lake.py: xtp days 1104 and 1105,
# each run three times -- CRUCIBLE_LAKE_CACHE=off (old path), cache cold, cache warm (same cache dir again) -- seeded with 224's
# sod/<D>.jz, --keep. Then md5 of events.bin levels.bin chan.bin egopen.bin state.json per run; GATE PASS iff all equal per day.
# usage: twe_gate.sh <new lake.py>
set -u; G=/work/twe/gate; PY=/opt/anaconda3/envs/crucible/bin/python; REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp
CPUS=8-25,48,49,72,73; mkdir -p $G; command rm -rf $G/cache $G/run
rsync -a --exclude .git --exclude data /work/crucible/ $G/tree/; command cp -f $1 $G/tree/research/engine/lake.py
echo "tree lake.py $(md5sum < $G/tree/research/engine/lake.py | cut -c1-12)" > $G/gate.txt
one() {  # one <mode> <D>
  local M=$1 D=$2 O=$G/run/$1/$2 C; mkdir -p $O; C=$G/cache; [ $M = off ] && C=off; t0=$(date +%s)
  ( cd $G/tree; CRUCIBLE_LAKE_CACHE=$C CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv \
    taskset -c $CPUS $PY research/engine/run_cpp.py --date $D --universe pm:$SOD/$D.jz --prev $SOD/$D.jz --lake /work/tickaudit_lake_xtp \
    --snap-source xtp --local-source xtp --sod-prod $REF --out $O --work $O/work --threads 12 --keep > $O/engine.log 2>&1 ); local rc=$?
  echo "$M $D rc=$rc $(( $(date +%s) - t0 ))s $(grep -h "load_events stages" $O/engine.log | cut -d: -f2-)" >> $G/gate.txt
  ( cd $O/work; for f in events.bin levels.bin chan.bin egopen.bin state.json; do p=$(find . -name $f | head -1); echo "$M $D $f $([ -n "$p" ] && md5sum < $p | cut -c1-16 || echo missing)"; done ) >> $G/md5.txt
}
for M in off cold warm; do one $M 20261104 & sleep 5; one $M 20261105; wait; done
for D in 20261104 20261105; do for f in events.bin levels.bin chan.bin egopen.bin state.json; do
  n=$(grep " $D $f " $G/md5.txt | awk '{print $4}' | sort -u | wc -l); echo "$D $f distinct md5 $n $(grep " $D $f " $G/md5.txt | awk '{print $1"="$4}' | tr '\n' ' ')"; done; done >> $G/gate.txt
grep -q "distinct md5 [^1]" $G/gate.txt && echo "GATE FAIL" >> $G/gate.txt || echo "GATE PASS" >> $G/gate.txt
du -sh $G/cache >> $G/gate.txt; find $G/run -name events.bin -o -name levels.bin | xargs command rm -f
echo "$(date +%T) done twe/gate $(tail -n 2 $G/gate.txt | head -1)" >> /work/status/jobq_ends.log
