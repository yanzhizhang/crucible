# PM factor config: per-parameter reference (cfg.json `term` list)

PM's runtime config cfg.json holds `term: list[124] of {name, type, <per-term keys>}` (LOGIC_CONFIG.md). The values
stay on 97 (cfg.json and the private `runtime_consts.tsv` the engine reads through `rc("<term>.<key>")`); this file
gives key NAMES and MEANINGS only. Numbers below are either code constants read from the binary or values already
written in the repo docs (cited). Everything here is traceable to docs/specs/ZZ*.md, LOGIC_CONFIG.md, TABLES.md,
LEVELS.md, STATUS.md, docs/PM_DATA.md (day-end state, samplerS) or research/engine/cpp/families/*.hpp.

Conventions used throughout:
- **trading clock** = PM's lunch-free clock 0..14400 s (09:30 = 0, 11:30-13:00 removed; 0x132aa0, ZZXU.md / ZZSO.md).
  Every half-life and bin width below is in seconds of this clock unless stated.
- **shared Ema** = PM's one EMA object (0x1329d0): per push `w = w d + 1`, `s = s d + x`, `d = 2^(-dt / hl)`, cut to 0 past
  20 half-lives; the mean is `s / w` (ZZBT.md, decoded.hpp `pm_ema`).
- **ptdata tables** = hstats samplerS cubes (one per class name, e.g. ZZUG, ZZQI) built after the previous session; each
  cell is the median over the last 22 trading days, day D included, of a per-(stock, bar) daily value (PM_DATA.md, samplerS). A
  term reads the row with the last label <= now (TABLES.md). samplerR parquets (ZZAC, ZZCR) hold per-stock order-size
  quantiles (ZZSO.md, ZZWF.md).
- "role (interpretation)" marks a reason that is ours, not read from code. "unread" = the specs say open / unread / guessed.

## 1. Common keys

| key | what it controls (read) | classes | unit | why several values (role (interpretation) unless stated) |
| --- | --- | --- | --- | --- |
| `name` | the term's name; model columns are `<name>.<output>` (STATUS.md) | all | string | each variant of a class is a separate term with its own name |
| `type` | the class (cte::TermZZxx) that implements the term | all | string | -- |
| `hl` | half-life of the class's shared Ema(s) | AL, AV, BO, BT (total-volume Ema), DW, EF, FQ (per price-bucket Emas), HK, HO, HX (U / D Emas), KO, KP, MH, OE, OP, OW, RB, RG, RO, SA, SF, SO, UC, VM, WF, XT, XU, YJ, ZS; read but unused by ZZJX | trading-clock s | several time scales of the same signal: short hl = fast reaction / short memory, long hl = slow, smoothed level; LightGBM can mix them. PM_DATA.md (day-end state) lists state EMAs from 10 s to 600 s |
| `hlf`, `hlr` | ZZHX: `hlf` = half-life of the EMA of RSI (zzhx.d), `hlr` = half-life of the |RSI - EMA(RSI)| Emas | HX | trading-clock s | separate smoothing of the oscillator and of its deviation |
| `hls` (list) | ZZYG: one bank entry per element; element i = half-life of bank1[i] / bank2[i] (binding by name read, per-element loop not traced) | YG | trading-clock s | one output per time scale inside one term |
| `blen` | bin width of the time-binned sampler (0x133d50: last value per bin, gaps forward-filled) | BO, BS, DW, FQ, GH, HX, JB, JX, UC, XO, ZL, SA | trading-clock s | coarser / finer time resolution of the same series; in GH / JB also the slot grid of the carried profile; in BS / JX the window holds the bins seen so far |
| `qbt` | number of price cells of the grid built over the window's completed bins (0x134470) | BS, JX | count | resolution of the price histogram (coarse vs fine value-area) |
| `lvlId` | book depth: number of levels walked from the best (<= 0 or negative = all levels) | AG, BO, HI, IE, LK, OR, PP, RO, YJ, XT | levels | how deep in the book the signal looks: touch-only vs deep book |
| `lvlId` (other uses) | HK: clip of the per-side level count; XT: `lvlId == 0` switches to the ssqrt / ZZUG-cd formula, `!= 0` = band count over lvlId levels; OE: gate "order's level index <= N or a new level"; SO: band half-width `N * vr / 10` around the mid (not a depth) | HK, XT, OE, SO | levels / scale | same as above; in SO = how close to the mid an order must be |
| `lvlIdxList` (list) | explicit 0-based level indices summed / differenced (OFI in EF, depth in EU); unset in ZZZL | EF, EU, ZL | level indices | which book levels enter: touch only vs deeper levels (zzef 1 entry, zzef2 5 entries, ZZEF.md) |
| `lsq` | which order-size quantile counts as "large": the code maps to one of the q columns of the side's ZZAC samplerR row for the time bin (the table holds nine, q5 .. q98); the mapping in the engine is confirmed by grade | OE, SO | quantile code | how large an order must be to count: a low quantile = most orders, a high one = only the biggest |
| `lq` | same mapping into ZZCR samplerR per-stock quantiles of cumulative filled qty, one row per stock; BUY / SELL groups in use: ab.q* / as.q* (best by grade) | WF | quantile code | threshold for an aggressive order to count |
| `mlc` | ZZRB: fill count at which an aggressive order is counted (once). ZZWF: read into [0x140] but no slot uses it | RB, (WF) | fills | "multi-fill sweep" threshold |
| `fxs` | only records in the first `fxs` seconds of each minute are counted; the first one after second fxs clears the sums | AV (orders), KO (trades) | seconds into the minute | role (interpretation): isolates the flow at the turn of each minute |
| `cutoff` | ZZBT: quantile fraction X of pass 2 in 0x134b50 (stop when the cumulative level volume reaches X of the side total) | BT | fraction | how much of the traded volume defines the "zone" |
| `dir` | "s" or "ns": RI weights levels by log1p(qty) ("s") or order count ("ns"); OW mode log1p(qty)/i ("s") vs count/i ("ns") | RI, OW | string | quantity vs order-count view of the same depth shape |
| `ls` | read by the ctor; role unread (XT: probably a pre-open flag) | OW, XT | -- | unread |
| `ptb` | ZZIE weight mode: 0 = each order counts 1, 1 = weighted by remaining qty (cfg key binding listed as open in ZZIE.md; engine reads `<name>.ptb`, "zzie2..zzie5 have ptb") | IE | flag | counts vs volume |
| `tm` | ZZXU band multiplier on EMA(range) (ctor default 3.0) | XU | multiple of range | band width of the SuperTrend |
| `factor` | ZZHX: scale of output a | HX | scale | -- |
| `m`, `s` | ZZMH: m = output divisor C, s = drawdown scale (binding inferred, ZZMH.md; m = 3, s = 2 there) | MH | -- | -- |
| `prevDays` | number of prior days: ZZZL = lags of the reference opens / closes / minute prices; ZZJA = days behind its profile H (source unread) | JA, ZL | trading days | how far back the reference points reach |
| `forH` | bool: ZZZL index records must pass the session-time check (0x1336f0) when set; also read (absent) by ZZJA; listed as a zzfb key | ZL, FB, (JA) | bool | role in ZZFB unread |
| `sthspan` | ZZQF kernel window h: points older than t - h are dropped; also sets how long the morning's points weigh on the first afternoon values | QF | trading-clock s | several smoothing horizons of the same price path |
| `sOrder` | ZZQF smoother: 0 = weighted mean, 1 = local linear | QF | 0 / 1 | -- |
| `jumpval` | ZZQF ZigZag threshold. A float = the log-price move itself. An int = a switch only: the threshold becomes 0.01 / h with h the stock's ZZDS samplerS field 'h' (the int's value is not used; PM_QUIRKS.md #20) | QF | log price | several swing sizes: small threshold = many small swings, large = only big ones; the int form = one tick relative to the stock's price level |
| `forOut` | ZZQF2 only, string list; unread (engine reads no strings yet) | QF | strings | unread |
| `ptdata`, `ptdata0`, `ptdata2` | path of a prior-day hstats table (see conventions). AL: ZZAL + ZZDS; DW: ZZHL; FQ: ZZGW; HI / PP / IE: ZZVC / ZZQI; LK / XT / YJ: ZZUG samplerSS (daily); UC: ZZUG; QO: ZZQO; SO / LF: ZZDS; TS: ZZTS; WA: SOD + ZZWA + ZZMS; XC: ZZXC; QF: ZZDS (read by the base class, unused) | many | file path | the same intraday quantity normalised by yesterday's (22-day median) value for the same time of day |
| `fn` | ZZPE: barra exposure file (CEDxr4d/sod/barra) | PE | file path | -- |
| `dump` | debug / raw mode: AL outputs raw sums; TS / QO / XC raw interval sums; WA; XO sentinel flag (never set) | AL, QO, TS, WA, XC, XO | bool | not a model variant |
| `loadCp` / `dumpCp` | per-term checkpoint flags: load yesterday's state from / save today's to the policy checkpoint (.jz); `dumpCpFile` is the policy-level path (STATUS.md) | GH, HX, MH, SA, XU, ZS | bool | carry state across days (e.g. ZZGH's per-bin table and offset, ZZXU's high / low / bands) |
| `useOb` | top-level bool: ZZWA walks the full order book in slot 7 | WA (cfg top level) | bool | -- |

Engine-only names (private constants in runtime_consts.tsv, not PM cfg keys or not confirmed as such):

| name | meaning | where |
| --- | --- | --- |
| `bts` | ring length N in snapshots (ZZHT, ZZEU, ZZFE; "to confirm": the specs list the cfg key behind N as open for HT / FE) | outs.hpp |
| `lhl` | ZZBT level-Ema half-life ([0x168]); the PM key name is unread (falls back to `hl` in the engine) | zzbt.hpp |
| `lb.<i>` | ZZWJ lookbacks L_k (outputs a..d), from rodata 0x17e720 -- zzwj has no cfg keys | zzwj.hpp, ZZWJ.md |
| `lag.<i>`, `hl.<i>` | ZZPZ lag list and bank half-lives, rodata 0x17d330 / 0x17d340 -- zzpz has no cfg keys | zzpz.hpp, ZZPZ.md |
| `btsList` (PM key) / "lags" | ZZYG: lag depth L_i of the touch-queue walk (one bank entry each) | zzyg.hpp, ZZYG.md |
| `half`, `step`, `count` | decoded.hpp averages: `zzhj.p.half/step/count`, `zztx.r.half`, `zzeb.p/r.half`, `zzcb.r.half`, `zzui.r.half/step/count` = half-life, slot step, slot count | decoded.hpp |
| `window`, `fast`, `slow` | ZZUI guessed adaptive average: window length, fast / slow smoothing constants `2 / (n + 1)` | decoded.hpp (guess) |
| `window.am_open/am_close/pm_open/pm_close/t_max` | the session tod windows (and the close on the trading clock) used by the engine | decoded.hpp, outs.hpp |
| `jumpval_int` | 1 when cfg gives jumpval as an int | zzqf.hpp |
| `pair` | ZZWF engine switch for which ZZCR groups are BUY / SELL | zzwf.hpp |
| `ns` | ZZRI engine override of `dir` | zzri.hpp |

Keys that stay unexplained: `ls` (OW, XT), `forOut` (QF2), `forH` (FB), `factor` beyond "scale of a" (HX), the cfg key
names behind ZZAB / ZZFB bin widths, ZZFE / ZZHT ring length, ZZBT [0x168], ZZIE weight byte, ZZMO nlvl / age threshold,
ZZQO / ZZXC dump flags, and the keys of the classes whose spec names none (ZZAA, ZZBA, ZZCB, ZZEG, ZZEL, ZZLF, ZZPK, ZZUP,
ZZVX).

## 2. Per class

Format: what it measures / cfg keys / terms / model columns (as stated in the docs; "not listed" = the docs give the
outputs but not which are model columns) / open.

**ZZAA** -- cancelled orders: all-day resting-time sum (a) and count (b), side other minus side 0xff. Keys: none named.
Terms: zzaa. Model: zzaa.a, zzaa.b. Open: per-interval vs cumulative pair; side mapping.

**ZZAB** -- return of the binned price vs the day's reference R (fallback R2). Keys: bin width w / count n (key names
unread). Terms: zzab, zzab2. Model: not listed (zzab2 at feed level). Open: what R / R2 hold.

**ZZAG** -- order-age bands from today's mean +- sd of resting-order age; side imbalances of young / mid / old counts,
plus age sd's. Keys: lvlId. Terms: zzag, zzag2. Model: zzag2.a / c / e / f. Open: band-counter mapping, qty weight.

**ZZAL** -- full-depth resting size and size-weighted mean price per side vs the reference price and vs yesterday's
ZZAL / ZZDS fields. Output b = log of the plain average of the two sides' mean prices over the reference price; a side
with no orders enters that average as 0 (limit-up / limit-down: b drops by ln 2; PM_QUIRKS.md #1). Keys: hl, ptdata
(ZZAL), ptdata2 (ZZDS, field mb), dump. Terms: zzal. Model: zzal.b among a..h (all eight match PM). Open: slot 8.

**ZZAV** -- EMA of the cumulative buy / sell order-notional imbalance (orders in the first fxs s of each minute), clip
[-3, 3], decayed to now. Keys: fxs, hl. Terms: zzav, zzav2. Model: both.

**ZZBA** -- ratio of two Ema means of the same quantity (state: price and the trades' day range, zzba.hpp). Keys: none
named. Terms: zzba. Model: zzba. Open: zzba.p / r (no weight fits).

**ZZBD** (engine only, no spec) -- log-price / log-return averages on snapshot and trade clocks (PM_DATA.md, day-end state). Keys:
none named. Open: drSumS / drSumT not produced (STATUS.md).

**ZZBO** -- EMA of cbrt(net added qty per side in the bin / visible depth of the first nlvl levels); c = a - b. Keys:
hl, lvlId, blen. Terms: zzbo. Model: zzbo.a, zzbo.c.

**ZZBS** -- log distance of the price from the mean price of the least- and most-traded (by notional) price cell of
the window. Keys: blen, qbt. Terms: zzbs, zzbs2. Model: zzbs.b, zzbs2.b. Open: rec+0x58 field, gap fill (inferred).

**ZZBT** -- decayed buy / sell volume per traded price level (price-sorted list): share of levels and volume share
above / below the mid up to `cutoff`, and the log distance between the price and the max-weight level below / above it.
Output h = log(q / P) for the level with the largest decayed SELL weight below the price; when no level on the asked side
has positive weight the level is the lowest price in the map (PM_QUIRKS.md #2). Keys: cutoff, hl, plus [0x168] level-Ema
hl (key name unread; engine `lhl`). Terms: zzbt, zzbt2. Model: zzbt.a, zzbt.b, zzbt2.a, zzbt2.h.

**ZZCB** -- Ema mean of an Ema state (sell amount, level-1 size). Keys: none named. Terms: zzcb. Model: zzcb.

**ZZDW** -- cbrt(EMA, once per bin, of resting bid order count minus yesterday's ZZHL 'n' for the minute). Keys: hl,
blen, ptdata (ZZHL). Terms: zzdw. Model: zzdw. Open: none.

**ZZEB** (engine only, no spec) -- mid average; zzeb.r open. Keys: private half-lives only.

**ZZEF** -- multi-level OFI at events where the touch did not move, normalised to [-1, 1], EMA decayed to now. Keys:
hl, lvlIdxList. Terms: zzef, zzef2. Model: zzef, zzef2.

**ZZEG** -- value / its EMA (channel mid over the multi-day high / low channel). zzeg starts its channel from the carried
day-end state; zzeg2 starts from the previous days' snapshot high / low, extends it with today's, and its EMA starts
empty each day with its own half-life (a code constant of the engine, found by grade). Keys: none named. Terms: zzeg,
zzeg2. Model: zzeg, zzeg2.

**ZZEL** -- start-of-day constants: a = ZZDS msr, b = barra SRisk (zzel.a / b binding guessed in STATUS.md, exact on
the 1202 grade). Keys: none named. Terms: zzel. Model: zzel.a, zzel.b.

**ZZEU** -- side imbalance of depth over the configured levels, summed over the last N snapshots and scaled by the
current best-level size. Keys: level list (lvlIdxList in the engine), ring length N (engine `bts`). Terms: zzeu,
zzeu2. Model: not listed. Open: which arrays are bid / ask.

**ZZFB** -- snapshot total amount on a time grid vs the index (needs index input). Keys: bin width (unread), forH
(listed as a zzfb key). Terms: zzfb. Model: not listed. Open: K 17b8f8, out[1] denominator.

**ZZFE** -- negative t-statistic of the last N snapshot mid returns (short-horizon reversal). Keys: N (engine `bts`,
to confirm). Terms: zzfe, zzfe2 ("window lengths differ"). Model: zzfe, zzfe2 (zzfe .997 on the capture grade).

**ZZFQ** -- volume-at-price profile (one bucket per exact price, EMA of buy / sell traded qty) vs yesterday's ZZGW
fields, scaled by the day means of qab / nab, clip [-10, 10]. A new order, a cancel or a trade at a price creates / marks
its bucket; once per `blen` bin every MARKED bucket pushes its EMAs with the bin's traded qty (0 if only orders or cancels
touched it) and the marks are cleared; an unmarked bucket keeps its mean (PM_QUIRKS.md #3). Keys: hl (per-bucket Emas),
blen (the push cadence), ptdata (ZZGW). Terms: zzfq. Model: zzfq.b, zzfq.e.

**ZZGH** -- buy / sell trade-amount imbalance over completed bins; b = composite code 25 m + 5 c + T[m] with T
carried from yesterday. Keys: blen, loadCp (dumpCp). Terms: zzgh, zzgh2. Model: zzgh.b, zzgh2.b. Open: slot 12 per-bin
value (multi-day runs only).

**ZZHI** -- book order-size means / medians (both, ask, bid) over the first lvlId levels vs yesterday's ZZVC same-bin
fields, ratios and z-scores clipped to [-10, 10]. Keys: lvlId, ptdata (ZZVC). Terms: zzhi, zzhi2. Model: not listed
(zzhi.b graded).

**ZZHJ** -- accumulated amount x log(mid / yesterday's same-slot mid), over mean(p). Keys: private half / step /
count. Terms: zzhj. Model: zzhj. Open: multiplier / decay.

**ZZHK** -- log(price of the largest-qty bid level / best ask); other outputs are depth imbalances over an EMA-adapted
level count. Keys: hl (>0 enables the EMA-depth path), lvlId (count clip). Terms: zzhk. Model: zzhk.d.

**ZZHO** -- imbalance (buy - sell) of decayed band-weighted new-order + cancel activity (weight 1 - 0.1 k, k = opposite
levels crossed). Keys: hl. Terms: zzho, zzho2. Model: zzho, zzho2. Open: units of the band walk.

**ZZHT** -- imbalance of windowed sums of cumulative buy / sell trade notional over the last N snapshots. Keys: N (key
unread; engine `bts`). Terms: zzht. Model: not listed.

**ZZHX** -- RSI on bin-to-bin mid changes; d = EMA_hlf(RSI). Keys: hl, hlf, hlr, factor, blen, loadCp. Terms: zzhx.
Model: zzhx.d.

**ZZIE** -- order-age bands from yesterday's ZZQI thresholds (Lo = s, Hi = m); side imbalances of young / mid / old.
Keys: lvlId, weight mode (engine `ptb`), ptdata (ZZQI). Terms: zzie .. zzie5. Model: not listed.

**ZZJA** -- ssqrt(today's cumulative snapshot field / H[minute] x scale). Keys: prevDays. Terms: zzja. Model: zzja.
Open: H's source (back-solve vs ZZMS failed) and the scale.

**ZZJB** -- price / pre_close - 1 and a composite slot code. Keys: blen (engine header). Terms: zzjb, zzjb2. Model:
zzjb.b, zzjb2.b. Open: threshold values, K 17ca20.

**ZZJX** -- per `blen` bin of the mid, the bin's log return on the PRE CLOSE, frozen when the bin is first seen; the
completed bins' prices are cut into `qbt` cells and the outputs are the mean frozen return of the cell holding the bin
nearest to (a) / farthest from (b) the current price. The reference is stored once per day (PM_QUIRKS.md #7); the current,
unfinished bin is not part of the grid. Keys: blen (bin width), qbt (cells); hl is read and unused. Terms: zzjx, zzjx2,
zzjx3. Model: zzjx.a, zzjx2.a, zzjx3.a, zzjx3.b. Open: the far cell's choice (zzjx3.b).

**ZZKO** -- decayed EMA of the cumulative buy / sell trade-notional imbalance (trades in the first fxs s of each
minute). Keys: fxs, hl. Terms: zzko. Model: zzko.

**ZZKP** -- (A - B) / (A + B) with A / B = cbrt of the per-side decayed EMA SUM; every new order pushes its own
notional price x qty into its side's EMA. Keys: hl. Terms: zzkp. Model: zzkp.

**ZZLF** -- bid-minus-ask imbalance of the size placed within the last `lt` seconds and still resting inside rung
`lvlId` of a ladder around the mid: ask rung k = mid x (1 + s k / 10), bid rung k = mid x (1 - s k / 10), k = 1..10, with
s = sqrt(vr / 240), vr = the stock's ZZDS 30-minute sampler value at its first row (the same scale as ZZSO's band; no
scale when <= 0). Only orders at least as large as the side's ZZAC quantile q<low> for the current 5-minute bin count.
Keys: lt (look-back, s), lvlId (the rung), low (quantile code of the size bound), ptdata (ZZDS). Terms: zzlf. Model: zzlf.

**ZZLK** -- (bid - ask) order counts inside yesterday's ZZUG band [lo = day mean of 'm', hi = day mean of 's'] over the
first lvlId levels. Keys: lvlId, ptdata (ZZUG samplerSS). Terms: three (zzlk ...). Model: not listed.

**ZZMH** -- ssqrt(mean of (s x drawdown from the session high)^2 / m). Keys: hl, m, s, loadCp. Terms: zzmh. Model:
zzmh. Open: rebase of the carried clock.

**ZZMO** -- (bid - ask) / (bid + ask) of the volume placed in the last lt seconds and still resting within the first lvlId
levels. Keys: lvlId, lt, name. Terms: zzmo.

**ZZOE** -- decayed EMA of +-1 per LARGE order (qty above the lsq quantile) whose price level index <= N or is new;
clip [-5, 5]. Keys: lsq, lvlId, hl. Terms: zzoe. Model: zzoe.

**ZZOP** -- EMAs of the order's age at each fill (all / buy / sell), seeded from the ZZSQ priors, plus the priors. Age =
the trade's exchange second minus the order's, the order being read BEFORE the book applies the fill (a fill that
completes its order still counts). Keys: hl (ctor default 300, ZZOP.md). Terms: zzop, zzop2. Model: zzop.a, zzop2.b,
zzop.i, zzop.j.

**ZZOR** -- (ask - bid) counts of resting orders above / inside / below today's order-price mean +- sd. Keys: lvlId.
Terms: zzor, zzor2. Model: zzor.a, zzor2.a.

**ZZOW** -- EMA of a 1 / level-weighted bid vs ask depth imbalance (log1p qty or order count). Keys: hl, dir, ls.
Terms: zzow, zzow2. Model: zzow, zzow2.

**ZZPE** -- five barra style exposures (STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD), constant all day. Keys: fn.
Terms: zzpe. Model: zzpe.a..e (exact on the 1202 grade).

**ZZPK** -- candle-shape statistic (2 (a - b) - |c - d|) / scale. Keys: none named. Terms: zzpk. Model: not listed.

**ZZPP** -- order counts in the first lvlId levels (both / each side) vs yesterday's ZZQI ab / a / b, and their z-scores
with cd / c / d. Keys: lvlId, ptdata (ZZQI). Terms: two (zzpp ...). Model: not listed.

**ZZPZ** -- touch-queue growth over a 10-snapshot ring: per entry (lag L) the qty resting at the old best price, read in
each snapshot from L rows back to the newest; r = the LAST value over the FIRST (the rows between do not enter), indicator
r >= 2; outputs = (r_bid - r_ask) / (r_bid + r_ask) and the difference of the two sides' decayed indicator sums. Keys:
none (private lag / hl lists, one pair per entry). Terms: zzpz. Model: zzpz.a..d.

**ZZQF** -- log-mid kernel smoother over `sthspan`, ZigZag swings of size `jumpval`; outputs swing size, position,
swing differences. Every snapshot from 09:30:00 on enters the smoother, the lunch break's included, at the clamped
trading clock (PM_QUIRKS.md #18); the local-linear fit is used from three points on. Keys: sthspan, sOrder, jumpval,
ptdata (ZZDS: field 'h' for the terms with an int jumpval), forOut (zzqf2 only). Terms: zzqf.q, zzqf2.q .. zzqf8.q,
zzqf9, zzqf10. Model: a, b, c1..c4.

**ZZQJ** (engine only, no spec) -- trade-clock EMA of the running VWAP (PM_DATA.md, day-end state).

**ZZQO** -- per-interval book-list sums by side: counts, qty, notional; d over a ZZQO field. Keys: ptdata (ZZQO),
dump flag (key unread). Terms: zzqo. Model: zzqo.e. Open: which event pushes the lists.

**ZZRB** -- decayed EMA of +-1 per aggressive order reaching mlc fills, clip [-5, 5]. Keys: hl, mlc. Terms: zzrb.
Model: zzrb.

**ZZRG** -- sqrt(EMA((mid - EMA(mid))^2)), in price units. Keys: hl. Terms: zzrg. Model: zzrg.

**ZZRI** -- weighted mean depth level per side (weights per dir), relative gap of that level to the other side's
best, and their imbalance. Keys: dir. Terms: zzri ("s"), zzri2 ("ns"). Model: zzri.f, zzri2.a, zzri2.f.

**ZZRO** -- micro-price D over the first lvlId levels vs mid and their EMAs (log ratios), EMA and sd of log changes
of D. Keys: hl, lvlId. Terms: zzro, zzro2. Model: not listed (zzro2.a is a model column).

**ZZSA** -- binned price and day low relative to a reference carried from a day-info store. Keys: hl, blen, loadCp,
dumpCp. Terms: zzsa, zzsa2 (spec says three terms). Model: 4 columns. Open: parked (reference values).

**ZZSF** -- EMA of the relative distance of cancelled orders from the opposite best (sell above ask: c, buy below bid:
d). Keys: hl. Terms: zzsf. Model: zzsf.c, zzsf.d.

**ZZSO** -- decayed EMA of +-1 per LARGE order (qty above the lsq quantile of its side's ZZAC row for the current
5-minute bin, i.e. the row labelled with the bin's end) priced within N x vr / 10 of the live book mid on the passive
side, clip [-5, 5]; vr = sqrt(v / 240) with v the stock's ZZDS 30-minute sampler value 'vr' at its first row, read once at
construction. Pushed at the exchange-stamp clock. Keys: lsq, lvlId (N), hl, ptdata (ZZDS). Terms: zzso. Model: zzso.

**ZZTS** -- in-session buy - sell notional vs yesterday's ZZTS 'q' (or raw sums in dump mode). Keys: dump, ptdata
(ZZTS). Terms: zzts. Model: not listed.

**ZZTX**, **ZZUI** (engine only, no spec) -- trade / snapshot averages whose clock / input are open (STATUS.md real
gaps). Keys: private half / step / count / window / fast / slow (ZZUI guessed).

**ZZUC** -- mean size of the orders that came to rest today so far (both sides / asks / bids; a running day mean, never
cleared; matches do not enter) minus yesterday's ZZUG ab / a / b at each `blen` bin, and the same scaled by the day means
of cd / c / d; EMAs (cbrt for a..c). Keys: hl, blen (the push cadence), ptdata (ZZUG). Terms: zzuc. Model: zzuc.c, zzuc.d,
zzuc.f.

**ZZUP** -- ratio of two Ema means (fast / slow price average, zzup.hpp). Keys: none named. Terms: zzup. Model: zzup.

**ZZVM** -- running VWAP / its EMA on trades. Keys: hl. Terms: zzvm, zzvm2. Model: zzvm, zzvm2.

**ZZVX** -- two Ema means (day-range averages, zzvx.hpp). Keys: none named. Terms: zzvx. Model: not listed.

**ZZWA** -- full-depth book sizes vs free float and vs yesterday's ZZWA / ZZMS profiles; changes vs R_W lags. Keys:
ptdata0 (SOD), ptdata (ZZWA), ptdata2 (ZZMS), dump; top-level useOb. Terms: zzwa. Model: not listed.

**ZZWF** -- decayed EMA of +-1 per taker order whose cumulative filled qty reaches the lq quantile, clip [-5, 5]. The
order is keyed by its number (buy: the bid order, sell: the ask order, the side being the trade record's own), pushes
once at the exchange-stamp clock, and is tested only from its second trade on (PM_QUIRKS.md #19). The thresholds are one
ZZCR row per stock (no time of day), groups ab (buy) / as (sell). Keys: hl, lq (mlc read, unused; PM_QUIRKS.md #16).
Terms: zzwf. Model: zzwf.

**ZZWJ** -- multi-level (5 levels) step OFI summed over L_k snapshot steps, (bid - ask) / M. Keys: none (lookbacks
are rodata defaults). Terms: zzwj. Model: zzwj.a..d.

**ZZXC** -- per-interval trade counts / qty / amount by aggressor vs ZZXC 'q' / 'n'. Keys: ptdata (ZZXC), dump flag.
Terms: zzxc. Model: not listed (zzxc.a graded). Open: e / f divisor.

**ZZXO** -- minus the value-weighted mean bin index over the last 30 bins (window completed with yesterday's tail).
Keys: blen (bin width; n = 30 hard-coded). Terms: zzxo. Model: zzxo.

**ZZXT** -- running mean / sd of today's in-session order sizes, each through an EMA; lvlId != 0: (bid - ask) count of
resting orders larger than mean + sd over lvlId levels; lvlId == 0: (mean - EMA(mean)) over ZZUG 'cd'. Pre-open orders do
not enter the size statistics. Keys: hl, lvlId, ls, ptdata (ZZUG). Terms: zzxt .. zzxt6. Model: zzxt3 (mode 0), zzxt5 and
others (band count). Open: mode 0's first ten minutes.

**ZZXU** -- SuperTrend on (H + L) / 2 with an EMA range band: a = ssqrt(EMA(range) / EMA(price)), b = active band /
EMA(price). Keys: hl (ctor default 300.0), tm (default 3.0), loadCp. Terms: zzxu. Model: zzxu.a, zzxu.b.

**ZZYG** -- touch-queue trend over lag depth L_i: x1 = (bidUp - askUp) / (...), x2 = (askDown - bidDown) / (...), fed
into decayed banks per half-life. Keys: hls, btsList. Terms: zzyg, zzyg2. Model: zzyg.0.a, zzyg.1.a, zzyg2.0.b.

**ZZYJ** -- resting-order age sums (all / below / inside / above the ZZUG band), (bid - ask) imbalance. Keys: hl,
lvlId, ptdata (ZZUG). Terms: zzyj .. zzyj5. Model: not listed (zzyj2 / 4 / 5.a graded). Open: band orientation.

**ZZZL** -- beta-hedged log return vs reference points of the last 3 days (opens / closes / same minute). Keys:
prevDays, blen, forH, hl / lvlIdxList (defaults, unset). Terms: zzzl, zzzl2. Model: zzzl2.c, zzzl2.g, zzzl.f.

**ZZZS** -- R = EMA(p - open) / EMA(day range) and R minus its EMA. Keys: hl, loadCp (nothing carried in practice).
Terms: zzzs. Model: zzzs.a (graded), zzzs.b.

Term count: the specs and engine name 122 terms across these classes; PM_DATA.md (day-end state) also lists CDB / CDC families in
the .jz (engine: `cdc.lp` = last trade price) -- whether they are the remaining 2 of the 124 cfg terms is unread.

## 2b. Keys the engine checks instead of reading

The engine has these values as literals (or has no code for the key). research/engine/cpp/param_check.hpp compares the
key, when the constants file has it, with what is implemented; a disagreement is listed on stderr (the config value is
not printed) and the run stops with status 3 (the C API: ce_err_input, the lines in ce_last_error). An absent key is not
a disagreement. CRUCIBLE_PARAM_CHECK=warn prints and goes on, =off skips the check. Called from engine_ctx::load
(runner.hpp), so the binary and the library both run it.

| term.key | what the engine implements | where | a disagreement is |
|---|---|---|---|
| zzzl*.prevDays | 3 reference days: the length of the lag arrays | families/zzzl.hpp (f_s[3], the 0..2 loops) | any other value |
| zzgh.blen, zzgh2.blen | bin width = session 14220 / slot count 948 (zzgh), 1422 (zzgh2); the slot count is a template argument | families/zzgh.hpp, state.hpp `session` | any other value |
| zzjb.blen, zzjb2.blen | the same: 14220 / 948 (zzjb), 14220 / 1422 (zzjb2) | families/zzjb.hpp | any other value |
| zzeg*.prevDays | the channel input chan.bin covers the previous 3 trading days; the count is the exporter's, the engine only reads the file | research/engine/run_cpp.py prev_channel, lake.py prev_channel (`len(got) == 3`); param_check.hpp `chan_prev_days` | any other value |
| zzlf.high | no upper size bound (only `low`) | families/zzlf.hpp | present and non-zero |
| zzow*.ls, zzxt*.ls | nothing: the key is known to PM's library, absent from its config, role and default unread | families/zzko.hpp, zzxt.hpp | present at all |
| loadCp of zzgh*, zzhx, zzmh, zzxu, zzzs, zzpk, zzvx | yesterday's state is always loaded | families/zzgh.hpp, zzuc.hpp, zzxu_pm.hpp, zzrg.hpp, zzpk_pm.hpp, zzvx_pm.hpp | present and exactly 0 |
| zzhx.hlr, zzhx.factor | report only: both enter output a alone, the engine produces zzhx.d, which uses neither | families/zzuc.hpp | never (one note line under =warn) |

Deliberately not read and not checked (output / housekeeping flags, no factor value depends on them): dump, dumpCp,
useOb, forOut.

### Keys PM's term code may not use

Checked in the term library by the key's bytes and the code references to that address (2026-12-09; a first pass with
`strings` was wrong: it misses a key that follows a printable byte or is the tail of a longer string):
- dir and forH ARE read by name (one code reference each): ZZOW / ZZRI dir, ZZJA / ZZFB / ZZZL forH. Not dead. The engine
  fixes dir per term name (zzow / zzri = "s", zzow2 / zzri2 = "ns") and reads only zzzl.forH; ZZJA's and ZZFB's forH
  are not applied (PARAM_AUDIT_FACTORS.md).
- mlc: present as a string, no code reference found -- probably unused (PM_QUIRKS.md #16), not conclusive: lt has no
  such reference either and is certainly used, so a key can be reached another way.
- m, s (ZZMH): one-letter names cannot be judged this way at all; ZZMH's ctor has to be read.
- zzjx hl: PM_QUIRKS.md #16 (from the class's code).

## 3. Why these are trained

- The model is `sampler.regressors`: one regressor whose output is the w-weighted blend of 3 LightGBM boosters over the
  featFile's 209 columns (LOGIC_CONFIG.md). Each column is `<cfg term>.<output>` (STATUS.md), so the 209 inputs are the
  outputs of the term variants above; LightGBM v3 regression, 2000 trees per file (PM_DATA.md, models).
- Four session sub-models (cfg `eHms`, 4 strings): s1 to 09:40, s2 to 10:00, s3 to 14:30, s4 to 15:00; each is the mean
  of 3 fits (livev1_fit1..3, w 1/3) (STATUS.md; files `lgb/livev1_fit{1,2,3}/model_s{1..4}.txt`, PM_DATA.md). How eHms is
  used in the sampler code is open (LOGIC_CONFIG.md).
- Several terms of one class run the same code and differ only by their keys (time scale `hl` / `blen` / `sthspan`,
  depth `lvlId` / `lvlIdxList`, threshold `lsq` / `jumpval` / `cutoff`, weighting `dir`). PM_DATA.md notes that sibling
  stems share formulas, "so a stem looks like one template with parameter variants". Role (interpretation): LightGBM
  picks among these variants per split, so the configured parameter grid is how PM exposes several horizons / depths /
  thresholds of one signal to the model, and only some variants' outputs are model columns (e.g. zzag2 but not zzag).
- PM feeds LightGBM a float32 matrix (PredictForMat, data_type 0); state stays double (STATUS.md).
