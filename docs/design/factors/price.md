# factors / price -- price path, activity vs history, static risk, state-only families

Scope: 21 price-path families, 4 activity families, 2 static families, 6 state-only helpers. Each family follows the
page template of ../README.md. Formulas and evidence are in ../../specs/<FAM>.md; match states are from ../../STATUS.md
section 1 (model-column grade on the capture days, carried-state grade against QD's .jz). Config VALUES stay on 97;
this page names keys only.

## Themes

**Price path, trend, volatility** (ZZAB ZZSA ZZBA ZZPK ZZHX ZZMH ZZXU ZZVX ZZUP ZZZS ZZRG ZZQF ZZXO ZZJX ZZBS ZZBT ZZJB
ZZHJ ZZEG ZZVM ZZFQ). Where the price stands inside its own recent history: price over a slow average, position in the
day range or a multi-day channel, drawdown from the high, trend state (RSI, SuperTrend, ZigZag), local volatility, and
where volume traded by price (volume profile, VWAP). Almost every output is scale-free: a price divided by a price
average, a range divided by a price average, or a log distance. The only inputs are the stock's own snapshots and trades.

**Activity against history and market** (ZZFB ZZJA ZZZL ZZGH). Is today unusual for this stock: cumulative amount
against the index's amount or against the stock's own prior-days intraday volume curve, the stock's return hedged by
beta against the index measured from reference points of the last days, and the buy/sell amount balance with a code
built from yesterday's balance.

**Static risk and style** (ZZPE ZZEL). Start-of-day constants: Barra style exposures and a risk / spread level. They
let the model condition the intraday signals on the stock's type.

**State only** (ZZBD ZZEB ZZQJ ZZTX ZZUI CDC). No model column. Carried helpers whose state sits in the .jz; we
reproduce them to read and write PM's state file, not for the model.

## Shared machinery

**Trading clock.** PM measures every half-life and bin on a lunch-free clock: 09:30 = 0, 11:30-13:00 removed, so the
continuous session is 0..14400 s; the lunch break maps to the constant 7200. The clock is computed from the LOCAL
RECEIVE time of the record (../../specs/INPUTS.md "Clock"), the session gate runs on local time of day with windows
that end 2.5 min after each session (11:32:30, 15:02:30; PM_QUIRKS 13), and nothing is pushed while the clock is <= 0,
so the opening auction never enters the state. Ours: the same clock shape, computed from the EXCHANGE time, with the
session windows taken from the exchange calendar (half days, halts) and the auction an explicit decision per family.

**Ema.** One object everywhere: per push `w = w d + 1`, `s = s d + x`, `d = 2^(-dt / hl)`, `t = max(t_last, clock)`,
mean = s / w (0 when w = 0). Artefacts: decay constant 0.6931472 instead of ln 2 (PM_QUIRKS 4), the state dropped to 0
past 20 half-lives and |s| < 1e-10 snapped to 0 (PM_QUIRKS 11). The weight counts pushes, so an Ema mean is a
time-decayed average of the samples, with the sampling rate set by the feed (snapshot or trade arrivals). Ours: the
same estimator, exact ln 2, no reset and no snap; for snapshot-driven Emas decide whether the weight should be per
sample (PM) or per unit time (feed-independent) -- that choice is the main thing that makes a family vendor-dependent.

**Binned last-value sampler** (0x133d50, used by ZZAB ZZSA ZZHX ZZXO ZZJX ZZBS ZZFB ZZZL ZZGH ZZJB): bin k =
floor(clock / blen) holds the LAST value pushed into it, skipped bins are forward-filled with the previous value. It is
a resampling of the price (or a cumulative quantity) onto a fixed grid. Ours: the same, on the exchange clock.

**Carried state (.jz).** 13 families load yesterday's end state (`loadCp`): Ema sum / wgt / t, running highs / lows,
per-bin day profiles. A loaded Ema's time is saved time - 14220 s (PM's fixed day length; PM_QUIRKS 12), so
yesterday's 14:57 lands on today's 09:30 with no overnight gap and no decay until the clock passes the loaded t. PM's
code has no day reset (PM_QUIRKS 5): the upstream evening job clears 14 day-level keys before it runs
(../../specs/INPUTS.md), so a seeded run carries D-1's highs / lows / totals. Ours: carried state written by our own
end-of-day pass, the Ema age carried as the real gap (clock at save to the session end), and each day-level key
declared either "today only" (reset at the first event of a new trading day) or "multi-day" (carried on purpose).

