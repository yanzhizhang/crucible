# PM factor config: per-parameter reference (cfg.json `term` list)

PM's runtime config cfg.json holds `term: list[124] of {name, type, <per-term keys>}` (LOGIC_CONFIG.md). The values
stay on 97 (cfg.json and the private `runtime_consts.tsv` the engine reads through `rc("<term>.<key>")`); this file
gives key NAMES and MEANINGS only. Numbers here are code constants read from the binary, never config values.
Sources: docs/specs/ZZ*.md, LOGIC_CONFIG.md, TABLES.md, LEVELS.md, docs/PM_DATA.md (day-end state, samplerS) and
research/engine/cpp/families/*.hpp. Which engine file holds a family: ../STATUS.md. Environment knobs: KNOBS.md.

How keys reach the engine: every `rc("<term>.<key>")` reads the private constants file named by
$CRUCIBLE_RUNTIME_CONSTS (families/decoded.hpp); an absent key is NaN and the term is skipped or inert. Prior-day
tables come by class name through `find_table("ZZxx")` / `->field("..")`, start-of-day scalars through
`sod_index("..")` (daytab.hpp): the cfg `ptdata*` / `fn` PATH keys are never read by the engine, only the table they
point at.

Conventions:
- **trading clock** = PM's lunch-free clock 0..14400 s (09:30 = 0, 11:30-13:00 removed; ZZXU.md / ZZSO.md). Every
  half-life and bin width below is in seconds of this clock unless stated.
- **shared Ema** = PM's one EMA object: per push `w = w d + 1`, `s = s d + x`, `d = 2^(-dt / hl)` with PM's short ln 2
  literal (PM_QUIRKS 4), cut to 0 past 20 half-lives (PM_QUIRKS 11); the mean is `s / w` (state.hpp, decoded.hpp).
  A loaded Ema's time is the saved time minus the fixed session length (PM_QUIRKS 12).
- **ptdata tables** = hstats samplerS cubes (one per class name, e.g. ZZUG, ZZQI) built after the previous session; each
  cell is the median over the last 22 trading days, day D included, of a per-(stock, bar) daily value (PM_DATA.md). A
  term reads the row with the last label <= now (TABLES.md). samplerR parquets (ZZAC, ZZCR) hold per-stock order-size
  quantiles (ZZSO.md, ZZWF.md).
- "role (interpretation)" marks a reason that is ours, not read from code. "unread" = not read from the binary.

## 1. Common keys

| key | what it controls | classes | unit | why several values (role (interpretation) unless stated) |
| --- | --- | --- | --- | --- |
| `name` | the term's name; model columns are `<name>.<output>` | all | string | each variant of a class is a separate term |
| `type` | the class (cte::TermZZxx) that implements the term | all | string | -- |
| `hl` | half-life of the class's shared Ema(s) | AB, AL, AV, BO, BT (total-volume Ema), DW, EF, EG, FQ (per price-bucket Emas), HK, HO, HX (U / D Emas), KO, KP, MH, OE, OP, OW, PK, RB, RG, RO, SA, SF, SO, UC, VM, VX, WF, XT, XU, YJ, ZS; read but unused by ZZJX (PM_QUIRKS 16) | trading-clock s | several time scales of the same signal: short = fast reaction, long = smoothed level; LightGBM can mix them |
| `hlf`, `hlr` | ZZHX: `hlf` = half-life of the EMA of RSI (zzhx.d), `hlr` = half-life of the abs(RSI - EMA(RSI)) Emas | HX | trading-clock s | separate smoothing of the oscillator and of its deviation |
| `hls` (list) | ZZYG: one bank entry per element; element i = half-life of bank1[i] / bank2[i] | YG | trading-clock s | one output per time scale inside one term |
| `btsList` (list) | ZZYG: lag depth L_i of the touch-queue walk, one per bank entry | YG | snapshots | -- |
| `blen` | bin width of the time-binned sampler (last value per bin, gaps forward-filled) | AB, BO, BS, DW, FB, FQ, GH, HX, JB, JX, UC, XO, ZL, SA | trading-clock s | coarser / finer time resolution of the same series; in GH / JB also the slot grid of the carried profile; in BS / JX the window holds the bins seen so far |
| `qbt` | number of price cells of the grid built over the window's completed bins | BS, JX | count | resolution of the price histogram |
| `lvlId` | book depth: number of levels walked from the best (<= 0 or negative = all levels) | AG, BO, HI, IE, LK, MO, OR, PP, RO, YJ, XT | levels | touch-only vs deep book |
| `lvlId` (other uses) | HK: clip of the per-side level count; XT: `lvlId == 0` switches to the ssqrt / ZZUG-cd formula, `!= 0` = band count over lvlId levels; OE: gate "the level the order rests on has index <= N or is new"; SO: band half-width `N * vr / 10` around the mid; LF: the rung of the ladder around the mid | HK, XT, OE, SO, LF | levels / scale | in SO / LF = how close to the mid an order must be |
| `lvlIdxList` (list) | explicit 0-based level indices summed / differenced (OFI in EF, depth in EU); unset in ZZZL | EF, EU, ZL | level indices | touch only vs deeper levels |
| `lsq` | which order-size quantile counts as "large": a code that maps to one of the q columns of the side's ZZAC samplerR row for the time bin | OE, SO | quantile code | how large an order must be to count |
| `low` | ZZLF: quantile code of the lower size bound (same ZZAC rows); `high` is not implemented (section 2b) | LF | quantile code | -- |
| `lq` | same mapping into ZZCR samplerR per-stock quantiles of cumulative filled qty, one row per stock; groups ab (buy) / as (sell) | WF | quantile code | threshold for an aggressive order to count |
| `lt` | look-back in seconds for "placed recently and still resting" | LF, MO | s | -- |
| `mlc` | ZZRB: fill count at which an aggressive order is counted (once). ZZWF: read, no slot uses it (PM_QUIRKS 16) | RB, (WF) | fills | "multi-fill sweep" threshold |
| `fxs` | only records in the first `fxs` seconds of each minute are counted; the first one after second fxs clears the sums | AV (orders), KO (trades) | seconds into the minute | role (interpretation): the flow at the turn of each minute |
| `cutoff` | ZZBT: quantile fraction X (stop when the cumulative level volume reaches X of the side total) | BT | fraction | how much of the traded volume defines the "zone" |
| `dir` | "s" or "ns": RI weights levels by log1p(qty) ("s") or order count ("ns"); OW mode log1p(qty)/i ("s") vs count/i ("ns"). The engine fixes it per term name | RI, OW | string | quantity vs order-count view of the same depth shape |
| `ls` | known to PM's library, absent from its config; role unread | OW, XT | -- | unread |
| `ptb` | ZZIE weight mode: 0 = each order counts 1, 1 = weighted by remaining qty (engine name; PM key binding unread) | IE | flag | counts vs volume |
| `tm` | ZZXU band multiplier on EMA(range) | XU | multiple of range | band width of the SuperTrend |
| `factor` | ZZHX: scale of output a (not a model column) | HX | scale | -- |
| `m`, `s` | ZZMH: m = output divisor, s = drawdown scale (binding inferred, ZZMH.md) | MH | -- | -- |
| `prevDays` | number of prior days: ZZZL = lags of the reference opens / closes / minute prices; ZZEG2 = days of the prior channel; ZZJA = days behind its profile H | EG, JA, ZL | trading days | how far back the reference points reach |
| `forH` | bool: ZZZL index records must pass the session-time check when set; PM also reads it in ZZJA and ZZFB (not applied by the engine) | ZL, FB, JA | bool | role in ZZFB / ZZJA unread |
| `sthspan` | ZZQF kernel window h: points older than t - h are dropped | QF | trading-clock s | several smoothing horizons of the same price path |
| `sOrder` | ZZQF smoother: 0 = weighted mean, 1 = local linear | QF | 0 / 1 | -- |
| `jumpval` | ZZQF ZigZag threshold. A float = the log-price move itself. An int = a switch only: the threshold becomes one tick over the stock's ZZDS field 'h' (PM_QUIRKS 20) | QF | log price | several swing sizes |
| `forOut` | ZZQF2 only, string list; unread | QF | strings | unread |
| `ptdata`, `ptdata0`, `ptdata2` | path of a prior-day hstats table. AL: ZZAL + ZZDS; DW: ZZHL; FQ: ZZGW; HI / PP / IE: ZZVC / ZZQI; LK / XT / YJ: ZZUG samplerSS (daily); UC: ZZUG; QO: ZZQO; SO / LF: ZZDS; TS: ZZTS; WA: SOD + ZZWA + ZZMS; XC: ZZXC; QF: ZZDS | many | file path | the same intraday quantity normalised by its 22-day median for the same time of day |
| `fn` | ZZPE: barra exposure file | PE | file path | -- |
| `dump` | debug / raw mode: AL raw sums; TS / QO / XC raw interval sums; WA; XO sentinel flag | AL, QO, TS, WA, XC, XO | bool | not a model variant |
| `loadCp` / `dumpCp` | per-term checkpoint flags: load yesterday's state from / save today's to the policy checkpoint (.jz); `dumpCpFile` is the policy-level path | AB, EG, GH, HX, MH, PK, SA, VX, XU, ZS | bool | carry state across days |
| `useOb` | top-level bool: ZZWA walks the full order book in slot 7 | WA (cfg top level) | bool | -- |

Engine-only names (private constants in runtime_consts.tsv, not PM cfg keys or not confirmed as such):

| name | meaning | where |
| --- | --- | --- |
| `bts` | ring length N in snapshots (ZZHT, ZZEU, ZZFE); the PM key behind N is unread | outs.hpp |
| `lhl` | ZZBT level-Ema half-life; the PM key name is unread (falls back to `hl`) | zzbt.hpp |
| `lb.<i>` | ZZWJ lookbacks L_k (outputs a..d), from rodata -- zzwj has no cfg keys | zzwj.hpp |
| `lag.<i>`, `hl.<i>` | ZZPZ lag list and bank half-lives, from rodata -- zzpz has no cfg keys | zzpz.hpp |
| `half`, `step`, `count` | decoded.hpp averages (`zzhj.p.*`, `zztx.r.half`, `zzeb.p/r.half`, `zzcb.r.half`, `zzui.r.*`): half-life, slot step, slot count | decoded.hpp |
| `window`, `fast`, `slow` | ZZUI adaptive average (guess): window length, fast / slow smoothing constants | decoded.hpp |
| `window.am_open / am_close / pm_open / pm_close / t_max` | the session tod windows and the close on the trading clock | decoded.hpp, outs.hpp, zzie.hpp, zzor.hpp |
| `jumpval_int` | 1 when cfg gives jumpval as an int | zzqf.hpp |
| `ns` | ZZRI engine override of `dir` | zzri.hpp |

## 2. Per class

Format: what it measures / cfg keys / terms / model columns named in the specs (the full list of 209 is PM's featFile).

**ZZAA** -- cancelled orders: all-day resting-time sum (a) and count (b), side other minus side 0xff. Keys: none.
Terms: zzaa. Model: zzaa.a, zzaa.b.

**ZZAB** -- return of the binned price vs the day's reference R (fallback R2). Keys: hl, blen, loadCp (PM key names
unread). Terms: zzab, zzab2.

**ZZAG** -- order-age bands from today's mean +- sd of resting-order age; side imbalances of young / mid / old counts,
plus age sd's (two clocks: PM_QUIRKS 23). Keys: lvlId. Terms: zzag, zzag2. Model: zzag2.a / c / e / f.

**ZZAL** -- full-depth resting size and size-weighted mean price per side vs the reference price and vs yesterday's
ZZAL / ZZDS fields. A side with no orders enters b's average as 0 (PM_QUIRKS 1); f on a one-sided book: PM_QUIRKS 28.
Keys: hl, ptdata (ZZAL), ptdata2 (ZZDS, field mb), dump (not coded). Terms: zzal. Model: zzal.a..h.

**ZZAV** -- EMA of the cumulative buy / sell order-notional imbalance (orders in the first fxs s of each minute), clip
[-3, 3], decayed to now. Keys: fxs, hl. Terms: zzav, zzav2. Model: both.

**ZZBA** -- ratio of two Ema means of the same quantity (state: price and the trades' day range). Keys: none (the
half-lives are code constants). Terms: zzba. Model: zzba.

**ZZBD** (engine only, no spec) -- log-price / log-return averages on snapshot and trade clocks (PM_DATA.md, day-end
state; first push: PM_QUIRKS 8). Keys: none.

**ZZBO** -- EMA of cbrt(net added qty per side in the bin / visible depth of the first lvlId levels); c = a - b. Keys:
hl, lvlId, blen. Terms: zzbo. Model: zzbo.a, zzbo.c.

**ZZBS** -- log distance of the price from the mean price of the least- and most-traded (by notional) price cell of
the window; the window is [s, k - 1) whatever the samplers have filled; output only on the first row of a bin
(PM_QUIRKS 10). Keys: blen, qbt. Terms: zzbs, zzbs2. Model: zzbs.b, zzbs2.b.

**ZZBT** -- decayed buy / sell volume per traded price level: share of levels and volume share above / below the mid up
to `cutoff`, and the log distance between the price and the max-weight level below / above it. The level at the price
counts on both sides of the lookup; h = log(q / P); no level with weight on the asked side: PM_QUIRKS 2. Keys: cutoff,
hl, plus the level-Ema half-life (key name unread; engine `lhl`). Terms: zzbt, zzbt2. Model: zzbt.a, zzbt.b, zzbt2.a,
zzbt2.h.

**ZZCB** -- Ema mean of an Ema state (sell amount, level-1 ask size). Keys: none (private half-life). Terms: zzcb.
Model: zzcb.

**ZZDW** -- cbrt(EMA, once per bin, of resting bid order count minus yesterday's ZZHL 'n' for the minute). Keys: hl,
blen, ptdata (ZZHL). Terms: zzdw. Model: zzdw.

**ZZEB** (engine only, no spec) -- mid average. Keys: private half-lives only.

**ZZEF** -- multi-level OFI at events where the touch did not move, normalised to [-1, 1], EMA decayed to now
(one-sided quote: PM_QUIRKS 28). Keys: hl, lvlIdxList. Terms: zzef, zzef2. Model: zzef, zzef2.

**ZZEG** -- value / its EMA (channel mid over the multi-day high / low channel). zzeg starts its channel from the carried
day-end state; zzeg2 starts from the previous days' snapshot high / low (chan.bin; ex-rights and dividend days:
PM_QUIRKS 27, 30), extends it with today's, and its EMA starts empty each day with the ctor-default half-life. Keys:
zzeg: hl, loadCp; zzeg2: prevDays (checked, section 2b), blen (not read). Terms: zzeg, zzeg2. Model: zzeg, zzeg2.

**ZZEL** -- start-of-day constants: a = ZZDS msr, b = barra SRisk. Keys: none. Terms: zzel. Model: zzel.a, zzel.b.

**ZZEU** -- (ask - bid) / (ask + bid) imbalance of depth over the configured levels, summed over the last N snapshots,
each side scaled by its current best-level size. Keys: lvlIdxList, ring length N (engine `bts`). Terms: zzeu, zzeu2.

**ZZFB** -- snapshot total amount on a time grid vs the index (needs index input). Keys: blen (PM key name unread),
forH (not applied). Terms: zzfb.

**ZZFE** -- negative t-statistic of the last N snapshot mid returns (short-horizon reversal). Keys: N (engine `bts`).
Terms: zzfe, zzfe2. Model: zzfe, zzfe2.

**ZZFQ** -- volume-at-price profile (one bucket per exact price, EMA of buy / sell traded qty) vs yesterday's ZZGW
fields, scaled by the day means of qab / nab, clip [-10, 10]. A new limit order, a cancel or a trade at a price marks its
bucket; once per `blen` bin every MARKED bucket pushes its EMAs with the bin's traded qty and the marks are cleared; an
unmarked bucket keeps its mean (PM_QUIRKS 3). Keys: hl, blen, ptdata (ZZGW). Terms: zzfq. Model: zzfq.b, zzfq.e.

**ZZGH** -- buy / sell trade-amount imbalance over completed bins; b = a composite code with a table carried from
yesterday; a skipped sampler bin is filled with the side's last trade amount. Keys: blen (checked, section 2b), loadCp.
Terms: zzgh, zzgh2. Model: zzgh.b, zzgh2.b.

**ZZHI** -- book order-size means / medians (both, ask, bid) over the first lvlId levels vs yesterday's ZZVC same-bin
fields, ratios and z-scores clipped to [-10, 10]. Keys: lvlId, ptdata (ZZVC). Terms: zzhi, zzhi2.

**ZZHJ** -- accumulated amount x log(mid / yesterday's same-slot mid), over mean(p). Keys: private half / step /
count. Terms: zzhj. Model: zzhj.

**ZZHK** -- log(price of the largest-qty bid level / best ask); other outputs are depth imbalances over an EMA-adapted
level count (d on a one-sided book: PM_QUIRKS 28). Keys: hl (> 0 enables the EMA-depth path), lvlId (count clip).
Terms: zzhk. Model: zzhk.d.

**ZZHO** -- imbalance (buy - sell) of decayed new-order + cancel activity, each record weighted 1.0 less 0.1 per level
of its OWN side priced strictly better, at most nine, counted on the book before the record is applied; a cancel that
did not find its order: PM_QUIRKS 29; unused third Ema: PM_QUIRKS 15. Keys: hl. Terms: zzho, zzho2. Model: zzho, zzho2.

**ZZHT** -- imbalance of windowed sums of cumulative buy / sell trade notional over the last N snapshots. Keys: N (key
unread; engine `bts`). Terms: zzht.

**ZZHX** -- RSI on bin-to-bin mid changes; d = EMA_hlf(RSI). Keys: hl, hlf, hlr, factor, blen, loadCp (hlr / factor
enter output a only, which the engine does not produce). Terms: zzhx. Model: zzhx.d.

**ZZIE** -- order-age bands from yesterday's ZZQI thresholds (Lo = s, Hi = m); side imbalances of young / mid / old.
Keys: lvlId, weight mode (engine `ptb`), ptdata (ZZQI). Terms: zzie .. zzie5.

**ZZJA** -- ssqrt(today's cumulative snapshot field / H[minute] x scale). Keys: prevDays, forH (not applied). Terms:
zzja. Model: zzja.

**ZZJB** -- price / pre_close - 1 and a composite slot code. Keys: blen (checked, section 2b). Terms: zzjb, zzjb2.
Model: zzjb.b, zzjb2.b.

**ZZJX** -- per `blen` bin of the last price, the bin's log return on the PRE CLOSE, frozen when the bin is first seen;
the completed bins' prices are cut into `qbt` cells and the outputs are the mean frozen return of the cell holding the
bin nearest to (a) / farthest from (b) the current price (PM_QUIRKS 7). Keys: blen, qbt; hl is read and unused. Terms:
zzjx, zzjx2, zzjx3. Model: zzjx.a, zzjx2.a, zzjx3.a, zzjx3.b.

**ZZKO** -- decayed EMA of the cumulative buy / sell trade-notional imbalance (trades in the first fxs s of each
minute). Keys: fxs, hl. Terms: zzko. Model: zzko.

**ZZKP** -- (A - B) / (A + B) with A / B = cbrt of the per-side decayed EMA SUM; every new order pushes its own
notional into its side's EMA. Keys: hl. Terms: zzkp. Model: zzkp.

**ZZLF** -- bid-minus-ask imbalance of the size placed within the last `lt` seconds and still resting inside rung
`lvlId` of a ladder around the BOOK's mid, the rung width scaled by the stock's ZZDS 30-minute 'vr' value at its first
row (the same scale as ZZSO's band; no scale when <= 0). Only orders at least as large as the side's ZZAC quantile `low`
for the current 5-minute bin count (row choice: PM_QUIRKS 17). Keys: lt, lvlId, low, ptdata (ZZDS). Terms: zzlf.
Model: zzlf.

**ZZLK** -- (bid - ask) / (bid + ask) counts of resting orders with remaining shares > yesterday's ZZUG 'm' (a size
threshold; 's' takes no part) over the first lvlId levels. Keys: lvlId, ptdata (ZZUG samplerSS). Terms: three (zzlk ...).

**ZZMH** -- ssqrt(mean of (s x drawdown from the session high)^2 / m). Keys: hl, m, s, loadCp. Terms: zzmh. Model: zzmh.

**ZZMO** -- (bid - ask) / (bid + ask) of the volume placed in the last lt seconds and still resting within the first
lvlId levels. Keys: lvlId, lt. Terms: zzmo.

**ZZOE** -- decayed EMA of +-1 per LARGE order (qty above the lsq quantile) whose level -- the level the order came to
REST on: a best-own order rests at its side's best, a market order nowhere -- has index <= N or is new; clip [-5, 5].
Keys: lsq, lvlId, hl. Terms: zzoe. Model: zzoe.

**ZZOP** -- EMAs of the order's age at each fill (all / buy / sell), seeded from the ZZSQ priors, plus the priors. Age =
the trade's exchange second minus the order's, the order being read BEFORE the book applies the fill. Keys: hl. Terms:
zzop, zzop2. Model: zzop.a, zzop2.b, zzop.i, zzop.j.

**ZZOR** -- (bid - ask) / (bid + ask) counts of resting orders whose remaining SIZE is above / inside / below the
mean +- sd of today's new-order sizes (a size band, not a price band). Keys: lvlId.
Terms: zzor, zzor2. Model: zzor.a, zzor2.a.

**ZZOW** -- EMA of a 1 / level-weighted bid vs ask depth imbalance (log1p qty or order count). Keys: hl, dir, ls.
Terms: zzow, zzow2. Model: zzow2 only (PM's featFile line 54; zzow is computed but not a model column).

**ZZPE** -- five barra style exposures (STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD), constant all day. Keys: fn.
Terms: zzpe. Model: zzpe.a..e.

**ZZPK** -- candle-shape statistic (2 (a - b) - |c - d|) / scale. Keys: hl. Terms: zzpk. Model: zzpk.

**ZZPP** -- order counts in the first lvlId levels (both / each side) vs yesterday's ZZQI ab / a / b, and their z-scores
with cd / c / d. Keys: lvlId, ptdata (ZZQI). Terms: two (zzpp ...).

**ZZPZ** -- touch-queue growth over a 10-snapshot ring: per entry (lag L) the qty resting at the old best price, read in
each snapshot from L rows back to the newest; r = the LAST value over the FIRST, indicator r >= 2; outputs =
(r_bid - r_ask) / (r_bid + r_ask) and the difference of the two sides' decayed indicator sums. Keys: none (private lag /
hl lists). Terms: zzpz. Model: zzpz.a..d.

**ZZQF** -- log-mid kernel smoother over `sthspan`, ZigZag swings of size `jumpval`; outputs swing size, position,
swing differences. Every snapshot from 09:30:00 on enters the smoother, the lunch break's included (PM_QUIRKS 18;
one-sided quote: PM_QUIRKS 28); the local-linear fit is used from three points on. Keys: sthspan, sOrder, jumpval,
ptdata (ZZDS: field 'h' for the terms with an int jumpval), forOut (zzqf2 only). Terms: zzqf.q, zzqf2.q .. zzqf8.q,
zzqf9, zzqf10. Model: a, b, c1..c4.

**ZZQJ** (engine only, no spec) -- trade-clock EMA of the running VWAP (PM_DATA.md, day-end state).

**ZZQO** -- per-interval book-list sums by side: counts, qty, notional; d over a ZZQO field. Keys: ptdata (ZZQO),
dump. Terms: zzqo. Model: zzqo.a..f.

**ZZRB** -- decayed EMA of +-1 per aggressive order reaching mlc fills, clip [-5, 5]. Keys: hl, mlc. Terms: zzrb.
Model: zzrb.

**ZZRG** -- sqrt(EMA((mid - EMA(mid))^2)), in price units. Keys: hl. Terms: zzrg. Model: zzrg.

**ZZRI** -- weighted mean depth level per side (weights per dir), relative gap of that level to the other side's
best, and their imbalance. Keys: dir. Terms: zzri ("s"), zzri2 ("ns"). Model: zzri.f, zzri2.a, zzri2.f.

**ZZRO** -- micro-price D over the first lvlId levels vs mid and their EMAs (log ratios), EMA and sd of log changes
of D (one-sided book: PM_QUIRKS 28). Keys: hl, lvlId. Terms: zzro, zzro2.

**ZZSA** -- binned price and day low relative to a reference carried from a day-info store. Keys: hl, blen, loadCp,
dumpCp. Terms: zzsa, zzsa2. Model: 4 columns.

**ZZSF** -- EMA of the relative distance of cancelled orders from the opposite best (sell above ask: c, buy below bid:
d). Keys: hl. Terms: zzsf. Model: zzsf.c, zzsf.d.

**ZZSO** -- decayed EMA of +-1 per LARGE order (qty above the lsq quantile of its side's ZZAC row for the current
5-minute bin; row choice: PM_QUIRKS 17) priced within N x vr / 10 of the live book mid on the passive side, clip
[-5, 5]; vr from the stock's ZZDS 30-minute 'vr' value at its first row, read once at construction. Pushed at the
exchange-stamp clock. Keys: lsq, lvlId (N), hl, ptdata (ZZDS). Terms: zzso. Model: zzso.

**ZZTS** -- in-session buy notional since the previous output, as (BUY - q) / q with q = yesterday's ZZTS 'q' at the
row (BUY - SELL, BUY, SELL, TOT in dump mode); accumulators zeroed at
every output call (PM_QUIRKS 9). Keys: dump, ptdata (ZZTS). Terms: zzts. Model: zzts.

**ZZTX**, **ZZUI** (engine only, no spec) -- trade / snapshot averages. Keys: private half / step / count / window /
fast / slow (ZZUI guessed).

**ZZUC** -- mean size of the orders that came to rest today so far (both sides / asks / bids; a running day mean, never
cleared; matches do not enter) minus yesterday's ZZUG ab / a / b at each `blen` bin, and the same scaled by the day means
of cd / c / d; EMAs (cbrt for a..c). Keys: hl, blen, ptdata (ZZUG). Terms: zzuc. Model: zzuc.c, zzuc.d, zzuc.f.

**ZZUP** -- ratio of two Ema means (fast / slow price average). Keys: none. Terms: zzup. Model: zzup.

**ZZVM** -- running VWAP / its EMA on trades. Keys: hl. Terms: zzvm, zzvm2. Model: zzvm, zzvm2.

**ZZVX** -- two Ema means (day-range averages). Keys: hl. Terms: zzvx. Model: zzvx.a.

**ZZWA** -- full-depth book sizes vs free float and vs yesterday's ZZWA / ZZMS profiles; changes vs lag rings (warm-up:
PM_QUIRKS 6). Keys: ptdata0 (SOD), ptdata (ZZWA), ptdata2 (ZZMS), dump; top-level useOb. Terms: zzwa. Model: zzwa.a..k.

**ZZWF** -- decayed EMA of +-1 per taker order whose cumulative filled qty reaches the lq quantile, clip [-5, 5]. The
order is keyed by its number, pushes once at the exchange-stamp clock, and is tested only from its second trade on
(PM_QUIRKS 19). The thresholds are one ZZCR row per stock, groups ab (buy) / as (sell). Keys: hl, lq (mlc read, unused).
Terms: zzwf. Model: zzwf.

**ZZWJ** -- multi-level (5 levels) step OFI summed over L_k snapshot steps, (bid - ask) / M. Keys: none (lookbacks
are rodata defaults). Terms: zzwj. Model: zzwj.a..d.

**ZZXC** -- per-interval trade counts / qty / amount by aggressor vs ZZXC 'q' / 'n'. Keys: ptdata (ZZXC), dump.
Terms: zzxc. Model: zzxc.a..d.

**ZZXO** -- minus the value-weighted mean bin index over the last 30 bins (window completed with yesterday's tail).
Keys: blen. Terms: zzxo. Model: zzxo.

**ZZXT** -- running mean / sd of today's in-session order sizes, each through an EMA that starts with the prior as one
push at session time 0; lvlId != 0: (bid - ask) count of resting orders larger than mean + sd over lvlId levels;
lvlId == 0: (mean - EMA(mean)) over ZZUG 'cd'. Pre-open orders do not enter the size statistics. Keys: hl, lvlId, ls,
ptdata (ZZUG). Terms: zzxt .. zzxt6. Model: zzxt, zzxt2, zzxt3 (mode 0), zzxt5, zzxt6.

**ZZXU** -- SuperTrend on (H + L) / 2 with an EMA range band: a = ssqrt(EMA(range) / EMA(price)), b = active band /
EMA(price). Keys: hl, tm, loadCp. Terms: zzxu. Model: zzxu.a, zzxu.b.

**ZZYG** -- touch-queue trend over lag depth L_i: x1 = (askUp - bidUp) / (...), x2 = (bidDown - askDown) / (...), fed
into decayed banks per half-life. Keys: hls, btsList. Terms: zzyg, zzyg2. Model: zzyg.0.a, zzyg.1.a, zzyg2.0.b.

**ZZYJ** -- resting-order age sums (all / below / inside / above the ZZUG band), (bid - ask) imbalance. Keys: hl,
lvlId, ptdata (ZZUG). Terms: zzyj .. zzyj5.

**ZZZL** -- beta-hedged log return vs reference points of the last 3 days (opens / closes / same minute). Keys:
prevDays (checked, section 2b), blen, forH, hl / lvlIdxList (unset). Terms: zzzl, zzzl2. Model: zzzl.d, zzzl.f,
zzzl2.b..g, zzzl2.i.

**ZZZS** -- R = EMA(p - open) / EMA(day range) and R minus its EMA. Keys: hl, loadCp. Terms: zzzs. Model: zzzs.a.

Term count: the specs and engine name 122 terms across these classes; PM_DATA.md (day-end state) also lists CDB / CDC
families in the .jz (engine: `cdc.lp` = last trade price) -- whether they are the remaining 2 of the 124 cfg terms is
unread.

## 2b. Keys the engine checks instead of reading

The engine has these values as literals (or has no code for the key). research/engine/cpp/param_check.hpp compares the
key, when the constants file has it, with what is implemented; a disagreement is listed on stderr (the config value is
not printed) and the run stops with status 3 (the C API: ce_err_input, the lines in ce_last_error). An absent key is not
a disagreement. CRUCIBLE_PARAM_CHECK=warn prints and goes on, =off skips the check. Called from engine_ctx::load
(runner.hpp), so the binary and the library both run it.

| term.key | what the engine implements | where | a disagreement is |
|---|---|---|---|
| zzzl*.prevDays | a fixed number of reference days: the length of the lag arrays | families/zzzl.hpp | any other value |
| zzgh.blen, zzgh2.blen | bin width = session length / slot count; the slot count is a template argument | families/zzgh.hpp, state.hpp `session` | any other value |
| zzjb.blen, zzjb2.blen | the same | families/zzjb.hpp | any other value |
| zzeg*.prevDays | the channel input chan.bin covers a fixed number of previous trading days; the count is the exporter's | research/engine/run_cpp.py, lake.py prev_channel; param_check.hpp `chan_prev_days` | any other value |
| zzlf.high | no upper size bound (only `low`) | families/zzlf.hpp | present and non-zero |
| zzow*.ls, zzxt*.ls | nothing: role and default unread | families/zzko.hpp, zzxt.hpp | present at all |
| loadCp of zzgh*, zzhx, zzmh, zzxu, zzzs, zzpk, zzvx | yesterday's state is always loaded | families/zzgh.hpp, zzuc.hpp, zzxu_pm.hpp, zzrg.hpp, zzpk_pm.hpp, zzvx_pm.hpp | present and exactly 0 |
| zzhx.hlr, zzhx.factor | report only: both enter output a alone | families/zzuc.hpp | never (one note line under =warn) |

Deliberately not read and not checked (output / housekeeping flags, no factor value depends on them): dump, dumpCp,
useOb, forOut. Not read and not checked: zzeg2.blen.

Keys PM's term code may not use (checked in the term library by the key's bytes and the code references to them):
- dir and forH ARE read by name: ZZOW / ZZRI dir, ZZJA / ZZFB / ZZZL forH. The engine fixes dir per term name
  (zzow / zzri = "s", zzow2 / zzri2 = "ns") and reads only zzzl.forH.
- mlc (ZZWF): present as a string, no code reference found -- probably unused (PM_QUIRKS 16), not conclusive.
- m, s (ZZMH): one-letter names cannot be judged this way; ZZMH's ctor has to be read.
- zzjx hl: unused (PM_QUIRKS 16, from the class's code).

## 3. Why these are trained

- The model is `sampler.regressors`: one regressor whose output is the equal-weight blend of 3 LightGBM boosters over
  the featFile's 209 columns (LOGIC_CONFIG.md). Each column is `<cfg term>.<output>`.
- Four session sub-models (cfg `eHms`): s1 to 09:40, s2 to 10:00, s3 to 14:30, s4 to the close; each is the mean of 3
  fits (PM_DATA.md, models; ../STATUS.md session map).
- Several terms of one class run the same code and differ only by their keys (time scale `hl` / `blen` / `sthspan`,
  depth `lvlId` / `lvlIdxList`, threshold `lsq` / `jumpval` / `cutoff`, weighting `dir`). Role (interpretation):
  LightGBM picks among these variants per split, so the configured parameter grid is how PM exposes several horizons /
  depths / thresholds of one signal to the model, and only some variants' outputs are model columns (e.g. zzag2 but not
  zzag).
- PM feeds LightGBM a float32 matrix (PredictForMat, data_type 0); state stays double.
