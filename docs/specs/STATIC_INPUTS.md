# Static inputs -- what PM reads at start-up, how each field is made, and whether we can make it ourselves

The engine reproduces PM's intraday computation on PM's OWN static inputs. To run the factors without PM, every input
below has to be produced by us. This file is the checklist: one row per table field, its consumer, its definition as far
as it is known, and how our own rebuild compares with PM's file. Paths, layouts and the day-flow are in docs/PM_DATA.md
and docs/PM_DAILY_PIPELINE.md; per-family bindings in docs/specs/INPUTS.md; the seek rule in docs/specs/TABLES.md.

Status words: **exact** = our rebuild equals PM's cell for cell; **close** = equal up to the stated error; **open** = a
definition exists but does not match yet; **unknown** = no definition yet; **not reproducible** = PM's value depends on
a random sample, only a statistically equivalent table can be built.

Naming: a `sod/` folder named D holds what is known before the open of D, i.e. data up to D-1.

## 0. Who makes the tables

PM's runtime (libCtePolicyBTE.so, src/base/sampler.cpp) only READS the hstats tables. Terms name them by their
`ptdata` / `path` / `fn` keys: samplerS.nc for ZZDS, ZZHL, ZZGW, ZZVC, ZZQI, ZZSQ; samplerSS.nc for ZZUG; samplerR.parquet
for ZZAC, ZZCR; the daily sampler.nc for ZZDS.
- The runtime's one sampler class is the ALPHA sampler (cfg `sampler`: an eHms time grid, ratios, `regressors` = the
  LightGBM models with their feature file, `out`, `publish_alpha`): it writes rows with headers on a time grid.
- Terms have a `dump` flag (false in production: five terms carry the key) and the runtime has dumpCp / dumpCpFile. So a
  term's dump outputs can be recorded by this binary on a time grid -- the plausible origin of a daily sampler.nc: the
  same terms with dump on and a sampler whose grid is the table's. To be verified per table.
- The binary holds no samplerS / samplerSS / samplerR builder and no quantile / median code, and no cfg on 97 lists
  samplers to write. The aggregation over days (the per-bar statistic of samplerS, the one-row daily cube samplerSS, the
  random sample and quantiles of samplerR) is done by a separate job whose code is not on 97.

- One table per day, and the sod tree is links: on the production data tree every `sod/HS300/<FAM>/<D>` is a symbolic
  link to `HS300/<FAM>/<D-1>` (all families, all days; no files under sod). The sod file read on day D is the file made
  after D-1's close; on 97 the copies are byte-identical for the same reason (13 families and ZZUG's samplerSS, md5).
- What the production tree holds under hstats/HS300, 64 trading days per family, no two days' files identical:
  - samplerS.nc only: ZZAL, ZZGW, ZZHL, ZZMS, ZZQI, ZZQO, ZZSQ, ZZTS, ZZVC, ZZWA, ZZXC;
  - ZZDS: the DAILY sampler.nc and samplerS.nc; ZZUG: samplerS.nc and samplerSS.nc;
  - ZZAC, ZZCR: samplerR.parquet;
  - ZZUG2: day folders, all empty.
  So a DAILY sampler.nc exists only for ZZDS. The daily values of every other family are in no file: they come from the
  engine's own terms in dump mode. No ZZ directory exists outside hstats.
- Other daily inputs on the same tree: CEDxr4d/daily (D_SOD.nc, D_EOD.nc, D_idx_EOD.nc, D_EOD_R.nc), index/1min_src
  (D.nc), 1min_src (p1 .. p10), h (the carried state and the prior-day channel).
- Decision: the tables are reproduced by fitting -- daily values from the engine in dump mode, the over-days rule
  inferred from the files -- not by looking for the builder.

How the over-days rule is fitted. Three sources, strongest first:
1. ZZDS, file against file: 64 days of both the daily sampler.nc and samplerS.nc. Per (stock, bar, field): is the
   samplerS cell of day D bit-equal to one daily value of the days up to D (an order statistic: which rank among the last
   N) or to the mean of two (a median of an even count, an interpolated quantile); otherwise least squares on the last K
   daily values, the weights showing a plain mean (equal weights, a sharp cut at N) or an exponential average (geometric
   weights, no cut). This needs no engine and gives the rule's family, N, and whether day D itself is inside.
