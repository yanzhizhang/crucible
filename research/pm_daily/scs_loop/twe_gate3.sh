#!/bin/bash
# Backs: TWE export gate 3 (crucible 31196a1, signed off by crucible). xtp 1104 / 1105: a be6555f run (/work/crucible, cache off) and the
# 31196a1 tree run off / cold / warm / warm2 (EG_OPEN both). PASS iff (1) 31196a1 runs: 1 distinct md5 per file per day; (2) state.json =
# be6555f's; (3) events multiset digest (evset.py) and chan by sid (chansort.py) = be6555f's; (4) EG_OPEN 0 differ. On PASS: lake.py,
# export.py, run_cpp.py, cpp/knobs.hpp and the gate tree's built engine (+ stamp) go into /work/crucible if those are still be6555f's.
set -u; G=/work/twe/gate3; PY=/opt/anaconda3/envs/crucible/bin/python; REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp
CPUS=8-25,48,49,72,73; E=/work/crucible/research/engine; NEW=$1; T=/work/gt79x/ff43
command rm -rf $G; mkdir -p $G; rsync -a /work/twe/gate2/tree/ $G/tree/; command rm -rf $G/tree/research/engine/cpp/build/CMakeCache.txt $G/tree/research/engine/cpp/build/CMakeFiles
for f in lake.py export.py run_cpp.py; do command cp -f $NEW/$f $G/tree/research/engine/$f; done; command cp -f $NEW/knobs.hpp $G/tree/research/engine/cpp/knobs.hpp
( cd $G/tree/research/engine && $PY -c "import run_cpp as r; print('built', r.ensure_binary())" ) > $G/build.log 2>&1 || { echo "build failed" > $G/gate.txt; exit 1; }
one() {  # one <mode> <D>
  local M=$1 D=$2 O=$G/run/$1/$2 C=$G/cache R=$G/tree; mkdir -p $O; [ $M = off ] && C=off; [ $M = base ] && { C=off; R=/work/crucible; }; t0=$(date +%s)
  ( cd $R; CRUCIBLE_EG_OPEN_SRC=both CRUCIBLE_LAKE_CACHE=$C CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv     taskset -c $CPUS $PY research/engine/run_cpp.py --date $D --universe pm:$SOD/$D.jz --prev $SOD/$D.jz --lake /work/tickaudit_lake_xtp --snap-source xtp     --local-source xtp --sod-prod $REF --out $O --work $O/work --threads 12 --keep > $O/engine.log 2>&1 ); local rc=$?
  echo "$M $D rc=$rc $(( $(date +%s) - t0 ))s $(grep -h "load_events stages" $O/engine.log | cut -d: -f2-) | $(grep -h "EG_OPEN snap" $O/engine.log | cut -c1-120)" >> $G/runs.txt
  ( cd $O/work; for f in events.bin levels.bin chan.bin egopen.bin state.json; do p=$(find . -name $f | head -1); echo "$M $D $f $([ -n "$p" ] && md5sum < $p | cut -c1-16 || echo missing)"; done
    echo "$M $D evset $($PY $T/evset.py $(find . -name events.bin | head -1) | cut -d' ' -f1)"
    echo "$M $D chansort $($PY $T/chansort.py $(find . -name chan.bin | head -1) | sed 's/.*sorted //' | cut -d' ' -f1)" ) >> $G/md5.txt
  find $O -name events.bin -o -name levels.bin | xargs command rm -f
}
for M in base off cold warm warm2; do one $M 20261104 & sleep 5; one $M 20261105; wait; done
V=PASS; for D in 20261104 20261105; do
  for f in events.bin levels.bin chan.bin egopen.bin state.json; do n=$(grep -E "^(off|cold|warm|warm2) $D $f " $G/md5.txt | awk '{print $4}' | sort -u | wc -l)
    echo "1 $D $f distinct $n"; [ $n = 1 ] || V=FAIL; done
  for k in state.json evset chansort; do b=$(grep "^base $D $k " $G/md5.txt | awk '{print $4}'); n=$(grep -E "^(off|cold|warm|warm2) $D $k " $G/md5.txt | awk -v b=$b '$4!=b' | wc -l)
    echo "2/3 $D $k base $b, runs differing $n"; [ $n = 0 ] && [ -n "$b" ] || V=FAIL; done
done > $G/gate.txt
grep -E "^(off|cold|warm|warm2) " $G/runs.txt | grep -q "EG_OPEN snap" || V="FAIL(no EG_OPEN)"; grep -E "EG_OPEN snap" $G/runs.txt | grep -qv " 0 differ" && V=FAIL
grep -q missing $G/md5.txt && V=FAIL; echo "GATE $V" >> $G/gate.txt
X=/work/crucible/research/engine/cpp/build
if [ "$V" = PASS ] && [ "$(md5sum < $E/lake.py | cut -c1-32)" = 9a8f95920319be8efb7251741fd8956b ] && [ "$(md5sum < $E/export.py | cut -c1-32)" = 2690daacbc33478238402a8d850caa3e ] \
   && [ "$(md5sum < $E/run_cpp.py | cut -c1-32)" = ee61ba334a48650e4a643f7c6750b012 ] && [ "$(md5sum < $E/cpp/knobs.hpp | cut -c1-32)" = 738972d02ab8bf3b93cf6700254f727a ]; then
  mkdir -p /work/twe/up3; for f in lake.py export.py run_cpp.py cpp/knobs.hpp cpp/build/engine cpp/build/engine.srcmd5; do command cp -f $E/$f /work/twe/up3/$(basename $f).bak_be6555f; done
  for f in lake.py export.py run_cpp.py cpp/knobs.hpp; do command cp -f $G/tree/research/engine/$f $E/$f.new; done
  command cp -f $G/tree/research/engine/cpp/build/engine $X/engine.new; command cp -f $G/tree/research/engine/cpp/build/engine.srcmd5 $X/engine.srcmd5.new
  for f in lake.py export.py run_cpp.py cpp/knobs.hpp; do command mv -f $E/$f.new $E/$f; done; command mv -f $X/engine.new $X/engine; command mv -f $X/engine.srcmd5.new $X/engine.srcmd5
  ( cd $E && $PY -c "import run_cpp as r; from pathlib import Path; h=r.src_hash(r.engine_srcs(r.CPP), r.CPP); print('stamp ok' if Path('cpp/build/engine.srcmd5').read_text().strip()==h else 'STAMP MISMATCH '+h)" ) >> $G/gate.txt 2>&1
  W="$(for c in xtp datayes; do tail -n 1 /work/twe/$c/chain.log | awk -v c=$c '{print c" after "$2}'; done | tr '\n' ' ')"
  echo "$(date +%T) done twe/gate3 PASS: swapped 31196a1 tree into /work/crucible at $W($(tail -n 1 $G/gate.txt))" >> /work/status/jobq_ends.log
else echo "$(date +%T) done twe/gate3 $V (not swapped; /work/twe/gate3/gate.txt)" >> /work/status/jobq_ends.log; fi