**Ex-rights.** On an ex-date the carried price-like keys are rescaled by r = pre_close / carried close (detected from
zzxu.last vs the first pre_close); a fitted key list, some price keys left on the old base (PM_QUIRKS 27,
../../specs/EX_RIGHTS.md); the multi-day channel of zzeg2 uses each bar's factor one day late (PM_QUIRKS 30). Ours:
classify every carried key as price, price^2, log price, ratio or volume once, and rescale all price-like keys by the
exchange / vendor adjustment factor of the day; never infer the event from two prices.

**Output rows.** PM scores a snapshot only when cumulative amount, bid1 size or ask1 size changed (PM_QUIRKS 21), and
families with per-output state (ZZBS, ZZJX history, ZZTS-like accumulators) inherit that rate. Ours: score on a
feed-independent rule (every snapshot, or a fixed time grid) and make no output depend on how often it is called.

**Verification protocol (all families).** (1) vs PM: engine at defaults on PM's rings, prod files and seed; model
columns graded cell by cell (exact = float32 equal), carried state graded key by key against QD's .jz. (2) Second feed:
run our definition on the XTP lake and on DataYes for the same days; compare per-stock time series (correlation, |d|
p50) and, for carried families, the day-end state; differences must be explained by the feed (timing, missing
records), not by the definition. (3) For each artefact we drop, run ours as a variant beside PM's column and compare
IC against the next-interval return (PM_QUIRKS "What correct would mean").

---

## Price path, trend, volatility

### ZZAB -- price over its slow average

- **Purpose:** how far the price stands above or below its own recent average; a mean-reversion / trend-level input.
- **PM:** Ema (hl) of the snapshot last price; binned last price B[k] (blen); out = B[k] / Ema mean - 1. Terms zzab,
  zzab2; loadCp restores the Ema. [ZZAB.md](../../specs/ZZAB.md). Model columns solved; carried state fails 14 -> 1
  days (pre / post 11-09).
- **Ours:** last trade price / time-decayed average of the last trade price - 1, one term per horizon. Inputs: last
  price. No daily input.
- **Artefacts:** B[k] is the current bin's last value, i.e. the latest price on every scored row: the binning is a
  no-op for the output; drop it. Carried Ema with the 14220 s rebase: copy for verification, ours carries the real age.
  Ex-rights: zzab.r.sum is rescaled (EX_RIGHTS): keep the rescale, by the adjustment factor.
- **Verification:** protocol; on ex-rights days check the first hour.
- **Open:** bin count assumed ceil(14400 / blen); pre-open flag assumed off.

### ZZSA -- day high and low against the price average

- **Purpose:** the day's range expressed around the current price level: how much room above (a) and below (b).
- **PM:** Ema (hl) of last price r; snapshot day high H and day low L binned by blen; a = (H - r) / r, b = (L - r) / r.
  Terms zzsa, zzsa2, 4 model columns. [ZZSA.md](../../specs/ZZSA.md). Solved; not in the fail list; 224's .jz never
  holds zzsa keys, so the Ema starts empty in production.
- **Ours:** (day high - price average) / price average and (day low - price average) / price average, one pair per
  horizon. Inputs: session high / low, last price.
- **Artefacts:** binning of H / L (same no-op as ZZAB): drop. The ctor's day-info singleton and split-factor read
  (unknown role): copy nothing until read. The empty-start Ema: copy for verification; ours decides warm start explicitly.
- **Verification:** protocol. Second feed: the exchange's own high / low fields vs trade-derived extremes.
- **Open:** the listing's divisor and the roles of the singleton values; what loadCp seeds when no key exists.

### ZZBA -- day range over price level

- **Purpose:** the day's range as a fraction of price: an intraday realised-volatility level.
- **PM:** two Emas on the "both" clock (snapshots and trades): A = snapshot price, B = day range (snapshot high / low
  widened by trades seen since). out = mean(B) / mean(A). Half-lives are code constants. Carried. [ZZBA.md](../../specs/ZZBA.md).
  Model column solved; carried state F every day since 11-09.
- **Ours:** time-decayed average of (session high - session low) over time-decayed average price. Inputs: session
  high / low from trades and snapshots, last price.
- **Artefacts:** an Ema pushed by both snapshots and trades weights busy stocks differently: drop, use one time-based
  weight. Ex-rights: zzba.p.sum and zzba.r.sum rescaled together (settled 3d4df47: both, PM_QUIRKS 27 / ZZBA.md fixed):
  copy whatever closes the cells; ours rescales both.
