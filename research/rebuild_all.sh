#!/usr/bin/env bash
# Rebuild the tick history from the raw archives, overwriting: ticks (feitu where /data/feitu has the day, else the DataYes
# XTP packages), then the index snapshots.
#   CPUS=64 bash research/rebuild_all.sh 2>&1 | tee data/reports/rebuild_all.txt
# Logs per step in data/reports/rb_*.txt; photograph from the SUMMARY line down.
set -u
FROM=${FROM:-20260901}; TO=${TO:-20261106}
CPUS=${CPUS:-64}
R=data/reports; mkdir -p $R
t0=$(date +%s)
stamp() { echo "[$(( ($(date +%s) - t0) / 60 )) min] $*"; }

stamp "1/2 ticks $FROM..$TO (overwrite)"
CPUS=$CPUS bash research/backfill.sh $FROM $TO > $R/rb_ticks.txt 2>&1

stamp "2/2 index snapshots"
KINDS=index CPUS=$CPUS bash research/backfill.sh $FROM $TO > $R/rb_index.txt 2>&1
stamp "done"

echo
echo "########## SUMMARY rebuild_all (photograph from here) ##########"
echo "-- 1 ticks"
grep -cE "decoded in" $R/rb_ticks.txt | xargs echo "feitu days decoded:"; grep -E "^xtp:|no feitu" $R/rb_ticks.txt
grep -E "FAILED|holds parts" $R/rb_ticks.txt | head -5; grep -lE "holds parts|Traceback" $R/backfill_decode_*.txt $R/backfill_xtp.txt 2>/dev/null | head -5
echo "-- 2 index days on disk: $(ls -d /work/crucible_data/feitu_raw/kind=index/date=* 2>/dev/null | wc -l)"; grep -E "FAILED|Traceback" $R/rb_index.txt | head -3
