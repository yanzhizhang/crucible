#!/usr/bin/env bash
# Our own T0 strategy, one round on 97 (foreground, CPUS-limited): the passive (maker) T0 backtest (maker_t0) on an
# existing prediction panel's saved predictions ($P/preds.parquet: date, sid, t, pred_*).
#   CPUS=16 bash research/strategy/run_strategy.sh 2>&1 | tee data/reports/strategy_round1.txt
set -u
CPUS=${CPUS:-256}
ALL=$(nproc --all); [ "$CPUS" -gt "$ALL" ] && CPUS=$ALL
export POLARS_MAX_THREADS=$CPUS OMP_NUM_THREADS=4 OPENBLAS_NUM_THREADS=4 MKL_NUM_THREADS=4
run() { taskset -c 0-$((CPUS - 1)) nice -n 5 python -u "$@"; }
P=data/reports/stage7/dense; O=data/reports/strategy
mkdir -p $O
[ -f $P/preds.parquet ] || { echo "no $P/preds.parquet"; exit 1; }

echo "### passive T0 backtest"
run research/strategy/maker_t0.py --preds $P/preds.parquet --targets 100,300,1000 --holds 300,900,1800 --queues 1.0,0.5 \
  --out $O > $O/maker.txt 2>&1 || tail -5 $O/maker.txt

echo
echo "########## SUMMARY (photograph from here) ##########"
sed -n '/^== passive T0/,$p' $O/maker.txt | grep -vE "^│ (---|str|f64|u32|i64|bool)|^shape"