- **Verification:** protocol; second feed compares trade-widened vs snapshot-only high / low.
- **Open:** the range input's offsets and the half-life are fitted from state dumps, not read; carried-state fail.

### ZZPK -- candle shape

- **Purpose:** how much of the day's range was swept beyond the net move from the open, in price units: a "choppy vs
  directional" day measure.
- **PM:** H, L (day high / low), D (first positive open), C last price, Ema (hl) of C; out = (2 (H - L) - |C - D|) /
  mean(Ema). loadCp restores H, L, D and the Ema. [ZZPK.md](../../specs/ZZPK.md). Solved; carried 13 -> 1.
- **Ours:** (2 x session range - |last - open|) / average price, today-only H / L / open.
- **Artefacts:** H / L / open carried from the seed (max / min with yesterday's in a live run; INPUTS.md): copy for
  verification, ours today-only. No guard on a zero weight: drop.
- **Verification:** protocol; ex-rights days (zzpk keys rescaled).
- **Open:** the pre-open flag; whether D is the first open or the previous close (probes CRUCIBLE_ZZPK_*).

### ZZHX -- smoothed RSI

- **Purpose:** trend-strength oscillator: share of up moves vs down moves over bins, smoothed.
- **PM:** completed-bin last price changes d; Emas (hl) of max(d, 0) and max(-d, 0); RSI = 100 - 100 / (1 + U / D)
  (D < 1e-7 -> 100); model column d = Ema (hlf) of RSI. Keys type, hl, hlf, hlr, factor, blen, loadCp.
  [ZZHX.md](../../specs/ZZHX.md). Solved; day-end state differs from PM's dump (Ema .t 180 s earlier, 7 extra keys);
  224's .jz never holds zzhx, so production starts empty.
- **Ours:** RSI on bin-to-bin changes of the last price, smoothed. Inputs: last price on a fixed grid.
- **Artefacts:** the mid sets the bin clock while the last price feeds the moves: keep one series. The D < 1e-7 -> 100
  edge: keep a defined value, drop the magic threshold. Snapshot keys stop near 14:56:30: copy, open.
  hlr / factor feed output a only (not a model column): drop.
- **Verification:** protocol.
- **Open:** end of the snapshot window.

### ZZMH -- drawdown from the day high

- **Purpose:** how far and how persistently the price has fallen from its high: a squared-drawdown risk measure.
- **PM:** hm = highest snapshot price (carried); Ema (hl) of (s (hm - p) / hm)^2; out = ssqrt(mean / m), mean not
  decayed to now. Keys hl, m, s, loadCp. [ZZMH.md](../../specs/ZZMH.md). Solved; carried state 18 -> 20 fail days.
- **Ours:** time-decayed mean of the squared relative drawdown from the session high, signed square root. Inputs: last
  price, session high.
- **Artefacts:** hm carried across days (multi-day high, cleared only by the upstream job): copy for verification;
  ours decides today-only vs multi-day explicitly. m / s are pure scale for a tree model: keep as constants.
  Drawdown average not rescaled on ex-rights days (it is a ratio): correct, keep.
- **Verification:** protocol; the carried-state fail must be explained before ours relies on a carried high.
- **Open:** the m / s binding is inferred (key strings not read byte-exact).

### ZZXU -- SuperTrend

- **Purpose:** trend direction and distance to a volatility-scaled trailing stop; also a range / price level (a).
- **PM:** H / L running extremes (carried), m = (H + L) / 2, band +- tm x Ema (hl) of (H - L), updated at most once
  per 60 s with a ratcheting active band and direction; a = ssqrt(Ema(range) / Ema(price)), b = active band / Ema(price).
  [ZZXU.md](../../specs/ZZXU.md). Solved; carried state F every day since 11-09.
- **Ours:** SuperTrend on the session mid-range with an average-range width; outputs the range level and the
  distance of the active band from the price average. Inputs: last price, session high / low.
- **Artefacts:** H / L carried across days until exceeded: copy for verification, ours today-only or explicitly
  multi-day. Band update gated by a 60 s clock that restarts each day: keep a fixed update period. Ex-rights: band and
  extremes rescaled (EX_RIGHTS): keep.
- **Verification:** protocol; day-end band and direction vs .jz.
- **Open:** day-end range Ema sum and band levels disagree with PM's .jz; off-side band rewrite and lunch gate fitted.

### ZZVX -- range persistence

- **Purpose:** whether the range is still expanding: a short average of the range over a longer double-smoothed one.
- **PM:** chain O on the carried running range H - L: A = Ema(r), B = Ema(mean A), C = Ema(mean A / mean B); chain D the
  same on the snapshot's own day range. Model column zzvx.a = mean(C). One key hl for all six.
  [ZZVX.md](../../specs/ZZVX.md). Solved; carried 22 -> 14 fail days.
- **Ours:** ratio of a fast to a slower average of the session range, smoothed. Inputs: session high / low.
- **Artefacts:** the model column runs on a range carried across days, so it is exactly 1 while the range does not
  move: copy for verification; ours uses today's range (or a declared multi-day one). Six Emas with one half-life:
  keep the shape.
- **Verification:** protocol; check the share of rows equal to 1.
- **Open:** output order fixed from values; which cfg key sets the half-life; carried-state fails.

### ZZUP -- fast over slow price average

- **Purpose:** short-horizon trend: fast price average over slow price average.
- **PM:** two snapshot-price Emas zzup.pf / zzup.ps; out = mean(pf) / mean(ps). No cfg keys. Carried.
  [ZZUP.md](../../specs/ZZUP.md). Solved; carried 14 -> 1.
- **Ours:** fast / slow time-decayed average of the last price. Inputs: last price.
- **Artefacts:** half-lives are code constants: keep as constants. Carried Emas: verification only.
- **Verification:** protocol.
- **Open:** which member is fast and which slow is fitted, not mapped.

### ZZZS -- position from the open in range units

- **Purpose:** where the price sits relative to the open, in units of the day's range (a), and its deviation from its
  own average (b, not a model column).
- **PM:** R = Ema(p - open) / Ema(H - L); a = R, b = R - Ema(R); one key hl; H, L, open restart daily.
  [ZZZS.md](../../specs/ZZZS.md). Solved; production .jz holds no zzzs key, so the Emas start empty.
- **Ours:** average (price - open) / average session range. Inputs: last price, open, session high / low.
- **Artefacts:** a zero low is stored and replaced on the next snapshot (no l > 0 test): drop. Empty-start Emas: copy.
- **Verification:** protocol; opening minutes where the range is near 0.
- **Open:** confirm the open field; carry settled (3d4df47): 224's .jz holds no zzsa / zzzs / zzhx keys, so they start empty
every day in production.

### ZZRG -- local volatility of the mid

- **Purpose:** short-horizon volatility of the mid around its own average, scaled by 1 / sqrt(price).
- **PM:** P = touch mid (one side when the other is empty); m = Ema (hl) of P; Ema of (P - m)^2 / m; out = sqrt(mean).
  [ZZRG.md](../../specs/ZZRG.md). Solved; no carried state.
- **Ours:** time-decayed RMS deviation of the mid from its average. Decide the scaling: PM's 1 / sqrt(price) keeps a
  price-level dependence; a relative (divided by price) version is the scale-free alternative.
- **Artefacts:** one-sided quote taken as the mid (PM_QUIRKS 28 family pattern): ours holds or skips on a one-sided book.
- **Verification:** protocol; limit-locked stocks.
- **Open:** where the division by m sits in the asm.

### ZZQF -- ZigZag swings on a smoothed price

- **Purpose:** swing structure of the price: largest recent swing, where the price is between the last extreme and the
  reversal threshold, and the sizes of the last swings.
- **PM:** log mid -> kernel smoother (Epanechnikov, window sthspan, order sOrder) -> ZigZag with threshold jumpval;
  outputs a (max swing), b (position), c1..c4 (swing differences). 10 terms; terms with an int jumpval use 0.01 / h,
  h from the ZZDS table. No carried state. [ZZQF.md](../../specs/ZZQF.md). Solved.
- **Ours:** kernel-smoothed log mid, ZigZag with a threshold in log-price or in ticks relative to price. Inputs: mid;
  daily price level (from our own prior-day snapshots) for a tick-relative threshold.
- **Artefacts:** lunch-break snapshots added at the clamped clock (PM_QUIRKS 18; switch zzqf_no_lunch): drop. Int
  jumpval only a switch (PM_QUIRKS 20): drop, make it N ticks. One-sided quote as mid (PM_QUIRKS 28): drop. The exact
  floating-point operation order of the local-linear combine decides swings: copy for verification only.
- **Verification:** protocol; ours vs PM's column with zzqf_no_lunch on.
- **Open:** output lists LA and the skipped neighbour fitted, not read; first-direction rule; one-sided value.

### ZZXO -- where the window's weight sits

- **Purpose:** over the last 30 bins of price, whether higher prices are recent or old: a price-weighted time index
  (a trend-position signal).
- **PM:** binned last price (blen), window of 30 bins (code constant) completed with yesterday's carried tail;
  out = -(sum i x_i / sum x_i); S0 = 0 -> -0.0. [ZZXO.md](../../specs/ZZXO.md). Solved (held in engine); carried 3 -> 1.
- **Ours:** price-weighted mean position in the last N bins, centred so a flat price gives a known constant. Inputs:
  last price on a fixed grid; yesterday's tail from our own day-end.
- **Artefacts:** weighting by price level makes the output nearly constant (our reading: the weights are nearly equal); a centred or
  return-weighted version is the honest signal: decide by IC. -0.0 sentinel: drop. Tail = guessed day-end snapshot grid.
- **Verification:** protocol; first window after 09:30 (tail-dependent).
- **Open:** what PM saves as the tail.

### ZZJX -- return of price cells near and far from now

- **Purpose:** intended: the return earned in the past at prices near (a) / far from (b) the current price.
- **PM:** completed bins of last price; each bin's log return vs PRE CLOSE frozen once; qbt-cell grid over the bin
  prices; a / b = mean frozen return of the cell nearest / farthest from the current price. 3 terms.
  [ZZJX.md](../../specs/ZZJX.md). Solved.
- **Ours:** the return from each bin's price to the CURRENT price, averaged per price cell (PM_QUIRKS 7's improvement):
  how much a holder at prices like now has made since.