2. Any family, samplerS against itself over 64 days: a rule with memory leaves a recursion. An exponential average gives
   S[D] = a S[D-1] + (1 - a) x[D] with one a for every cell, so (S[D] - a S[D-1]) / (1 - a) must be a plausible daily
   value (non-negative where the quantity is, a whole number where it is a count); a mean over N days gives
   S[D] - S[D-1] = (x[D] - x[D-N]) / N, so the day-to-day differences of S repeat N days later with the opposite sign.
   This tests whether the other families follow ZZDS's rule without their daily values.
3. The engine's daily values from the lake (dump mode) put through the rule, against samplerS bit for bit: this closes
   both halves, the daily definition and the over-days step.

ZZDS, solved (step 1, file against file, 64 days, bit-exact on every cell of all eight fields ms msr mb vr o h l c):

    samplerS[D] = median over the 22 trading days D-21 .. D of the daily sampler.nc's LAST time row (15:00)

- Day D itself is inside the window: the table made after D's close, read on D+1 through the sod link, already holds D.
- An even count gives the mean of the two middle values (22 days: always, unless a day is missing).
- A stock missing from a day's sampler.nc is skipped: the median of the days present.
- The daily file may carry one earlier time row (a half-hour mark that varies by day); only the 15:00 row is used.
- A stock in samplerS but not in that day's sampler.nc mostly keeps the previous day's samplerS value.
- Refuted on the same data: lag 1 (window D-22 .. D-1) and N = 20 (about half the cells equal), any mean over N days, any
  exponential average (no cell equal).
