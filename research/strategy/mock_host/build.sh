#!/usr/bin/env bash
# Build and test the mock host (Linux / WSL). Build outputs go to $BUILD (default /work/crucible_mock_host), never the repo.
#   bash research/strategy/mock_host/build.sh            # build, unit + e2e tests, one synthetic driver run
#   SHT_DEMO=/path/to/sht-demo bash .../build.sh          # when sht-demo is not beside crucible
#   SKIP_PY=1 bash .../build.sh                          # skip the lake converter's pytest
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)                       # crucible
SHT_DEMO=${SHT_DEMO:-$(cd "$ROOT/../sht-demo" && pwd)}
OUT=${BUILD:-/work/crucible_mock_host}
mkdir -p "$OUT"

cmake -S "$HERE" -B "$OUT/build" -DCMAKE_BUILD_TYPE=Release -DSHT_DEMO="$SHT_DEMO" > "$OUT/cmake.log"
cmake --build "$OUT/build" -j"$(nproc)" 2>&1 | tail -n 3

echo "### unit + e2e tests"
"$OUT/build/mock_host_tests" --success=false

echo "### driver: run_s (example config) over a synthetic day"
RUN=$OUT/run_synth
mkdir -p "$RUN"
printf 'symbol,yesterday_qty,today_qty,sellable_qty,avg_cost\n600000.SH,10000,0,10000,10\n000001.SZ,10000,0,10000,10\n688001.SH,10000,0,10000,10\n' > "$RUN/holding.csv"
printf 'sid,pos_adj\n600000.SH,5000\n000001.SZ,5000\n688001.SH,5000\n' > "$RUN/base.csv"
"$OUT/build/mock_host" --plugin "$OUT/build/run_s.so" --params "$SHT_DEMO/chrono/cpp/strategy_plugins/run_s/config2_HS300.example.json" \
  --holding "$RUN/holding.csv" --base "$RUN/base.csv" --capital 2000000 --out "$RUN" --synthetic --dump-synthetic
cat "$RUN/summary.txt" | head -12

echo "### driver: the same day with chrono's trading_window + order_rate and broker cancel failures"
RUN2=$OUT/run_synth_hostile
mkdir -p "$RUN2"
"$OUT/build/mock_host" --plugin "$OUT/build/run_s.so" --params "$SHT_DEMO/chrono/cpp/strategy_plugins/run_s/config2_HS300.example.json" \
  --holding "$RUN/holding.csv" --base "$RUN/base.csv" --capital 2000000 --out "$RUN2" --synthetic \
  --trading-window default --order-rate 0.05 --order-burst 3 \
  --cancel-reject-every 3 --cancel-timeout-prob 0.2 --cancel-seed 7
sed -n '9p;13,$p' "$RUN2/summary.txt"

if [ -z "${SKIP_PY:-}" ]; then
  echo "### lake converter (synthetic parquet) + mock_host over its output"
  UV=$(command -v uv || echo "$HOME/.local/bin/uv")
  cd "$ROOT"
  export MOCK_HOST_BIN="$OUT/build/mock_host" RUN_S_SO="$OUT/build/run_s.so"
  export UV_PROJECT_ENVIRONMENT=${UV_PROJECT_ENVIRONMENT:-/work/crucible_venv}
  T=research/strategy/mock_host/test_lake_to_md.py
  if "$UV" run --no-sync python -c "import pytest" 2>/dev/null; then
    "$UV" run --no-sync python -m pytest -q -p no:cacheprovider "$T"
  else
    "$UV" run --no-sync python "$T"   # no pytest in this venv: the file's own runner
  fi
fi