- **Artefacts:** reference fixed at pre close, so outputs restate the day return and the three terms correlate at .999
  (PM_QUIRKS 7): copy for verification, drop in ours. hl key unused (PM_QUIRKS 16): drop.
- **Verification:** protocol; IC of the improved form vs PM's.
- **Open:** none.

### ZZBS -- distance from the most- and least-traded price

- **Purpose:** log distance of the price from the point of control (most traded notional) and the least-traded price
  cell of the window.
- **PM:** per-bin last price X and per-bin last trade notional Y; qbt cells over X; b = log(P / mean price of the cell
  with the largest summed Y); a for the smallest non-zero. Output only on the first row of a new bin, 0 otherwise.
  [ZZBS.md](../../specs/ZZBS.md). Solved (zzbs2.b has 32-103 missed cells a day).
- **Ours:** a volume-at-price profile over the window built from ALL traded notional per bin, log distance to its POC.
  Inputs: trades, last price.
- **Artefacts:** "last trade's notional per bin" stands in for the bin's volume: drop, sum the bin. Output 0 between
  bins (PM_QUIRKS 10): drop, hold the value. Crossed-book branch reads the pre close: drop.
- **Verification:** protocol.
- **Open:** window bound m vs the cached pair in the asm; cell helpers not re-read.