The daily value itself was fitted against PM's sampler.nc on 97 (2026-12-09): o, h, l, c exact, ms / msr exact to 1e-9,
mb exact on the early rows and close on the 15:00 row, vr close (+-0.1-0.5 %); definitions and status in "ZZDS built from
ticks" at the end of section 1.
The same table feeds the STRATEGY (run_s): its per-stock vr, msr and mb are ZZDS samplerS vr / msr / mb of the table dated
D-1 (vr bit-equal on 11 stocks; msr within the log's time jitter; docs/specs/RUN_S_ALG.md section 10). vr prices the
risk of a position, msr / 2 is the end of the afternoon threshold ramp, 5 x mb is the position cap.
`research/pm_daily/run_s_daily.py --date D` writes that table as the strategy's `daily_csv` (symbol,mb,vr,msr): by
default it builds the 22-day median from the daily sampler.nc files before D, `--check` compares it with PM's table of D
cell by cell. With `--source ticks --ticks <dir>` it takes the daily values from research/pm_daily/zzds_daily.py's csvs
(`<dir>/zzds_<P>.csv`) instead of PM's daily files; mb and vr are then approximate (see below).

The other families, from samplerS alone (step 2, 64 days). A 22-day median leaves a mark without the daily values: on
most days the value entering and the value leaving the window are on the same side of the middle, so a cell is bit-equal
to the day before; and a changed cell often takes a value it had within the last 22 days. Shares of cells unchanged from
D-1 / of changed cells whose value recurs:

| Type | Families and fields | Unchanged / recurring |
|------|---------------------|-----------------------|
| median over days (as ZZDS) | ZZDS all; ZZAL an bn da db; ZZMS q n; ZZQO q; ZZTS q; ZZXC q n | .28-.42 / .07-.28 |
| mean, exponential average or another continuous rule | ZZGW all six; ZZHL n; ZZQI all eight; ZZSQ ab a b; ZZWA aq bq bn an; ZZUG ab cd a c b d; ZZVC ab cd a c b d | 0 / 0 |
| a discrete daily value under a median (to confirm) | ZZUG s m; ZZVC ef e f | .23-.71 / .45-.68 |
| mixed | ZZMS bs bm bl | .02-.04 |

ZZQI, ZZUG, ZZVC and ZZWA change file shape (time rows / fields) on some days. ZZAC and ZZCR are parquet (samplerR), not
covered by this test.

ZZTS q, fitted from the raw trades of 22 days (research/pm_daily/trades_day.py; interior labels 90 % bit-equal):

    daily value of bar (prev label, label] = sum of the notional of the trades whose aggressor is the buyer
    samplerS[D] = median over D-21 .. D of that daily value (mean of the two middle days)

- The bar is on the RECEIVE time of the trade, closed on the right at second resolution (a trade in the label's own second
  belongs to the bar that ends there). On the exchange time 80 % of the cells are equal; flooring the stamp to a second
  12 %.
- Only trades received in 09:30:00-11:30:00 and 13:00:00-14:57:00. The last bar is (14:50, 14:55].
- Sells or all trades do not fit. Going through the engine's scored rows (the dump outputs summed per bar) gives 22 %: a
  row carries about 3 s of trades, so rows smear the bar edges.
- The cells still off are cells where one of the two middle days' bar sums differs slightly (median 0.1 %), most at the
  open and near the close.
- Whose receive stamp: not the cause. xtp's stamps give 91.4 %, feitu's where the lake has them (to mid November, xtp
  after) 91.4 %, datayes's 90.3 %. xtp and feitu put a trade in a different bar on 0.1-0.2 % of cells, datayes and feitu
  on about 1 %; the cells off are 9 %.
- The bar does end at the label: ending it at the arrival of the stock's next snapshot (about 1 s later) leaves 16 % of
  the cells equal.
- What the cells off are: 57 % of them are explained, bit for bit, by the buys our stamp puts in the first few
  milliseconds AFTER an edge (smallest window that explains a cell: 5 / 20 / 50 ms at the 10th / 50th / 90th percentile;
  none needs 200 ms) belonging to the bar before it in PM's table -- always that direction, at both ends of a bar. So
  the builder's receive stamp of a trade is 5-50 ms earlier than the stamp used here. The misses sit in the most active
  stocks (a trade within milliseconds of nearly every edge); 45 of 300 stocks have none. Cells that hit have a buy
  within 5 ms of an edge 0.6 % of the time, cells that miss 9.7 %.
- It is one fixed offset. Binning on the receive stamp LESS 22 ms gives the most cells bit-equal, and the same value on
  two tables built from different windows and different feeds:

  | offset | table 1113 (feitu stamps) | table 1203 (xtp stamps) |
  |---|---|---|
  | 0 ms | .900 | .914 |
  | 10 ms | .921 | .936 |
  | 20 ms | .947 | .958 |
  | 22 ms | .951 | .962 |
  | 25 ms | .948 | .957 |
  | 30 ms | .936 | .943 |
  | 40 ms | .907 | .915 |

  So the builder's clock is 22 ms ahead of the lake's receive stamps (a clock offset, not a feed's latency: feitu and
  xtp give the same number). What is left, 4-5 % of the cells, is the scatter of single trades around the offset: the
  builder's own receive instants, which no data here holds.
The same reading is expected for the other median-type tables (ZZXC q / n, ZZMS q / n, ZZQO q, ZZAL).

So the static side has two halves: (i) the daily sampler.nc of each family, expected to be the engine's own terms in
dump mode; (ii) the over-days step, which has to be inferred from the files unless the builder's code is found.

## 1. Time tables (hstats samplerS / samplerSS, netCDF x(S, D, I, V))

General rule (PM_DATA.md S5): I = 5-minute bars labelled by their end (09:35 .. 11:30, 13:05 .. 15:00); each cell = the
median over the last 22 trading days of a per-(stock, bar) daily value; SSE ticks timed by receive time - 25 ms, SZSE by
exchange time; the opening auction is left out of trade flows; flows come from the trade stream.
Each family has two files: `sampler.nc` (per data day, coarser time rows, the daily values) and `samplerS.nc` (under sod/, what
most terms read). A term may read either: ZZSO reads `vr` from the daily sampler.nc.
Where the files sit (checked 2026-12-10 on 97, ZZAL, every day 1130 .. 1209): the table the replay of D loads,
`hstats/sod/HS300/<F>/<D>/samplerS.nc`, is byte-identical (md5) to `hstats/HS300/<F>/<D-1>/samplerS.nc`, the ROLLED table PM
wrote after D-1. So the dated `samplerS.nc` files under `hstats/HS300/<F>/` are rolled 22-day tables, not per-day raw
values; a test of the median rule needs per-day values from our own builders (zzds_daily.py for ZZDS). By-product: those
dated files give the sod tables for every day they cover (sod of D = dated file of D-1).
To verify for every table: whether the 22-day median also applies to tables with ONE row per day (ZZDS, ZZSQ, the ZZUG
daily cube), and whether prices in them are adjusted for corporate actions across the 22 days.

| table | field | consumer (what it is used as) | definition of the daily value | our rebuild vs PM |
|---|---|---|---|---|
| ZZDS (samplerS) | h, l, c | ZZQF int-jumpval terms (h: threshold = 0.01 / h) | daily: h / l = the snapshot high / low fields at the last snapshot with exchange time <= 14:57:00 (15:00 row); c = the snapshot last price before 15:00:00, closing call included (details: "ZZDS built from ticks"); samplerS = 22-day median (section 0) | daily value exact (h / l 100 % / 99.8 %); samplerS exact |
| ZZDS | o | none found yet | the snapshot's open-price field | daily value exact |
| ZZDS | ms | none found (ZZLF reads vr, not ms) | mean of the half spread (a1 - b1) / 2 over the two-sided snapshots from 09:30:00 to the row | daily value exact to 1e-9 |
| ZZDS | msr | ZZEL a | mean of the half spread over the mid, same snapshots | daily value exact to 1e-9 |
| ZZDS | mb | ZZAL h (divisor of the size difference) | mean of (a1 qty + b1 qty) / 2, same snapshots | daily value exact on early rows, close on the 15:00 row (PM's slightly smaller) |
| ZZDS (the 30-minute sampler.nc of D-1, first row -- not samplerS) | vr | ZZSO (band half-width N s / 10) and ZZLF (ladder rungs mid x (1 +- s k / 10)), s = sqrt(vr / 240) | 240 x the sum of squared log changes of the per-snapshot-step VWAP from 09:25:00 to the row | daily value close (ratio 1.000 +- 0.1-0.5 %) |
| ZZXC | q, n | ZZXC b, d (divisors) | the bar's continuous-session trade volume / amount | close (.97 of cells exact) |
| ZZTS | q | ZZTS (the buy-notional baseline) | the bar's buy-initiated amount by the BS flag | close (.965 exact) |
| ZZQO | q | ZZQO d (divisor) | new-order volume from 09:30 (SZSE net of the order's own aggressive fills, SSE as published) | SZ close; SH open (biased) |
| ZZAL | an, bn | ZZAL d, e (resting-amount baseline per side) | resting amount per side at the last snapshot strictly before the bar end | SZ close (+-0.06 %); SH open |
| ZZAL | da, db | ZZAL f, g (baseline of the log ratio / imbalance of resting size) | -- | unknown |
| ZZMS | q, n | ZZWA k (n), ZZDW | day-cumulative volume / amount, opening auction included | close (+-0.5 %) |
| ZZWA | aq, bq, an, bn | ZZWA a..e (baselines of book size vs traded / free float) | -- | unknown |
| ZZUG | ab, a, b | ZZUC a..c (baseline of the mean resting-order size: both / ask / bid) | by the ZZUC reading: mean size of the orders that came to rest, per side | unknown (definition now known from ZZUC; rebuild not tried) |
| ZZUG | cd, c, d | ZZUC d..f (scale), ZZXT mode 0 (cd) | -- | unknown |
| ZZUG (samplerSS, daily cube) | ab, cd, s, m, a, c, b, d | ZZYJ, ZZXT, ZZLK | -- | unknown |
| ZZGW | qab, qa, qb, nab, na, nb | ZZFQ (volume-at-price baseline and its day-mean scale) | by the ZZFQ reading: sums over price buckets of the EMA buy / sell traded qty, plain and price-weighted | unknown (rebuild not tried) |
| ZZVC | fields read by ZZHI | ZZHI | -- | unknown |
| ZZQI | fields read by ZZPP | ZZPP (lvlId 0 = cbrt of the table value) | -- | unknown |
| ZZHL | n | ZZDW | -- | unknown |
| ZZSQ | ab, a, b (one row) | ZZOP priors h / i / j (mean order age at fill: all / buy / sell) | by the ZZOP reading: the EMA of the order's age at each fill | unknown (rebuild not tried) |

### ZZDS built from ticks (research/pm_daily/zzds_daily.py)

The daily sampler.nc of D (PM's hstats/HS300/ZZDS/<D>/sampler.nc) has a 15:00:00 row and on most days one earlier row whose
label rotates (10:00 .. 14:30). Fitted on 97 against PM's file (2026-12-09), per stock and row label L; "time" is the
snapshot's exchange time, "last" means last in receive order. On a row labelled 11:30 every cut below is "time <
13:00:00" (before the afternoon session, the lunch snapshots included).

| field | definition | status |
|---|---|---|
| o | the snapshot's open-price field (any snapshot of the day) | exact (100 %) |
| h, l | the highest / lowest-price field of the last snapshot with time <= cut; cut = L on an early row, 14:57:00 on the 15:00 row | exact (100 % / 99.8 %) |
| c | the last-price field of the last snapshot with time STRICTLY < L (15:00 row: < 15:00:00, closing call included) | exact |
| ms | mean of (a1 - b1) / 2 over the snapshots with 09:30:00 <= time < L and a1 > 0 AND b1 > 0; lunch snapshots included, unweighted, no de-duplication | exact to 1e-9 on 5 of 6 rows tested; on the 11:30 row the "< 13:00:00" set is a guess |
| msr | mean of (a1 - b1) / 2 / mid, mid = (a1 + b1) / 2, same snapshots | as ms |
| mb | mean of (a1 qty + b1 qty) / 2, same snapshots | exact on early rows; 15:00 row approximate (PM's slightly smaller; the 14:57-15:00 closing call is involved, rule unknown) |
| vr | 240 x sum over consecutive snapshots of ln(VWAP_t / VWAP_t-1)^2, VWAP_t = (amount_t - amount_t-1) / (volume_t - volume_t-1) of the cumulative fields, the previous VWAP carried when the volume does not change; snapshots from 09:25:00 (the opening auction's step included) to time < L | approximate: ratio to PM 1.000 +- 0.1-0.5 %, not bit-exact |

Units: prices in yuan, quantities in shares, amounts in yuan. From the lake (research/engine/lake.py): the snapshot
partitions tick/XSHG/sse_ua3202_stock and tick/XSHE/szse_300111_stock hold the exchange's fixed-point int64 -- SH price
and qty x1e3, totalValue x1e5; SZ price x1e6, qty x1e2, totalValue x1e4; INT64_MIN = absent; timeNs = exchange time as
UTC epoch ns, localNs = receive time. `--ring` reads PM's MD ring file instead (doubles, exchange_time hhmmssmmm).

The script writes one line per (stock, row) with an `approx` column (15:00 row: mb;vr; 11:30 row: ms;msr;mb;vr; other rows:
vr), and `--compare <PM sampler.nc>` prints, per row and field, the stocks joined, the share bit-equal, within 1e-9 / 1e-6
relative and the median ratio. Its own choices where the definition is silent: a step whose volume falls or whose amount
does not rise carries the previous VWAP; vr is NaN with no VWAP before the cut. `zzds_daily_check.py` is the synthetic
self-test of every cut. run_s_daily.py `--source ticks` builds the strategy's 22-day table from these csvs.

## 2. Order-size quantile tables (hstats samplerR, parquet)

| table | fields | consumer | definition | our rebuild vs PM |
|---|---|---|---|---|
| ZZAC | {as, bs} x {q5 .. q98}, 48 five-minute rows per stock | ZZSO, ZZOE (the "large order" bound), ZZLF (size bound) | quantiles of submitted order sizes in shares, from a random sample of about 40 orders per bin | not reproducible |
| ZZCR | {as, ps, ab, pb} x {q50, q90, q95, q98}, one row per stock | ZZWF (threshold on a taker order's cumulative fill: ab buy / as sell) | quantiles from a random sample of about 100 orders; a / p = active / passive, s / b = sell / buy | not reproducible |
| ZZQO | its own quantile columns | ZZQO | as above | not reproducible |

For these three an own table with the same definition gives the same factor in distribution, not PM's numbers. What to
settle before building one: the population sampled (all submitted orders, or only resting / only taker ones per
column), the sample size, and for ZZCR whether the size is the order's own qty or its cumulative filled qty (ZZWF
compares it with a cumulative fill).

## 3. Minute bars (1min_src)

| file | fields | consumer | our rebuild vs PM |
|---|---|---|---|
| 1min_src/<D>.nc and p1..p10 | volumeTotal, dollarVolumeTotal, tradesTotal, lastTradePrice, askPrice, askSize, bidPrice, bidSize, close, midPriceLastValid | ZZZL (midPriceLastValid lags), ZZJA (dollarVolumeTotal of prior days) | exact, every field (rules in PM_DATA.md S3) |
| index/1min_src p1..p3 | cumVol, cumTo, lastTradePrice | ZZZL | exact |

## 4. Daily reference data (CEDxr4d)

| file | fields | consumer | source | our rebuild |
|---|---|---|---|---|
| CEDxr4d/sod/barra/<D>_exp.nc | STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD | ZZPE a..e | Barra style exposures | vendor data, not rebuilt |
| CEDxr4d/sod/barra/<D>_stats.nc | SRisk, PBeta | ZZEL b, ZZZL (beta hedge) | Barra | vendor data, not rebuilt |
| CEDxr4d/daily/<D>_SOD.nc (+ p1..p3) | ret_adj, freeshare | ZZZL, ZZWA (free float) | daily reference (CED) | not rebuilt; the adjustment rule of ret_adj to verify |
| CEDxr4d/daily/p1..p3/<D>_EOD.nc | open, close of D-1..D-3 | ZZZL | daily bars | not rebuilt |
| CEDxr4d/index/daily_eod/p1..p3 | index open / close | ZZZL | daily index bars | not rebuilt |

## 5. Carried state (.jz) and prior-day channel

| input | content | consumer | how it is made | our rebuild |
|---|---|---|---|---|
| h/HS300/sod/p1_intrading_dcp/<D>.jz | about 7500 keys per stock: EMAs (sum / wgt / t), day highs / lows, profiles, scalars of the families with state | every family with carried state | the end-of-day state of D-1 written by an evening batch job that runs the same factor code seeded with the previous file, with 14 day-level keys cleared at its start (INPUTS.md) | the engine's own end-of-day dump; graded key by key against PM's (SCOREBOARD.md, state grade) |
| chan.bin (ours) | previous days' snapshot high / low | ZZEG, ZZEG2 (channel start) | from the lake's merged snapshot layer | ours by construction |

## 6. Order of work

1. ZZDS: the over-days step is solved (section 0) and the daily values are built from ticks (section 1, "ZZDS built from
   ticks"). Left: mb on the 15:00 row (the closing call), vr (not bit-exact), the 11:30 row's mean set.
2. The tables whose definition the intraday decode has already given: ZZUG (ZZUC), ZZGW (ZZFQ), ZZSQ (ZZOP), ZZTS,
   ZZXC, ZZMS, ZZAL an / bn. Build each daily value with the engine itself (the family's own state at each bar end),
   take the 22-day median, compare with PM's file.
3. The unknown ones: ZZWA, ZZAL da / db, ZZUG cd / c / d and the daily cube, ZZVC, ZZQI, ZZHL.
4. The sampled tables (ZZAC, ZZCR, ZZQO): settle population and sample size, then build an own table and measure how far
   the dependent factors move.
5. The SSE side of ZZQO q and ZZAL an / bn.
