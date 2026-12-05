#!/usr/bin/env bash
# cut_day.sh <D> <prev D> <src rings dir> <HHMMSS> ... : PM replays of day D on its rings cut at each wall-clock time
# (cut_rings.py), all in parallel, seed = dc_day's default (224's sod/<D>.jz = end of prev D), dumpCp on. Each cut's dump is
# PM's state at that moment (a sentinel record past the close ends each replay: cut_rings.py). Run dirs
# /work/pmrun/cut/<D>/<HHMMSS>; logs <HHMMSS>.log there. env: SIDS = the universe file (default <src rings dir>/../sids.txt), plus dc_day.sh's.
set -u
D=$1; P=$2; SRC=$3; shift 3; B=/work/pmrun/cut/$D; mkdir -p $B; PY=/opt/anaconda3/envs/crucible/bin/python
H=$(dirname "$(readlink -f "$0")"); U=${SIDS:-$(dirname $SRC)/sids.txt}; [ -s $U ] || { echo "no universe $U"; exit 1; }
for T in "$@"; do
  ( R=$B/$T; mkdir -p $R
    [ -s $R/rings/datayes_shares_buffer ] || $PY $H/cut_rings.py $SRC $R/rings $D $T $U > $B/$T.cut.log 2>&1
    RDIR=$R LOCK=$B/$T.lock bash /work/pmrun/dc/dc_day.sh $D $P lake > $B/$T.log 2>&1
    echo "$T $(cat $B/$T.cut.log | tr '\n' ' ') | $(grep -E 'pm rc=' $B/$T.log) | dump $(stat -c %s $R/dump_end.jz 2>/dev/null)" ) &
done
wait; echo CUT_DONE $D $(date +%T)
