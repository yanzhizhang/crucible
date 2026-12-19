#!/bin/bash
# Backs: TWE swap after gate 3 PASS. /work/crucible's knobs.hpp = fb8dfd0 + a local CRUCIBLE_ZZAL_DUMP line, so 31196a1's 3 knob lines are
# patched INTO it (not replaced). The gate-3 tree is rebuilt with the merged knobs.hpp, one check run (xtp 1104 warm) must reproduce gate 3's
# state.json and events.bin md5, then lake/export/run_cpp, the merged knobs.hpp and the built engine + stamp go into /work/crucible.
set -u; G=/work/twe/gate3; T=$G/tree/research/engine; E=/work/crucible/research/engine; U=/work/twe/up3; PY=/opt/anaconda3/envs/crucible/bin/python
REF=/work/pm_ref/224/prodfiles; SOD=$REF/h/HS300/sod/p1_intrading_dcp; O=$G/check/20261104; out=$G/swap.txt; : > $out
m() { md5sum < "$1" | cut -c1-12; }
[ "$(m $E/lake.py) $(m $E/export.py) $(m $E/run_cpp.py) $(m $E/cpp/knobs.hpp)" = "9a8f95920319 2690daacbc33 ee61ba334a48 a25f4d8e9c2e" ] || { echo "precheck: /work/crucible files changed, stop" >> $out; exit 1; }
command cp -f $E/cpp/knobs.hpp $U/knobs.hpp.local; patch -s -o $U/knobs.hpp.merged $U/knobs.hpp.local < $U/knobs31.diff >> $out 2>&1 || { echo "patch failed" >> $out; exit 1; }
echo "merged knobs $(m $U/knobs.hpp.merged): $(diff $U/knobs.hpp.local $U/knobs.hpp.merged | grep -c '^>') lines added, $(diff $U/knobs.hpp.local $U/knobs.hpp.merged | grep -c '^<') removed" >> $out
command cp -f $U/knobs.hpp.merged $T/cpp/knobs.hpp
( cd $T && $PY -c "import run_cpp as r; print('built', r.ensure_binary())" ) >> $out 2>&1 || { echo "build failed" >> $out; exit 1; }
command rm -rf $O; mkdir -p $O
( cd $G/tree; CRUCIBLE_EG_OPEN_SRC=both CRUCIBLE_LAKE_CACHE=$G/cache CRUCIBLE_PARAM_CHECK=warn CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=/work/crucible_data/private/runtime_consts.tsv \
  taskset -c 8-25,48,49,72,73 $PY research/engine/run_cpp.py --date 20261104 --universe pm:$SOD/20261104.jz --prev $SOD/20261104.jz --lake /work/tickaudit_lake_xtp \
  --snap-source xtp --local-source xtp --sod-prod $REF --out $O --work $O/work --threads 12 --keep > $O/engine.log 2>&1 ) || { echo "check run rc!=0" >> $out; exit 1; }
se=$(md5sum < $(find $O/work -name state.json | head -1) | cut -c1-16); ev=$(md5sum < $(find $O/work -name events.bin | head -1) | cut -c1-16)
ws=$(grep "^warm 20261104 state.json " $G/md5.txt | awk '{print $4}'); we=$(grep "^warm 20261104 events.bin " $G/md5.txt | awk '{print $4}')
echo "check 1104: state $se (gate $ws), events $ev (gate $we)" >> $out; find $O -name events.bin -o -name levels.bin | xargs command rm -f
[ "$se" = "$ws" ] && [ "$ev" = "$we" ] || { echo "$(date +%T) done twe/swap3 CHECK FAIL (not swapped; $out)" >> /work/status/jobq_ends.log; exit 1; }
[ "$(m $E/lake.py) $(m $E/export.py) $(m $E/run_cpp.py) $(m $E/cpp/knobs.hpp)" = "9a8f95920319 2690daacbc33 ee61ba334a48 a25f4d8e9c2e" ] || { echo "files changed during check, stop" >> $out; exit 1; }
X=$E/cpp/build; for f in lake.py export.py run_cpp.py cpp/knobs.hpp cpp/build/engine cpp/build/engine.srcmd5; do command cp -f $E/$f $U/$(basename $f).bak_be6555f; done
for f in lake.py export.py run_cpp.py cpp/knobs.hpp; do command cp -f $T/$f $E/$f.new; done; command cp -f $T/cpp/build/engine $X/engine.new; command cp -f $T/cpp/build/engine.srcmd5 $X/engine.srcmd5.new
for f in lake.py export.py run_cpp.py cpp/knobs.hpp; do command mv -f $E/$f.new $E/$f; done; command mv -f $X/engine.new $X/engine; command mv -f $X/engine.srcmd5.new $X/engine.srcmd5
st=$( cd $E && $PY -c "import run_cpp as r; from pathlib import Path; h=r.src_hash(r.engine_srcs(r.CPP), r.CPP); print('stamp ok' if Path('cpp/build/engine.srcmd5').read_text().strip()==h else 'STAMP MISMATCH '+h)" 2>&1 | tail -1 )
echo "swapped: $(m $E/lake.py) $(m $E/export.py) $(m $E/run_cpp.py) $(m $E/cpp/knobs.hpp) engine $(m $X/engine); $st" >> $out
W="$(for c in xtp datayes; do tail -n 1 /work/twe/$c/chain.log | awk -v c=$c '{print c" after "$2}'; done | tr '\n' ' ')"
echo "$(date +%T) done twe/swap3: 31196a1 (+local ZZAL_DUMP knob) in /work/crucible at $W; $st" >> /work/status/jobq_ends.log
