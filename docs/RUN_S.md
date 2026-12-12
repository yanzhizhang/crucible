# run_s -- PM's strategy plugin, decoded

State 2026-12-10. PM's strategy ("run_s") is the chrono plugin libcatchRun.so (`cts::qlive::runS`): it turns alpha
signals into orders. Its decision code has been read function by function from the unstripped 2026-12-04 build and
rewritten as `size_mode: "pm"` of our own plugin. This file is the overview; each fact lives in one place:

| doc | holds |
|---|---|
| docs/specs/RUN_S_ALG.md ("ALG") | the decision, sizing and order bookkeeping as decoded: formulas, guards, state, offsets |
| docs/specs/RUN_S_PLUGINS.md ("PLUGINS") | the binaries: builds, config keys read, the `prod` switch, build differences, the offline stack |
| docs/specs/PARAM_AUDIT_STRATEGY.md | parameter name -> meaning -> line of our code; rules not carried |
| docs/specs/STATIC_INPUTS.md | the daily tables behind mb / vr / msr |

## 1. What runS does

T+0 trading around a base position. The fund holds a CSI 300 base at index weights, rolled daily. A-shares settle T+1,
so an intraday alpha can only be acted on by selling shares already held and buying them back (or buying first and
selling old shares). The strategy's state per stock is pos = holding - base; the day should end near pos = 0.

How the decoded rule serves that:
- A no-trade band: the alpha must beat a cost (half spread + `cr`) before the target position moves, and the move is
  priced by a risk term (`vpen` x `vr`). The position limit is poscst = min(5 mb, `tqub`).
- A participation cap: our orders stay under 15 % of the market's volume in a decayed 300 s window, our own volume
  counted (0.15 / 0.85).
- Into the close: from `rvts` (the afternoon open) the penalty rises on the square root of time and the entry threshold
  falls linearly, so positions are worked back; the last 60 / 30 s only close or flatten.
- Orders cross: always the far touch, at most the touch's size; an unfilled order is cancelled `ttHold` after the book it
  was decided on, and the next decision re-prices from the current book.

## 2. Data flow: signal -> Check -> Alg -> orders -> fills

    chrono on_lv2 ----> runS::book2msg ----> Engine::onMdMsg ---+
                                                                 +--> qAlpEngine::Check --> Engine::toAlg
    chrono on_signal -> runS::signal2alpha -> Engine::onAlpEvent-+        |  (fail on a book: deferred run, TimerLoop)
                                                                          v
        AlgW::onInnerMsg (hours, sBook::Update, volume window, stale book, hs / mp / x3)
                                                                          v
        Alg::onInnerMsg: participation -> GTp -> cFtp -> liid -> send gate -> lthr -> cOrd -> clamp
                                                                          v
        LiveEs::Po -> dOrd -> PlaceExOrd -> runS::place_order -> chrono
                                                                          v
        chrono reports -> LiveEs::OnEOM (fill) / OnECM (cancel) / OnFCM (cancel failed) / OnFOM (final)
        Engine::Manage -> LiveEs::autoCxl -> cancelExOrd -> runS::cancel_order      (after every book event)

