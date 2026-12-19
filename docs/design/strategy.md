# strategy -- alpha -> T+0 orders around a base position (run_s)

State 2026-12-19, draft. Evidence: docs/RUN_S.md (overview), docs/specs/RUN_S_ALG.md ("ALG", the decode of PM's
2026-12-04 build), docs/specs/RUN_S_PLUGINS.md ("PLUGINS", builds and keys), docs/specs/PARAM_AUDIT_STRATEGY.md
("AUDIT", key -> meaning -> our line), docs/specs/STATIC_INPUTS.md (the daily tables), STATUS.md section 5.
Parameter values stay out of this page; names only. Constants printed here are literals of PM's binary.

## Purpose

The fund holds a CSI 300 base position at index weights, rolled daily. A-shares settle T+1, so an intraday alpha can
only be acted on by selling shares already held and buying them back, or buying first and selling old shares. The
strategy's state per stock is pos = holding - base, and the day should end near pos = 0.

What the strategy decides, per stock, each time it sees a new book or a new alpha:
- whether the alpha is worth acting on: it must beat the cost of crossing (half spread + a cost rate) before the
  wanted position moves at all (a no-trade band);
- how far to move: the wanted position is the alpha net of cost, divided by a price of risk (stock variance x an
  inventory penalty x mid); it is bounded by a per-stock limit tied to the stock's usual touch size, by what can still be
  sold today (T+1), and by a cap on the whole book's net market value;
- how fast: our traded volume stays under a fixed share of the market's recent volume;
- at what price: cross the spread at the far touch, never more than the touch's size, and let an unfilled order die
  after a fixed lifetime; the next decision re-prices from the current book;
- how to end the day: from the afternoon open the inventory penalty rises and the entry threshold falls, so positions
  are worked back toward the base; in the last 60 s only closing trades are allowed, in the last 30 s the position is
  flattened.

## PM's implementation

PM's plugin libcatchRun.so (`cts::qlive::runS`), decoded function by function from the unstripped 2026-12-04 build.
Each decision runs on the stock's last stored book.

When a decision runs (ALG 21; only with `prod`, PLUGINS 5):
- A book is stored. qAlpEngine::Check passes when the book is fresher than 5 s (wall clock) and every alpha source's
  time lies in [book time - EPS, book time + `dur` + EPS], EPS = 1e-5 s. If Check fails a deferred run is queued `aDur`
  later. An alpha message re-runs the decision on the stored book. Each book reaches the decision at most once.
- Book time = the host's receive time (lv2.local_ts); alpha time = the emitter's receive time of the book it was built
  on (signal.md_recv_ts_ns). Without `prod` every book and every alpha runs the decision, with no input guard.

Per book (AlgW::onInnerMsg, ALG 6): drop outside 09:30-11:30 / 13:00-`sim_et` and before `sim_st`; drop a book that goes
backwards; with `prod` drop a book not in trading; feed the market-volume window with the volume between two books;
drop a book whose receive time is more than 10 s after its source time; hs = half spread / mid (skip when either is 0);
x3 = mid / previous close - 1 (0 when NaN, infinite or beyond 0.25).

The decision (Alg::onInnerMsg, ALG 1-5, 7, 20), in order:
1. fa = weighted sum of the alphas younger than `adur` against the book's time (`fan` / `faw`).
2. Participation gate: two decayed sums with a 300 s half-life, ours (quantity SENT) and the market's. Nothing unless
   ours / market < 0.15; room winsdQty = (0.15 market - ours) / 0.85.
3. Position: cpos = pos + pp_ (fills plus signed open quantity); asq = sellable still free; asq < 0 -> nothing.
4. Target GTp (ALG 3): band edges s, u = (fa -/+ (hs + `cr`) / 1.5) / (2 vpen (vr / 3) mid) - cpos; move to the nearer
   edge only, clamp to +-poscst, move by at most asq (buys: asq - cpos). poscst = min(5 mb rounded, `tqub`) (ALG 7).
   In the last 60 s before `sim_et` the target is 0 and GTp is not called.
5. Executable target cFtp (ALG 4): a buy is scaled down when the book's net market value plus the notional still to
   trade would pass `nmvcst`; sells are not touched.
6. State liid: 3 = position against a move of x3 beyond L = 0.09 from the previous close; 2 / 1 = last 30 / 60 s; else 0.
7. Send gate: state 0, executable target equal to cpos, before `rvts` -> nothing.
8. Threshold lthr: 0 until `rvts`, then linear in time to -(`cr` + msr / 2) at `sim_et`. vpen: the config's `vpen`
   until `rvts`, then on the square root of time to 0.001 at `sim_et` (PosClzer::GVpen).
9. Order cOrd (ALG 5): nothing when an open quantity is against the signal (fs = fa `asf`). State 0 needs
   |fs| >= `cr` + hs + lthr and trades toward the executable target by at most winsdQty (and asq on sells). States
   1 / 2 close a position against the signal; state 2 flattens; state 3 closes against the big move. Price = far
   touch, quantity = board cap (oqWins), notional cap 5,000,000 (onWins), touch size, roundBy 100. STAR: under 200
   -> no order, over 100000 -> 100000.

