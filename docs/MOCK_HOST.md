# Mock host for strategy plugins (run_s)

A lightweight host that loads a chrono strategy plugin (`run_s.so`, PM's runS rewrite) and drives it over one day of
market data and alpha signals, without chrono, for research backtests. Code: `research/strategy/mock_host/`.

The plugin source and the plugin contract stay in sht-demo (`chrono/cpp/strategy_plugins/run_s/`,
`chrono/cpp/chrono/strat/strategy.hpp`) and are compiled unchanged from there, read-only. No shim is needed: the
contract header and the headers it includes are header-only for what a host and a plugin use.

## What the host does

Plugin contract implemented (both directions, as chrono's strategy_manager does it):

| direction | calls |
|---|---|
| host -> plugin | `create` through the exported `chrono_plugin` descriptor (dlopen), `initialize`, `on_position` once per held or base symbol in code order then `on_asset` (boot), `on_lv2`, `on_signal`, `on_order_changed`, `on_trade_event`, `on_asset`, `on_error_cancel` (only with cancel failures configured), and the `store_position` / `store_asset` caches behind `position()` / `asset()` |
| plugin -> host | `strategy_order_placer::insert_order` / `cancel` (through `strategy::insert_order` / `cancel_order`), and the `log_sink` every plugin log line goes through (decoded into `plugin.log`) |

Order life cycle, as chrono reports it to a plugin:
- `insert_order` returns the order idx at once; the request is handled after the plugin's callback returns (chrono:
  everything goes through the ring), so a plugin is never re-entered from its own call.
- Checks, in chrono's order: the symbol has had a book, a positive price, lot rounding by board (STAR 200 then 1,
  ChiNext 100 / 100, BJ 100 / 1, else 100 / 100; a quantity rounded to 0 is rejected), the board's maximum order size,
  the limit band of the latest book (0 = no band = passes), then the strategy's own account: cash for a buy, T+1
  sellable for a sell, then the optional chrono risk rules (below: order_rate, then trading_window). A failed check is
  one `on_order_changed(rejected)`, no ack.
- Accepted: one `on_order_changed(working)` (the ack), then fills, then one terminal push (`filled` / `canceled`). The
  view's `qty` is the quantity asked; the fills count against the rounded quantity.
- Fill: `on_asset`, then `on_trade_event(idx, px, qty)`; when the order is complete, `on_asset` and
  `on_order_changed(filled)`.
- Cancel: `cancel_order` returns false for an unknown or finished order or while a cancel is in flight; otherwise the
  cancel is acked at once (no push) and the order ends with `on_order_changed(canceled)`, `canceled_qty` = the leaves,
  `cancel_time_ns` = the host time. A cancel that arrives after the order filled is dropped silently (chrono pushes
  nothing for it either). With cancel failures configured (below) a cancel may instead be rejected or lost.

## Optional chrono behaviour (all off by default)

With none of the options below the host behaves exactly as before (same orders.csv, same tests). All times are the host's
logical clock, never the wall clock.