### ZZBT -- decayed volume by traded price

- **Purpose:** where buy and sell volume concentrated relative to the mid: share of levels holding a cutoff of the buy
  volume above the mid, that volume's share of total, and log distance to the heaviest buy / sell level.
- **PM:** per exact traded price, Emas (lhl) of buy and sell qty; total-volume Ema (hl); 0x134b50 / 0x135110 walks;
  model columns zzbt.a, .b, zzbt2.a, .h. [ZZBT.md](../../specs/ZZBT.md). Solved (zzbt2.h exact on shared rows).
- **Ours:** time-decayed buy / sell volume profile on a tick grid; zone share and mode distance per side.
- **Artefacts:** levels keyed by exact double price, never erased: keep exact ticks, prune levels with negligible
  decayed weight. No-level fallback to the lowest price (PM_QUIRKS 2, zzbt_no_level): drop. h computed as log(q / P)
  vs -log(P / q) last-bit difference: verification only.
- **Verification:** protocol.
- **Open:** strict vs inclusive sides and h's side / sign in the asm.

### ZZJB -- return on the previous close

- **Purpose:** the day's return so far.
- **PM:** b = last price / previous close - 1 (model column, identical for both terms); a = a time-bin x return-band
  code with yesterday's day-end codes (not a model column). [ZZJB.md](../../specs/ZZJB.md). Solved; carried 1 -> 0.
- **Ours:** last / adjusted previous close - 1. Inputs: last price, previous close (exchange pre_close).
- **Artefacts:** the composite code and its carried table feed no model column: drop. Two terms with one model value:
  keep one.