Order bookkeeping (LiveEs, ALG 11-18): start pos = (yesterday - base) - frozen, asq = sellable - frozen. At send
pp_ += qty (buy) or pp_ -= qty and asq -= qty (sell). Fills come from the cumulative filled quantity, move pos and
pp_. A cancel confirmation gives the cancelled part back to pp_ (and asq on a sell) and books any implied fill. A
final-without-cancel gives back the whole sent quantity. Cancel sweep at most once a second, after market-data events:
an order older than its ttl (`ttHold`, built-in 6.0 s, the key is in neither of PM's files), counted from the
receive time of the book it was decided on, is cancelled; a failed cancel extends the ttl by 2 / 10 / 20 s. There is no
one-order-per-stock guard and no re-place rule: the next decision simply runs.

Daily inputs (ALG 10, STATIC_INPUTS): vr, msr, mb per stock = ZZDS samplerS of the table dated D-1, 22-day medians of
daily values: mb = mean level-1 size, msr = mean half spread / mid, vr = 240 x summed squared log changes of the
per-step VWAP.

Verified (ALG 9-10): GTp bit-equal on 22 log rows (both sides, `cr` solved from the rows); send-or-not on 20 rows; side /
price / quantity on 3 orders; vpen ramp on 23 five-minute medians; poscst on 300 of 300 stocks; vr bit-equal to the
D-1 table on 11 stocks; msr from the ramp's slope; pos = holding - base on 99.9 % of decisions. No log row reaches
GTp's clamps, cFtp's scaling, the touch-size cap, liid 1 / 2 / 3 or the STAR clamp. No full-day parity run yet.

## Our definition

Inputs, by meaning (no vendor field, no host type):

| input | content |
|---|---|
| alpha(s, t) | a prediction per stock, tagged with the identity of the market state it was computed on |
| book(s) | bid, ask, their sizes, previous close, cumulative volume, exchange time, our receive time |
| daily(s) | mb, vr, msr of the previous 22 days (any feed that gives level-1 snapshots builds them) |
| position(s) | base, yesterday, sellable, frozen at the start; then our own orders and their fills |
| limits | `cr`, `vpen`, `tqub`, `nmvcst`, `adur`, `asf`, `rvts`, `sim_st`, `sim_et`, `ttHold`, participation share |
| outputs | place(stock, side, qty, px, signal id), cancel(order) |

The rule: the decision of section "PM's implementation" steps 1-9 and the bookkeeping, driven by one event clock:
1. Pairing: decide once per book; act on the alpha that names that book (by exchange time + stock, or a book
   sequence carried in the signal), not on a receive-time window across two processes. A book whose alpha does not come
   within `dur` is decided without one.
2. Time: every age (book freshness, alpha age, order lifetime, deferred run, ramps) is measured on the event clock;
   the session clock is exchange time with the lunch removed.
3. Sizing and the band: GTp / cFtp / cOrd unchanged in form; the participation share and the per-order caps become
   named parameters instead of literals; the lot and the per-order maximum come from the instrument's board rules.
4. Orders: one decision -> at most one order; lifetime from the order's own book time; cancel retried with a back-off;
   a sell reserves sellable at send and gets back only what was not filled.
5. Bookkeeping is ours, from our orders and their answers, never from an account query during the day.

What already exists (sht-demo `chrono/cpp/strategy_plugins/run_s/`, `size_mode: "pm"`; AUDIT table 3):
- `alg.hpp`: GTp, cFtp, cOrd, oqWins / onWins / roundBy, GVpen, EMS, MktVs / Estitp, the onInnerMsg flow, as pure
  functions over plain numbers. Already vendor- and host-free: this is "our definition" minus the pairing rule.
- `live_es.hpp`: pos / pp / asq, fills, cancel confirmations, failed cancels, the sweep. Pure state, also host-free.
- `run_s.cpp`: the chrono binding (hooks, config from PM's two files, Check / once-per-book / deferred run, the
  stand-in wall clock = latest event time, one thread). Eight keys are required; a missing one refuses the start.
- Daily inputs: `daily_csv` (symbol,mb,vr,msr) written by research/pm_daily/run_s_daily.py from PM's daily tables, or
  from our own ticks (`--source ticks`; mb and vr approximate there).
- Host for research: research/strategy/mock_host (docs/MOCK_HOST.md) loads the same .so unchanged.

## PM artefacts

| artefact | where | verify vs PM | ours | reason |
|---|---|---|---|---|
| Check pairs alpha and book by two receive stamps from two processes; lower edge EPS 1e-5 s | ALG 21 | copy (needs PM's own stamps, trk SIG) | drop: pair by book identity | an alpha built on exactly this book can be dropped |
| 5 s freshness, deferred run and order age on the wall clock, TimerLoop thread, LiveEs mutex | ALG 18, 21 | event clock stands in (done) | drop: event clock, one thread | replay is deterministic; no race with the host's tables |
| `prod` read only under `trader`; at the root it is silently off | PLUGINS 5 | copy the run's actual state | drop: guards always on | a config layout should not switch guards off |
| backwards book, 10 s receive-vs-source cut, x3 beyond 0.25 -> 0, zero spread / mid skip, first positive pre-close | ALG 6, 19 | copy | keep as data-quality guards, thresholds as our parameters | they protect the decision from bad market data on any feed |
| in-trading byte; book with fewer levels than `depthLevel` not sent | ALG 6, 21 | not carried yet (AUDIT gaps) | keep the purpose (decide only in continuous trading), from exchange time | the byte's source is not read |
| participation: ours counts SENT quantity, the market's sum is the value cached at the last trading book, not decayed to now | ALG 20 | copy | decay both to the decision time; count sent (conservative) | the cached value is an implementation detail |
| 0.15 / 0.85, 300 s half-life, L = 0.09, 60 / 30 s as literals | ALG 1, 2 | copy | named parameters, same defaults | tuning without a rebuild |
| roundBy(mb, 10) then roundBy(5 mb, 100), trunc | ALG 7 | copy | 5 mb rounded to the board lot | the extra rounding has no purpose |
| roundBy 100 on every board; STAR 200 / 100000 clamp; caps 90000 / 270000 / 900000; notional 5,000,000 | ALG 2, 5 | copy | board lot and maximum from the instrument table; notional cap a parameter | the board rules are market facts; PM's caps sit under the exchange maxima chrono holds (STAR 100k, ChiNext 300k, else 1M) |
| sweep once a second and only after a market-data event; ttl from the book's receive time; `ttHold` from a built-in default | ALG 18 | copy | per-order expiry on the event clock, `ttHold` explicit | with no market data PM never cancels |
| failed-cancel back-off 2 / 10 / 20 s | ALG 17 | copy | keep, as parameters | a sane retry rule |
| OnPosM adds asq on every call; dOrd's per-stock zeroing bit; `tpub`, `neg_nmvcst`, setInProd | ALG 11-12, PLUGINS 4 | n/a (dead or never triggered) | drop | dead code and dead keys |
| final-without-cancel gives back the whole sent quantity | ALG 13 | copy | give back sent - filled | correct also for a partly filled order |
| lthr evaluated as 0 (1 - frac) + (-frac)(cr + msr / 2); TimeInt2SecSinceOpen not held over lunch | ALG 1, 19 | copy (bit-equal) | plain form | float order matters only for bit parity; lunch books are dropped anyway |
| exchange epoch -> HHMMSSmmm as UTC + 8 h; srcEpoch = exchange time | AUDIT table 3 | ASSUMED in the rewrite | exchange time as given | EpochToExTimeInt not read |

## Verification

Against PM (while PM is the reference):
1. Decision rows: the pure functions against PM's decision log lines (done for GTp, send-or-not, 3 orders; ALG 9).
   Next: rows that reach the clamps, cFtp's scaling, liid 1 / 2 / 3 and the STAR clamp.
2. Full-day parity (STATUS 0a lane E, G6): 224's alpha (trk SIG, with md_recv_ts) and the same books into the plugin
   under the mock host; compare with 224's trk ORD / SEND / REJ / CXL / TRD per 30 minutes, per stock and per reject
   reason. Needs the book stream with 224's own receive stamps (Check and the order ages read them) and the
   `prod` state and build that ran that day (builds per day: STATUS section 5).
3. Daily inputs: `run_s_daily.py --check` against PM's table of D; mb has not been checked against a log.

Ours, without PM:
4. Mock-host backtest (docs/MOCK_HOST.md): far-touch immediate fills capped at the touch, chrono's order checks,
   cancel failures injected. Exercises what the mock run of 2026-12-08 did not: the sweep, a failed cancel, a reject,
   the deferred run, the afternoon ramp, the end-of-day states. Invariants: pos returns toward 0 into `sim_et`; asq
   never below 0; our share of market volume under the participation share; no buy past `nmvcst`.
5. Second source: the same day on the DataYes and on the XTP lake; order streams should differ only where the books
   differ.

## Open questions

- Check's lower edge on chrono (RUN_S section 5): pair by exchange time, or a looser EPS. Not decided.
- Later builds (1c4b54 from 12-10, plugins.latest, plugins.20261210): stripped, compared by anchors only; sc.p3.json
  looks unread, three early exits are logged, the stale-message check no longer hangs on `prod`, some constants are not
  found, message kind 3 ("hold") is unknown (PLUGINS 6). Which rules changed is open.
- The keys behind `dur` and `aDur`; the rewrite ASSUMES `fac[i].alpha_dur` for both (AUDIT table 1).
- How runS maps the host's callbacks onto fills / cancels / finals; where the in-trading byte is set (ALG 8).
- Stocks PM logs outside the HS300 daily table: where their mb / vr / msr come from; behaviour without the day's file.
- Several alpha sources with weights (`fan` / `faw`): the rewrite runs one source of weight 1.
- Whether the participation share, L and the end-of-day windows are worth tuning in ours, or kept as PM's.
- November log statistics (cancel age, re-place delay, far-touch share) not reconciled with the decode; the parity run
  settles them.