**trading_window** (chrono `exec/risk/rules/trading_window.hpp`, windows parsed with chrono's own
`exec/risk/risk_config.hpp` `parse_time_windows`, included from sht-demo): an order is accepted only when the host time,
as Beijing local HHMM (chrono reads the machine's zone at boot; the colo hosts run Beijing time), is inside one of the
windows, each `[begin, end)`. Windows string `930-1130,1300-1457` by default (chrono's `default_trading_windows`); write
`1300-1500` to allow the close auction. A host time <= 0 passes (chrono: no clock yet). A bad string is a config error
(the host throws). Cancels are never window-checked. Veto reason: `outside_session (rule 'trading_window')`.

**order_rate** (chrono `exec/risk/rules/order_rate.hpp`): a token bucket of `burst` tokens, full at the start. Checking
an order refills by `elapsed s x max_orders_per_sec` since the previous check, capped at `burst`, and needs >= 1 token;
an accepted order spends one (chrono: `on_insert` once the order is sent). A cancel is never checked: each cancel sent
spends one and may drive the bucket negative, so orders after a burst of cancels wait longer. Only a check refills.
`max_orders_per_sec <= 0` passes everything; `burst <= 0` with a positive rate never refills, so every order is vetoed
(as in chrono; the host logs a WARN). Veto reason: `order_rate_exceeded (rule 'order_rate')`. As in chrono's
`account_gate::check`, the rules run after the strategy's own cash / sellable check, order_rate before trading_window.

**Broker cancel failures** (chrono `strat/strategy_manager.cpp` `on_cancel_rsp` and `exec/account_gate.cpp`
`on_cancel_rsp` / `scan_timeouts`, plugin side `strat/strategy.hpp` `cancel_error`): each cancel that reaches the
"broker" (the order is still working) is classified once, first match wins: reject symbols, every Nth (count of cancels
sent, from 1), reject probability; then the same three for timeouts. The probabilities are seeded draws (splitmix64), made
only when > 0, so a run is reproducible.
- reject: the broker refuses the cancel. The order keeps working (and filling); the plugin gets
  `on_error_cancel(view, not_cancelable)` once; the cancel stays in flight (`cancel_order` returns false) and its
  watchdog is re-armed at the reject. If the order ends first, the outcome is the ordinary `on_order_changed`; if not,
  `ack_timeout_ms` after the reject the cancel is cleared and the plugin gets `on_error_cancel(view, timeout)`.
- timeout: the cancel is lost, no answer ever. `ack_timeout_ms` after the send the cancel is cleared and, if the order
  still works, the plugin gets `on_error_cancel(view, timeout)` and may `cancel_order` again (a new cancel, classified
  afresh).
- The watchdog runs at the start of every book and signal (before matching), as chrono scans on its core sweep; a
  re-cancel from `on_error_cancel` is handled at once. A finished order never gets `on_error_cancel`.
- Every cancel sent spends an order_rate token, whatever its fate. Not modelled: a late answer to a lost cancel.

| config (`host_config`) | `mock_host` option | default |
|---|---|---|
| `risk.trading_window` + `risk.windows` | `--trading-window W` (`default` = `930-1130,1300-1457`) | off |
| `risk.utc_offset_s` | - | 28800 (Beijing) |
| `risk.order_rate` + `risk.max_orders_per_sec` | `--order-rate R` | off |
| `risk.burst` | `--order-burst N` | 0 |
| `cancel_fail.reject_every` / `timeout_every` | `--cancel-reject-every N` / `--cancel-timeout-every N` | 0 = off |
| `cancel_fail.reject_symbols` / `timeout_symbols` | `--cancel-reject-symbols A,B` / `--cancel-timeout-symbols A,B` | none |
| `cancel_fail.reject_prob` / `timeout_prob` | `--cancel-reject-prob P` / `--cancel-timeout-prob P` | 0 |
| `cancel_fail.seed` | `--cancel-seed N` | 1 |
| `cancel_fail.ack_timeout_ms` | `--cancel-ack-timeout-ms N` (chrono `order_watch.cancel_ack_timeout_ms`) | 2000 |

Fill model: far touch, immediate, capped at the touch size. A working buy with price >= ask1 fills min(leaves, ask1
size) at ask1 on each later book of its symbol, until done; a sell is the mirror at bid1. Orders of one side share the
touch size of one book in order of placement. An order that does not cross rests until it is cancelled. The order
never fills on the book it was decided on: the first chance is the next book of that symbol.

Account: one strategy sub-account. Opening holdings from chrono's `holding_csv` (`symbol,yesterday_qty,today_qty,
sellable_qty[,avg_cost]`), cash = capital - holding cost, base from `base_position_csv` (`sid,pos_adj`). Sellable =
opening sellable - sold - pending sells (shares bought today are not sellable); buy orders hold cash for their leaves at
their own price. Fees are optional (`--commission-bps`, `--stamp-bps`; 0 by default).

Clock: logical only. The host time is the local receive time of the current event (a book's local time, its exchange
time when it has none; a signal's delivery time). Books and signals are merged by time, a book first on a tie. Signals
are numbered from 1 (`signal::seq`) as chrono's signal source does and the prediction is passed through unchanged. The
same inputs give byte-identical outputs.

## Not simulated

- No queue position: a passive order never fills, however long it rests (a queue model on our order book is planned).
- Only the first level fills; no walk through the book, no market impact, no fill from trades between two books.
- No latency between an order and the exchange beyond "the next book of the symbol"; acks and cancels are instant.
- Cancel failures only when configured, and only the two outcomes above; no insert-side broker reject, no
  first-report / exchange-confirm timeouts, no broker disconnect.
- chrono risk rules other than the price band, the lot / size checks and the optional trading_window / order_rate:
  daily order count, self-cross, account freeze, price cage, fat finger, trading halt are not applied.
- No intraday restart, no order journal, no `trk` lines; no off-colo signal noise (chrono adds it outside its colo
  hosts).
- One strategy per run.

## Build and test (WSL / Linux)

```bash
bash research/strategy/mock_host/build.sh
```

It builds `run_s.so` from sht-demo, the host and the tests into `/work/crucible_mock_host` (override with `BUILD=`;
`SHT_DEMO=` when sht-demo is not beside crucible), runs the unit tests and an end-to-end run of the real `run_s.so`
over a synthetic day (size_mode `fit` with the example config, and size_mode `pm` with the example config and
sc.p3), the same two under cancel failures + order_rate + trading_window, two driver runs (plain, and with those
options), then the lake converter's tests on synthetic parquet files (`SKIP_PY=1` skips them).

## Run

```bash
B=/work/crucible_mock_host/build
$B/mock_host --plugin $B/run_s.so --params config2_HS300.json --params-json '{"size_mode":"pm","daily_csv":"daily.csv"}' \
  --holding holding.csv --base base.csv --capital <yuan> --md md.bin --signals sig.bin --out <dir>
$B/mock_host ... --synthetic [--date D --symbols A,B --seed N --dump-synthetic]   # synthetic day instead of files
```

`--params` is the plugin's params file (PM's config2_HS300.json; run_s looks for sc.p3.json beside it unless
`alg_cfg` names it), `--params-json` the inline params applied before it. `mock_host --help` lists every option.

Outputs in `<dir>`:

| file | content |
|---|---|
| orders.csv | one row per order event: `ts_ns,time,event,idx,symbol,side,px,qty,eff_qty,fill_px,fill_qty,cum_filled,leaves,sig,reason`; events NEW (the plugin's call), REJECT, ACK, FILL, CXL (cancel call), CXL_REJECT (broker refused the cancel), CXL_LOST (the cancel will get no answer; the host's decision, not something a plugin sees), CXL_TIMEOUT (`on_error_cancel(timeout)` pushed), CANCELED, FILLED; `time` is Beijing HH:MM:SS.mmm |
| positions.csv | per symbol at the end: yesterday / today / sold / total / sellable / base, gap = total - base, bought and sold quantity and amount, fees, last mid, PnL marked to the last mid |
| account.csv | capital, cash, frozen cash, market value, NAV, PnL |
| summary.txt | counts (books, signals, orders, rejects, fills, cancels, WARN / ERROR lines -- the host's own reject lines are WARN and counted too) and the orders still working; with the rules on also `risk_window_rejects`, `risk_rate_rejects`, `rate_orders`, `rate_cancels`, `rate_tokens_end`; with cancel failures on `cancels_sent`, `cancel_rejects`, `cancel_lost`, `cancel_timeouts` |
| plugin.log | every plugin log line at the host time; in size_mode pm one `pm order` line per order with its decision inputs |

For a comparison with PM's `place_order` log lines, the NEW rows of orders.csv (time, symbol, side, px, qty, sig) and
the `pm order` lines of plugin.log are the ones to join.

## Reconcile with the live chrono log

`reconcile.py` compares a mock run with the chrono log of the same day from 224, where the same plugin ran live. It
reads only the log's `trk` lines (the script contract of chrono's `core/analytics_core.cpp`; parser copied from
`chrono/tools/pnl_report.py`, no sht-demo import) and the run dir's `orders.csv` / `summary.txt` / `sig.bin`.

```bash
uv run python research/strategy/mock_host/reconcile.py --live "<chrono_logs>/*_<D>_*.log" --strategy <id> \
    --mock <run dir> [--mock-signals <sig.bin>] [--out <dir>]
```

- Per symbol, mock / live / live - mock, count and qty, all / buy / sell: strategy orders (ORD vs NEW), orders sent
  (SEND with broker_idx != 0 vs ACK), rejects (REJ + INS_REJ + SEND failed on the spot vs REJECT), cancels sent (CXL
  vs CANCELED + CXL_REJECT + CXL_LOST), fills (TRD applied > 0, deduped as pnl_report does vs FILL), orders canceled
  (RPT status 4 vs CANCELED); p50 / p90 of signal -> order and signal -> send (live: SIG recv_ts -> ORD now -> SEND
  submit by sig; mock: delivery time in sig.bin -> NEW -> ACK, logical time); a TOTAL row.
- `--strategy` keeps one strategy: REJ / CXL / INS_REJ / RPT carry no strategy and are tied to it through ORD (idx)
  or SEND (broker_idx), per log file (an intraday restart restarts idx, sig and broker_idx).
- Rejects are also counted per reason, normalized (account prefix and strategy name dropped, numbers -> `#`), so a
  rate-limit gap (live `order_rate_exceeded`) shows directly. The live order_rate / trading_window settings are not
  read (the config is private); the summary shows what the log implies: those reject counts, the most sends (and
  sends + cancels, one token bucket) of the strategy's account in any 1 s / 100 ms, the span of the sends against the
  outside_session rejects.
- Outputs in `--out` (default `<run dir>/reconcile`): `reconcile_symbols.csv`, `reconcile_rejects.csv`,
  `reconcile_summary.txt` (day totals, latency, reject histogram, inferred settings, the top 20 symbols by the sum
  of |diff| over the five counts). Tested on synthetic logs only (`test_reconcile.py`).

## Real data: the lake adapter

`lake_to_md.py` turns tickaudit's lake into the host's two input files (layout in `md.hpp`: a 16-byte header, then
fixed-size little-endian records sorted by time).

```bash
# one day of stock snapshots, both exchanges merged by local time
uv run python research/strategy/mock_host/lake_to_md.py md --date D --source datayes \
    --symbols holding.csv --out <dir>/md.bin
# the alpha: column names are arguments; --date-col filters the day
uv run python research/strategy/mock_host/lake_to_md.py signals --in alpha.parquet --date D --date-col date \
    --symbol-col sid --local-col <local ts> --exch-col <exch ts> --value-col <value> \
    [--time-unit ns|us|ms|s|sod] [--latency-us N] [--value-scale X] --out <dir>/sig.bin
```

- md input: `<lake>/tick/<table>/day=D/source=S/data.parquet` for `sse_snap` / `szse_snap`, or the per-stream layout
  `<lake>/tick/<MIC>/<stream>/day=D/source=S/data.parquet` (resolved as `research/engine/lake.py` does). `*_stock`
  streams and A-share codes only. Scales and sentinels as `research/from_tickaudit.py`: SSE prices x1e3, quantities
  x1e3, value x1e5; SZSE preClose x1e4, other prices x1e6, quantities x1e2, value x1e4; INT64_MIN (absent) -> 0; the
  SZSE no-limit sentinel -> 0 (no band). The local time is `localNs`, or `timeNs` when the source has none.
  `--symbols` (a list, or a holding / universe csv) keeps the file small: a whole-market day is about 10 GB.
- The fixed-point integers are divided in numpy, not polars: polars computes `col / 1e3` as a multiplication by the
  reciprocal and can miss the nearest double by one bit (23400 / 1e3 -> 23.400000000000002). The same expression is in
  `from_tickaudit.v`.
- signals: `md_recv_ts_ns` = the alpha's local time (the receive time of the book it was built on: run_s in size_mode
  pm pairs an alpha with the book whose local time is at most `alpha_dur` earlier), `md_ts_ns` = its exchange time
  (the local time when `--exch-col` is not given), delivery = local time + `--latency-us`. Symbols may be `600000`,
  `600000.SH`, `600000.XSHG` or `SH600000`. Datetime columns are read as such (naive = Beijing time); `sod` = Beijing
  seconds of day. Rows with a null value are dropped and counted.
- Not built: a native C++ parquet reader (no Arrow in the host build). The adapter is tested on synthetic parquet
  files with the lake's schema only; its first run on a real lake day should be checked against a few rows of the
  source table.
