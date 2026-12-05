#!/usr/bin/env bash
# chain_days.sh <tag> <prev of first day> <D1> <D2> ... : day-chained PM replays (dc_day.sh, lake rings, dumpCp on), one day after
# another. D1's seed = SEED0 if set (a .jz path), else 224's sod/<D1>.jz (dc_day's default). Every later day's seed = the previous
# day's own dump_end.jz with the 14 day keys zeroed by strip14.py (the clearing 224's upstream job applies, docs/specs/INPUTS.md).
# Run dirs: /work/pmrun/chain/<tag>/<D>; per-day log <D>.log; dc_day compares each dump with 224's end-of-<D>.jz when it exists.
# env: STRIP (default /work/pmrun/dc/20261202zero/strip14.py: usage strip14.py <in.jz> <out.jz>), plus dc_day's own env.
set -u
T=$1; P=$2; shift 2; C=/work/pmrun/chain/$T; mkdir -p $C; PY=/opt/anaconda3/envs/crucible/bin/python
S=${STRIP:-/work/pmrun/dc/20261202zero/strip14.py}; [ -s $S ] || { echo "no $S"; exit 1; }; command cp -f $S $C/strip14.py
SEED=${SEED0:-}
for D in "$@"; do
  echo "== $T $D (prev $P) seed ${SEED:-224 sod} $(date +%T)"
  RDIR=$C/$D bash /work/pmrun/dc/dc_day.sh $D $P lake $SEED > $C/$D.log 2>&1
  grep -E "pm rc=|fatal lines|DC_DONE" $C/$D.log | tr '\n' ' '; echo
  [ -s $C/$D/dump_end.jz ] || { echo "no dump for $D: chain stops"; exit 1; }
  $PY $C/strip14.py $C/$D/dump_end.jz $C/seed_after_$D.jz > $C/strip_$D.log 2>&1 || { echo "strip failed for $D"; exit 1; }
  SEED=$C/seed_after_$D.jz; P=$D
done
echo CHAIN_DONE $T $(date +%T)