| step | what happens | ALG section |
|---|---|---|
| book in | stored as the stock's last book; stamp = chrono's receive time | 21 |
| alpha in | stored (value, time = the emitter's receive time of the book it was built on) | 21 |
| Check (prod only) | book fresher than 5 s; every alpha's time inside [book time, book time + dur] | 21 |
| dispatch | each book reaches the Alg at most once (prod): on its alpha, or `aDur` later without one | 21 |
| AlgW | hours gate, book update, market-volume window, 10 s stale-book cut, hs / mid / move from the previous close | 6, 19 |
| Alg | participation gate and winsdQty; target GTp; executable target cFtp; state liid; send gate; threshold lthr; order cOrd | 1-5 |
| hand-on | one child order per decision, no one-order-per-stock guard | 12, 15 |
| bookkeeping | pos (fills only), pp_ (signed open quantity), asq (sellable still free) | 11, 13-16 |
| cancel | once a second, orders older than their ttl; a failed cancel is retried 2 / 10 / 20 s later | 17, 18 |

PM runs the Engine on its own thread (TimerLoop on another) and LiveEs under a mutex; orders leave from the Engine
thread.

## 3. Inputs

| input | source | detail |
|---|---|---|
| config | `config2_HS300.json` (root + `trader`) and the sizing file `sc.p3.json` (`ahubs`) | keys: PLUGINS 3-4; meaning: PARAM_AUDIT table 1 |
| daily statistics mb / vr / msr | `<dataPath>/stats/sod/<D>.xr` = the ZZDS samplerS table dated D-1 (22-day medians) | ALG 7, 10; PLUGINS 8; STATIC_INPUTS |
| other daily files | `<dataPath>/index/index-<D>.xr`, `ex/ex-<D>.xr`, `sid2symbol/<D>.json` | PLUGINS 8 |
| start position | chrono's `on_position`, once per stock: yesterday, base, sellable, frozen | ALG 11 |
| alpha | chrono `signal`: prediction, md_recv_ts_ns, seq | ALG 21 |
| book | chrono `lv2`: local_ts, exchange_ts, cumulative volume, pre_close, level 1 | ALG 19, 21 |

## 4. What is built

sht-demo, branch `feat/run-s-pm`, `chrono/cpp/strategy_plugins/run_s/`:

| file | content |
|---|---|
| `alg.hpp` | sol::Alg and helpers as pure functions (ALG 1-7, 19-20) |
| `live_es.hpp` | LiveEs: pos / pp / asq, fills, cancels, the cancel sweep (ALG 11-18) |
| `run_s.cpp` | chrono hooks, config, Engine dispatch (ALG 6, 21), and the older fit path |

- `size_mode: "pm"` (commit 9218633) is PM's code path. It is NOT the default: `"fit"` / `"bang"`, the earlier rule
  fitted on PM's logs, still is. The decode refutes the fit's form (threshold in hs, cross / join split, `tqub` as a
  daily cap, a send interval); it stays only until pm has passed a replay.
- Required keys (commit fd6f29f): pm refuses to start when one of the eight keys PM reads without a default is missing
  (PARAM_AUDIT table 1).
- chrono plugin interface (commit 5815e72, not pushed; noted 2026-12-10): `strategy::initialize()` returns bool; a strategy
  that returns false fails chrono's bootstrap. run_s returns false when required pm keys are missing.
- Checked: GTp bit-equal on 22 log rows, send-or-not on 20 rows, side / price / quantity on 3 orders (ALG 9).
- Run once under chrono + the mock policyserver host (WSL, 2026-12-08, synthetic books, +1 / -1 alpha): wiring only --
  config, positions, dispatch, orders, fill bookkeeping. Not exercised: the cancel sweep, a failed cancel, a rejected
  order, the deferred run, the afternoon ramp, the end-of-day states.

Different from PM on purpose:
- One thread: every decision and order on chrono's core thread (PM's Engine thread races with chrono's core-thread
  tables).
- PM's wall clock (the 5 s freshness test, the deferred run, the order's age) is replaced by the latest event time.
- `prod` defaults ON and is accepted at the root or under `trader`; PM defaults off and ignores the root position.
- The daily statistics come from a csv (`daily_csv`, written by `research/pm_daily/run_s_daily.py`), not from PM's
  stats/sod file. PM's index / ex / sid2symbol files are not read.
- No one-live-order-per-stock guard is added: PM has none.

PM rules not carried (in-trading test, depth test, several alpha sources, ...): PARAM_AUDIT, "Gaps".

## 5. Open / not built

Decisions pending
- Check's lower edge on chrono (2026-12-10). Check rejects an alpha whose stamp is below the book's stamp - EPS (1e-5 s).
  The alpha's stamp is the EMITTER's receive time of the book, the book's stamp is CHRONO's own receive time: two
  processes, so an alpha built on exactly this book can be stamped earlier than the book and be dropped. Options: pair
  alpha and book by exchange time, or a looser EPS. Not decided.

Checks not done
- Replay against PM's day: same signals in, compare order time / side / size with PM's `place_order` lines. The day logs
  of 1201-1209 from the production box are being copied to 97 (`/work/pm224_logs/<D>`) for this (2026-12-10).
- For research the strategy runs under a mock host that implements only the plugin interface, not the real chrono
  process: see MOCK_HOST.md (run on synthetic data only so far).
- Branches no log row has reached: ALG 9.

Not read
- The later builds: plugins.latest and plugins.20261210 (PLUGINS 6, 9). The decode follows 20261204; which rules changed
  is unknown.
- The offline stack of the 20261204 build -- sTrader, the simulated exchange EE / eSys, pqAlpha, PLTr (PLUGINS 7).
- The keys behind `dur` and `aDur`; where `alpha_dur` and `alg_cfg` come from when the files lack them (PLUGINS 4).
- Stocks PM logs that are outside the HS300 daily table; what the plugin does when the day's stats/sod file is missing.
- Earlier log statistics (November builds: median cancel age about 5.3 s, a re-place about 0.7 s after the cancel,
  about 64 % of orders at the far touch) were measured before the decode and are not reconciled with it (6 s from the
  book's time, always the far touch). The replay will settle them.
