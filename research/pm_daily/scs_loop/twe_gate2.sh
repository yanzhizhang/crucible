#!/bin/bash
# Backs: TWE export speedup gate 2 (crucible af5d3bd: lake cache + no missed() + eg_open CED + threaded assembly + tofile). Latest
# lake.py / export.py / run_cpp.py in a tree copy; xtp 1104 / 1105 with the cache cold then warm, CRUCIBLE_EG_OPEN_SRC=both; md5 of the
# 5 work files vs gate 1's old-path (CRUCIBLE_LAKE_CACHE=off) runs. On PASS (all equal, EG_OPEN 0 differ) the three files go into
# /work/crucible if its copies are still be6555f's; the chains pick them up on their next day. usage: twe_gate2.sh <dir with the 3 files>
set -u; G=/work/twe/gate2; G1=/work/twe/gate; PY=/opt/anaconda3/envs/crucible/bin/python; REF=/work/pm_ref/224/prodfiles
SOD=$REF/h/HS300/sod/p1_intrading_dcp; CPUS=8-25,48,49,72,73; E=/work/crucible/research/engine; NEW=$1
while pgrep -f "bash twe_gate.sh" > /dev/null; do sleep 30; done
command rm -rf $G; mkdir -p $G; rsync -a $G1/tree/ $G/tree/; for f in lake.py export.py run_cpp.py; do command cp -f $NEW/$f $G/tree/research/engine/$f; done
( cd $G/tree/research/engine; md5sum lake.py export.py run_cpp.py | cut -c1-12 | tr '\n' ' ' ) > $G/gate.txt; echo >> $G/gate.txt
one() {
  local M=$1 D=$2 O=$G/run/$1/$2; mkdir -p $O; t0=$(date +%s)
  ( cd $G/tree; CRUCIBLE_EG_OPEN_SRC=both CRUCIBLE_LAKE_CACHE=$G/cache CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1     CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv taskset -c $CPUS $PY research/engine/run_cpp.py --date $D     --universe pm:$SOD/$D.jz --prev $SOD/$D.jz --lake /work/tickaudit_lake_xtp --snap-source xtp --local-source xtp --sod-prod $REF     --out $O --work $O/work --threads 12 --keep > $O/engine.log 2>&1 ); local rc=$?
  echo "$M $D rc=$rc $(( $(date +%s) - t0 ))s $(grep -h "load_events stages" $O/engine.log | cut -d: -f2-) | $(grep -h "EG_OPEN" $O/engine.log | cut -c1-160)" >> $G/gate.txt
  ( cd $O/work; for f in events.bin levels.bin chan.bin egopen.bin state.json; do p=$(find . -name $f | head -1); echo "$M $D $f $([ -n "$p" ] && md5sum < $p | cut -c1-16 || echo missing)"; done ) >> $G/md5.txt
}
for M in cold warm; do one $M 20261104 & sleep 5; one $M 20261105; wait; done
grep "^off " $G1/md5.txt >> $G/md5.txt
for D in 20261104 20261105; do for f in events.bin levels.bin chan.bin egopen.bin state.json; do
  n=$(grep " $D $f " $G/md5.txt | awk '{print $4}' | sort -u | wc -l); echo "$D $f distinct md5 $n $(grep " $D $f " $G/md5.txt | awk '{print $1"="$4}' | tr '\n' ' ')"; done; done >> $G/gate.txt
V=PASS; grep -q "distinct md5 [^1]" $G/gate.txt && V=FAIL; grep -q "missing" $G/md5.txt && V=FAIL
grep "EG_OPEN" $G/gate.txt | grep -qvE " 0 differ" && V=FAIL; grep -q "EG_OPEN" $G/gate.txt || V="FAIL(no EG_OPEN line)"
echo "GATE $V" >> $G/gate.txt; find $G/run -name events.bin -o -name levels.bin | xargs command rm -f
if [ "$V" = PASS ] && [ "$(md5sum < $E/lake.py | cut -c1-32)" = 9a8f95920319be8efb7251741fd8956b ] && [ "$(md5sum < $E/export.py | cut -c1-32)" = 2690daacbc33478238402a8d850caa3e ] && [ "$(md5sum < $E/run_cpp.py | cut -c1-32)" = ee61ba334a48650e4a643f7c6750b012 ]; then
  mkdir -p /work/twe/up2; for f in lake.py export.py run_cpp.py; do command cp -f $E/$f /work/twe/up2/$f.bak_be6555f; command cp -f $NEW/$f $E/$f.new && command mv -f $E/$f.new $E/$f; done
  W="$(for c in xtp datayes; do tail -n 1 /work/twe/$c/chain.log | awk -v c=$c '{print c" after "$2}'; done | tr '\n' ' ')"
  echo "$(date +%T) done twe/gate2 PASS: swapped af5d3bd tree into /work/crucible at $W" >> /work/status/jobq_ends.log
else echo "$(date +%T) done twe/gate2 $V (not swapped; see /work/twe/gate2/gate.txt)" >> /work/status/jobq_ends.log; fi