- **Verification:** trivially exact; second feed checks pre_close on ex-dates.
- **Open:** band thresholds and the code multiplier (not needed).

### ZZHJ -- amount-weighted return vs yesterday's same-time price

- **Purpose:** whether today's volume is trading above or below the prices of yesterday at the same time of day.
- **PM:** at the first snapshot of each grid slot: acc += d x log(px / v[k]) (d = amount since last slot, v =
  yesterday's slot mids from the .jz); out = acc / Ema mean of d. 16 used slots of 474. [ZZHJ.md](../../specs/ZZHJ.md).
  Solved; carried 1 -> 0.
- **Ours:** cumulative sum of amount x log(price / yesterday's price at the same time) over an average amount.
  Inputs: last price, cumulative amount; yesterday's intraday price curve (our own 1min bars).
- **Artefacts:** reference = mid 30 s before quarter-hour ends, stored as 16 of 474 slots: take yesterday's minute
  curve directly. Output not written on zero weight: define. Ex-rights: reference prices rescaled: keep.
- **Verification:** protocol; ex-rights days.
- **Open:** px source order; end of the snapshot window (~14:56:30).

### ZZEG -- channel mid over its average

- **Purpose:** the mid of a multi-day high / low channel relative to its own average: where the channel is moving.
- **PM:** channel H / L = running max / min starting from the seed (zzeg) or the previous prevDays days' highs / lows
  (zzeg2), widened by today's snapshot and trade extremes; span = (H + L) / 2; out = span / Ema(span).
  [ZZEG.md](../../specs/ZZEG.md). Near-miss on ex-rights stock-days only; carried 6 -> 1.
- **Ours:** N-day Donchian mid on adjusted prices over its average. Inputs: prior days' adjusted high / low (our lake),
  today's session high / low.
- **Artefacts:** channel carried from a state file that keeps old extremes; zzeg.c.high not rescaled on ex-dates
  (PM_QUIRKS 27); prior bars put on today's base with a one-day-late factor (PM_QUIRKS 30) and the double adjustment of
  the ex-day bar: copy all for verification; ours builds the channel from adjusted daily bars each morning.
- **Verification:** protocol; ex-rights stock-days are the test set (1203, 1208, 1209 cases).
- **Open:** zzeg residue on ex-rights days; whether trade extremes should exclude the auction; zzeg2's blen.

### ZZVM -- VWAP momentum

- **Purpose:** the running VWAP against its own time average: is the volume-weighted price drifting up or down.
- **PM:** cumulative amount and qty (carried from the seed), V = A / Q, Ema (hl) of V pushed per trade; out = V /
  mean. Terms zzvm, zzvm2 (held). [ZZVM.md](../../specs/ZZVM.md). Solved; carried F every day since 11-09.
- **Ours:** today's VWAP over its time-decayed average. Inputs: trades.
- **Artefacts:** cumulative pair carried across days (a multi-day VWAP until the upstream job clears it): copy for
  verification, ours today-only. Per-trade pushes weight busy periods: replace by time weighting. Zero weight -> inf:
  drop. Ex-rights: c.re.sum not rescaled (rescaling costs rows): copy.
- **Verification:** protocol.
- **Open:** exact push clock; zzvm2.

### ZZFQ -- volume profile vs yesterday

- **Purpose:** how much buy volume (and buy volume x price) sits in today's decayed volume-at-price profile compared
  with yesterday's at the same time.
- **PM:** per exact price bucket, Emas (hl) of buy / sell qty pushed once per bin (blen) for touched buckets; sums over
  buckets minus the ZZGW table field, divided by the stock's daily mean of that field, clipped to [-10, 10]. Model
  columns b, e. [ZZFQ.md](../../specs/ZZFQ.md). Solved.
- **Ours:** time-decayed buy-volume profile total vs our own prior-days same-time median. Inputs: trades (and order /
  cancel touches); sampler table built from our own history (../samplers.md).
- **Artefacts:** untouched buckets keep their mean forever (PM_QUIRKS 3; zzfq_decay): drop. Local-clock table seek
  (PM_QUIRKS 31): ours seeks on the exchange clock. First-bin skip: copy.
- **Verification:** protocol plus the ZZGW table rebuild (STATIC_INPUTS).
- **Open:** touched-bucket rule, limit-order test, slot 4 price, clip NaN path fitted not read.

---

## Activity against history and market

### ZZFB -- stock amount share of the index amount

- **Purpose:** the stock's share of market turnover today, now (a) and at this time yesterday (b).
- **PM:** a = 800 x stock cumulative amount / (CSI 300 + CSI 500 index amounts); b = the same from the bin vectors
  (blen) -- yesterday's carried bins for zzfb, today's for zzfb2 (399300 only). [ZZFB.md](../../specs/ZZFB.md).
  Solved; day-end state differs (c5 one day behind, rounded); carried 4 -> 1.
- **Ours:** stock cumulative amount / index cumulative amount, now and at the same clock yesterday. Inputs: snapshot
  cumulative amount; index cumulative amount (any vendor's index feed); yesterday's curves from our day-end.
- **Artefacts:** the constant 800 (a scale): keep as a constant. Index codes matched by code AND market. Bins on the
  local receive clock: ours exchange clock. Rounding of c5 to 100 and the one-day lag: verification only.
- **Verification:** protocol; second feed must supply the index amount (check unit conventions).
- **Open:** registry names behind the two index pointers; byte flags; forH not applied.

### ZZJA -- cumulative amount vs the usual intraday curve

- **Purpose:** is today's turnover ahead of or behind the stock's normal pace by this minute.
- **PM:** out = ssqrt(C / H[minute] x S): C cumulative amount, H = mean over prevDays of the 1min cumulative dollar
  volume at that minute (09:15-indexed), S = mean daily total over the same days. [ZZJA.md](../../specs/ZZJA.md). Solved.
- **Ours:** signed sqrt of (cumulative amount / prior-days mean cumulative amount at this minute) x prior-days mean
  daily amount. Inputs: snapshot cumulative amount; our own 1min bars and daily totals.
- **Artefacts:** output skipped (held) when H is 0: define. 09:15 indexing: keep the minute grid aligned to the
  exchange. The S factor mixes a ratio with a size level: keep (it is what the model learned).
- **Verification:** protocol; 1min bars already exact vs PM (STATIC_INPUTS section 3).
- **Open:** none.

### ZZZL -- beta-hedged return vs reference points

- **Purpose:** the stock's index-hedged return since reference points of the last days (yesterday's open, same
  minute 1-3 days ago, D-2 / D-3 open and close): relative strength over several horizons.
- **PM:** f(Pr, Rr) = log(P / Pr) - beta x log(R / Rr), R = CSI 300 level; references from daily dicts, 1min mids,
  adjusted by a cumulative ret_adj chain; beta = Barra PBeta. Model columns zzzl2.c, .g, zzzl.f.
  [ZZZL.md](../../specs/ZZZL.md). Solved.
- **Ours:** log return minus beta x index log return, from adjusted reference prices. Inputs: last price, index level;
  daily open / close and minute mids of prior days (our bars), adjustment factors, a beta (Barra or our own estimate).
- **Artefacts:** lag L adjusted with p_1..p_L inclusive (one extra factor vs a textbook chain): copy for verification,
  ours uses the standard chain. close(D-1) never read: ours may add it. Price falls back to the mid / pre close: define.
- **Verification:** protocol; on a second feed the minute references come from that feed's bars.
- **Open:** the hub's EOD map purpose.

### ZZGH -- buy / sell amount balance with a carried code

- **Purpose:** the aggressor balance of the day so far, and (b) a code combining time of day, today's balance band and
  yesterday's band at this time.
- **PM:** per-bin buy / sell trade amount; x = (A - B) / (A + B) over completed bins; y = x - yesterday's day
  imbalance; band code c (thresholds +-0.2, +-0.6); b = 25 m + 5 c + T[m], T = yesterday's per-bin codes.
  [ZZGH.md](../../specs/ZZGH.md). Solved; carried F every day since 11-09.
- **Ours:** buy-minus-sell amount imbalance since the open, and separately yesterday's imbalance at this time; feed
  the model the numbers, not a packed code.
- **Artefacts:** skipped bins forward-filled with the side's previous trade amount (not 0): drop. Composite code (time
  bin x band x yesterday's band packed into one float): drop in ours, copy for verification. Day-end code rewrite not
  read: open.
- **Verification:** protocol; carried codes vs .jz.
- **Open:** slot 12 per-bin rewrite and transition table; the trade gate is fitted.

---

## Static risk and style

### ZZPE -- Barra style exposures

- **Purpose:** the stock's style (short-term reversal, residual volatility, momentum, liquidity, earnings yield) as
  conditioning inputs.
- **PM:** five constants from the Barra exposure file, 0 before the open and for missing stocks; captured as float32.
  [ZZPE.md](../../specs/ZZPE.md). Solved.
- **Ours:** the same five exposures from any risk-model vendor, or our own estimates of the same five styles. Input:
  daily Barra (or equivalent) exposures as of D-1.
- **Artefacts:** missing stock -> 0 (a real exposure value): ours NaN. File named _stats in the ctor vs values in _exp: open.
- **Verification:** exact by construction on PM's file; a second vendor's styles compared by rank correlation.
- **Open:** which file the runtime opens.

### ZZEL -- spread and specific-risk constants

- **Purpose:** the stock's typical relative spread and its specific risk: cost and idiosyncratic-risk levels.
- **PM:** two start-of-day constants, guessed a = ZZDS msr (mean half spread / mid over prior days), b = Barra SRisk
  of T-1. [ZZEL.md](../../specs/ZZEL.md). Solved (values match; assignment guessed).
- **Ours:** prior-days median relative half spread (our own sampler) and a specific-risk estimate.
- **Artefacts:** none known.
- **Verification:** exact on PM's files; msr rebuilt from ticks is exact to 1e-9 (STATIC_INPUTS).
- **Open:** a / b assignment possibly swapped.

---

## State only (no model column)

These are carried in PM's .jz and read by nothing in the 209-column model. Ours keeps them only as long as we read or
write PM's state file; none enters our model unless a later study shows value.

### ZZBD

- **Purpose:** log-price and log-return averages on the snapshot and trade clocks, plus sums of |return - mean|: a
  volatility helper.
- **PM:** Emas zzbd.pEmaS / T, rEmaS / T, drSumS / T (engine zzbd.hpp; no spec). Carried; F every day since 11-09;
  224's drSum is a smoothed level, not a running sum (STATUS 0a).
- **Ours:** not built for the model.
- **Artefacts:** first push of the day is log(price), not a return (PM_QUIRKS 8): drop if ever built.
- **Open:** drSum rule (parked: no model column reads it).

### ZZEB

- **Purpose:** an average of the mid and an Ema of -p log2 p of price over that average (an entropy-like dispersion).
- **PM:** Emas zzeb.p, zzeb.r, private half-lives (decoded.hpp). Carried; 17 -> 6 fail days.
- **Ours:** not built. **Open:** the rule of zzeb.r.

### ZZQJ

- **Purpose:** trade-clock average of the day's running VWAP, with volume / amount totals.
- **PM:** zzqj.r Ema, zzqj.v / tpv (carried, cleared by the upstream job). F every day since 11-09.
- **Ours:** not built; ZZVM covers the same idea.

### ZZTX

- **Purpose:** a trade Ema; the engine reads it as cumulative sell VWAP minus buy VWAP.
- **PM:** zztx.r Ema, private half-life; rule not fitted. F every day since 11-09.
- **Ours:** not built. **Open:** the rule.

### ZZUI

- **Purpose:** Kaufman adaptive average of the price on a 10 s grid, and its Ema (guessed).
- **PM:** zzui.r, zzui.k, a 10-point price grid zzui.r.0..9 in the dump; private window / fast / slow (guessed).
  F every day since 11-09.
- **Ours:** not built. **Open:** whether it is Kaufman at all.

### CDC

- **Purpose:** PM's common block; cdc.lp = the day's last trade price.
- **PM:** engine cdc.hpp; whether it is loaded is not documented.
- **Ours:** our day-end writes the last price as part of the carried-close used by ex-rights detection.

---

## Cross-family notes

- Seven families divide by a snapshot-sampled price Ema (ZZAB ZZSA ZZBA ZZPK ZZXU ZZZS ZZUP); a shared "price average"
  helper with one weighting rule (per unit time) removes most feed dependence at once.
- The carried day-level keys (H / L / open / VWAP totals of ZZPK ZZXU ZZVX ZZMH ZZEG ZZVM) are multi-day in a live PM
  run and today-only after the upstream job: ours must choose per key and write it down.
- Several outputs feed the model a packed code or a sentinel (ZZGH b, ZZJB a, ZZBS 0 between bins, ZZXO -0.0): ours
  feeds plain numbers.
- Open asm items that block a "read" status but not the match: ZZSA divisor, ZZUP orientation, ZZQF output lists,
  ZZBT sides, ZZMH m / s, ZZGH day-end codes, ZZXU state.
