# Static inputs -- what PM reads at start-up, how each field is made, and whether we can make it ourselves

The engine reproduces PM's intraday computation on PM's OWN static inputs. To run the factors without PM, every input
below has to be produced by us. This file is the checklist: one row per table field, its consumer, its definition as far
as it is known, and how our own rebuild compares with PM's file. Paths, layouts and the day-flow are in docs/PM_DATA.md
and docs/PM_DAILY_PIPELINE.md; per-family bindings in docs/specs/INPUTS.md; the seek rule in docs/specs/TABLES.md; the
engine's reads next to PM's in docs/specs/STARTUP_READS.md.

Status words: **exact** = our rebuild equals PM's cell for cell; **close** = equal up to the stated error; **open** = a
definition exists but does not match yet, or a check is pending; **unknown** = no definition yet.

Naming: a `sod/` folder named D holds what is known before the open of D, i.e. data up to D-1.

## 0. Who makes the tables

In production PM's runtime (libCtePolicyBTE.so, src/base/sampler.cpp) only READS the hstats tables. Terms name them by
their `ptdata` / `path` / `fn` keys: samplerS.nc for ZZDS, ZZHL, ZZGW, ZZVC, ZZQI, ZZSQ; samplerSS.nc for ZZUG;
samplerR.parquet for ZZAC, ZZCR; the daily sampler.nc for ZZDS.

What the factor library itself can write (static read, plus the runtime checks of 2026-12-10 marked "probed"):
- The sampler class (cfg `sampler`: eHms time grid, `regressors`, `out`, `publish_alpha`) is the alpha sampler: it writes
  rows with headers on a time grid.
- It also holds a per-time-bin RANDOM ROW SAMPLER: cfg `sampler.ratios` (vector<double>, one per eHms entry; absent in
  production, so the sampler object is not built) drives mt19937_64 engines built through a seed_seq. The engines are
  built by 0xb1a90..0xb21f9, called from the sampler ctor at 0x153f0b. The seed is stoi of a global day string (written
  in 0x146e10..0x14d9be; no clock or environment read feeds it).
- Probed (1204 replay, ratios set): the ctor runs and stoi returns 20261204, the replay's cfg date. So the sample is a
  function of the day and the code; the remaining unknown for samplerR is the over-days step, not the randomness.
- Probed: ratios alone runs normally. With `dump` on, the dumping terms' ctors open the D-dated samplerR inputs of ZZAC
  and ZZCR (ZZQO's order-size / trade-size tables); a missing file throws in the ctor and the policy thread dies (the
  run hangs with no output). Stage the production sod link before a dump run.
- Each term has a dump path: the byte at term+0x88 (cfg `dump`, false in production) and vtable slot +0x48. Dump column
  names are "<name>.<field>" ('{}.{}'); that formatter is in the ctors of ZZAL, ZZQO, ZZWA, ZZXC (ZZTS has the key, no
  formatter in its ctor). Their fields match their tables (ZZAL da / db, ZZWA a..k, ZZQO / ZZXC q n a..d).
- The registered term types not in the production model (ZZAC, ZZGW, ZZHL, ZZQI, ZZSQ, ZZUG, ZZVC, ZZDS, ZZMS, ZZVB,
  CFH) are table READERS (their ctor strings are the table column names), not producers. Who writes the raw values of
  ZZGW / ZZMS / ZZSQ / ZZUG / ZZAC is open (a base-class dump, the ZZHL / ZZQI / ZZVC / ZZDS ctors not yet pinned, or a
  job outside this binary).
- Not found in the binary: the over-days step (the 22-day median of samplerS, the one-row daily cube samplerSS, the
  quantiles of samplerR). No cfg on 97 lists samplers to write. That step is fitted from the files (below).
- The producer is not in PM's runtime at all (97 /work/exec, 2026-12-11): only libCtePolicyBTE.so imports netCDF, and
  only the C++ read API (NcFile ctor, NcVar::getVar / getDims, NcGroup::getVar, NcDim::getSize); no nc_create /
  nc_def_var / nc_put_var / putVar / addVar anywhere. Its only `.nc` strings are CEDxr4d input templates; no "hstats",
  "samplerS", "median". A dump-mode run (all six zzqo.a..f -> zzqo.q, 1204) writes zzqo.q to no file: the column only
  reaches the model inputs. The hstats tables come from another program (likely on 2.23 / 224).

The production data tree (hstats/HS300, 64 trading days per family, no two days' files identical):
- Every `sod/HS300/<FAM>/<D>` is a symbolic link to `HS300/<FAM>/<D-1>` (all families, all days). The sod file read on
  day D is the file made after D-1's close; on 97 the copies are byte-identical (13 families and ZZUG's samplerSS, md5).
- samplerS.nc only: ZZAL, ZZGW, ZZHL, ZZMS, ZZQI, ZZQO, ZZSQ, ZZTS, ZZVC, ZZWA, ZZXC. ZZDS: the DAILY sampler.nc and
  samplerS.nc. ZZUG: samplerS.nc and samplerSS.nc. ZZAC, ZZCR: samplerR.parquet. ZZUG2: day folders, all empty.
- So a DAILY sampler.nc exists only for ZZDS; the daily values of every other family are in no file. The dated
  `samplerS.nc` files are ROLLED 22-day tables, not per-day raw values.
- Other daily inputs on the same tree: CEDxr4d/daily (D_SOD.nc, D_EOD.nc, D_idx_EOD.nc, D_EOD_R.nc), index/1min_src
  (D.nc), 1min_src (p1 .. p10), h (the carried state and the prior-day channel).

Decision: the tables are reproduced by fitting -- daily values from our own builders (or the engine's terms in dump
mode), the over-days rule inferred from the files.

### The over-days rule

ZZDS, solved file against file (64 days of both the daily sampler.nc and samplerS.nc; bit-exact on every cell of all
eight fields ms msr mb vr o h l c):

    samplerS[D] = median over the 22 trading days D-21 .. D of the daily sampler.nc's LAST time row (15:00)

- Day D itself is inside the window: the table made after D's close, read on D+1 through the sod link, already holds D.
- An even count gives the mean of the two middle values. A stock missing from a day's sampler.nc is skipped (median of
  the days present). A stock in samplerS but not in that day's sampler.nc mostly keeps the previous day's samplerS value.
- The daily file may carry one earlier time row (a half-hour mark that varies by day); only the 15:00 row is used.
- A lagged window (D-22 .. D-1), N = 20, any mean and any exponential average do not fit.

The other families, from samplerS alone over 64 days. A 22-day median leaves a mark without the daily values: a cell is
often bit-equal to the day before, and a changed cell often takes a value it had within the last 22 days. Shares of
cells unchanged from D-1 / of changed cells whose value recurs:

| Type | Families and fields | Unchanged / recurring |
|------|---------------------|-----------------------|
| median over days (as ZZDS) | ZZDS all; ZZAL an bn da db; ZZMS q n; ZZQO q; ZZTS q; ZZXC q n | .28-.42 / .07-.28 |
| mean, exponential average or another continuous rule | ZZGW all six; ZZHL n; ZZQI all eight; ZZSQ ab a b; ZZWA aq bq bn an; ZZUG ab cd a c b d; ZZVC ab cd a c b d | 0 / 0 |
| a discrete daily value under a median (to confirm) | ZZUG s m; ZZVC ef e f | .23-.71 / .45-.68 |
| mixed | ZZMS bs bm bl | .02-.04 |

ZZQI, ZZUG, ZZVC and ZZWA change file shape (time rows / fields) on some days.
Recount on 97 prodmix (66 days 0429..1208, 2026-12-11): unchanged-from-D-1 share ~.33-.40 for ZZQO q, ZZXC q n,
ZZTS q, ZZAL an bn da db, ZZMS q n (median type; ZZAL da / db included); .0014 for every "continuous" field. The only
common jump is 0901-0904 (all cells of the median tables move on 4 days: a window restart after the summer gap).
ZZUG samplerSS (one row per stock) is day D's OWN daily value (ab cd a c b d never equal D-1 and never recur; s / m
behave like medians). ZZUG samplerS's day-mean follows it: delta samplerS vs (SS[D] - prev) has slope .63-.72 (corr .8),
so samplerS is mostly day D with a short memory (an EMA over days with weight ~1/3, to pin), not a 22-day median.
Pinned on 66 days (U1-U3): there is NO over-days step for ZZUG. Back-solving an EMA weight a from consecutive tables puts
the optimum at the edge (a .94-.96, as good as a = 1), the same on every calendar gap. samplerS[D] is day D's own
per-minute profile and samplerSS[D] a whole-day summary of the same day (mean of S's rows / SS = 1.03-1.06). The first
file day (0429) is a different, fresh state.
To verify for every table: whether prices are adjusted for corporate actions across the 22 days.

### ZZDS feeds the strategy too

run_s's per-stock vr, msr and mb are ZZDS samplerS vr / msr / mb of the table dated D-1 (vr bit-equal on 11 stocks; msr
within the log's time jitter; docs/specs/RUN_S_ALG.md section 10). vr prices the risk of a position, msr / 2 is the end
of the afternoon threshold ramp, 5 x mb is the position cap.
`research/pm_daily/run_s_daily.py --date D` writes that table as the strategy's `daily_csv` (symbol,mb,vr,msr): by
default the 22-day median of the daily sampler.nc files before D; `--check` compares it with PM's table of D cell by
cell; `--source ticks --ticks <dir>` takes the daily values from zzds_daily.py's csvs (`<dir>/zzds_<P>.csv`) instead of
PM's daily files (mb and vr are then approximate, section 1).

### ZZTS q, fitted from raw trades (research/pm_daily/trades_day.py)

    daily value of bar (prev label, label] = sum of the notional of the trades whose aggressor is the buyer
    samplerS[D] = median over D-21 .. D of that daily value (mean of the two middle days)

- The bar is on the RECEIVE time of the trade, closed on the right at second resolution. Only trades received in
  09:30:00-11:30:00 and 13:00:00-14:57:00; the last bar is (14:50, 14:55].
- Exchange time, sells, all trades, the engine's scored rows summed per bar, or a bar ending at the stock's next
  snapshot all fit worse.
- The builder's clock is 22 ms ahead of the lake's receive stamps: binning on the receive stamp LESS 22 ms gives the most
  cells bit-equal, .951 (table 1113, feitu stamps) and .962 (table 1203, xtp stamps); 0 ms gives .900 / .914. One fixed
  offset, the same on both feeds, so a clock offset and not a feed latency. The 4-5 % left is the scatter of single
  trades around the offset (the builder's own receive instants, which no data here holds).
The same reading is expected for the other median-type tables (ZZXC q / n, ZZMS q / n, ZZQO q, ZZAL).

## 1. Time tables (hstats samplerS / samplerSS, netCDF x(S, D, I, V))

Our builders (2026-12-13, the 9-index union, 0901-1209, research/pm_daily/hstats_{snap,trade,dump}_daily.py + zzds_daily /
zzsq_daily, then build_hstats.py), checked against PM's HS300 tables on 1201-1204: ZZXC q / n exact .94 / .93 (1e-3 .97);
ZZTS q exact .91-.93; ZZMS q / n ratio .993 / 1.0003 / 1.011, spearman 1.0000; ZZAL an / bn ratio .995 / 1.000 / 1.002;
ZZSQ ratio p50 .977-.982, spearman .992-.998; ZZDS o / h / l / c / ms exact, vr ratio .9996; ZZHL n 1.14-1.19x high with a
time-of-day trend (PM has SZ values: not the snapshot field), parked. Engine-dump families (ZZQO / ZZQI / ZZUG / ZZVC /
ZZGW) come from four matrix-only dump runs per day (r1 QO+UC+HI+FQ+IE=4, r2 IE=5, r3 IE=6 Q=10, r4 IE=6).

Over-days rule fit on feitu chain A (2026-12-14, 0901-0930, our cold day values vs PM HS300/<FAM>/<D>; dir D includes
data day D): mean3 ending at D wins on every field of ZZQI (spearman .998-.999, ratio p50 1.000), ZZUG and ZZUGSS
(.992-.998; ZZUGSS was "day", now mean3), ZZGW (~.99). ZZUG (~.96-.99) and ZZGW (~.92) keep a level bias, so the open
part is the day value's definition, not the rule. ZZVC e / ef / f and ZZQO q improve with the median window (med3 < med5
< med7); at data days 1008-1012 med21 / 22 / 23 give the same ZZVC e exact ~.44 (ratio 1.000), so N is not pinned past
"about 22". ZZHL from the engine's whole-bid-side count (zzdw, CRUCIBLE_ZZDW_DUMP): 0901 ratio p50 1.087, spearman .966.
PM's ZZVC cd / c / d are finite (median ~4,500 vs ab ~1,250); candidates zzhi2.g-i (sd) / j-l (IQR) in the fit.

ZZQO q from the lake (2026-12-14, research/pm_daily/hstats_order_daily.py, defaults): each order's resting remainder (SH
add qty; SZ orderQty - its aggressor fills) binned by its own time (SH receive - 25 ms, SZ exchange), med22, PM's 300
sids, full window 0901-1012: exact .26-.27, rel 1e-3 .46-.47, ratio p05 / p50 / p95 1.000 / 1.001 / 1.021, spearman
.997-.998 on 1008 / 1009 / 1012 (the engine-row dump sum: exact .027, spearman .969). SZ market orders, the 25 ms shift
and the call period change nothing measurable. The worst 1 % is three SH stocks (601059, 601238, 601995), every label,
~2-3 % low: suspension days (601059 14 of 24, 601238 10, 601995 6) that the builder wrote as 0 and the median
counted; PM leaves them out. Fixed: a sid with no records that day gets no rows. ZZQO's day value comes from this builder,
not from the r1 dump.

ZZQO SH residual (2026-12-14, parked): ours / PM p50 is +0.35 % on SH cells before the SSE switch and +0.95 % after
(ramp 0922 -> 1105 = med22 filling); SZ 1.000. Every label is high, most at the open / 13:05 / last half hour, most on
busy small-ticket names (spearman -.7 vs mean add size). Ruled out on the lake: add-before-trade sequencing (adds always
follow their own aggressor fills), repeated adds, odd lots, STAR, fleeting orders (the SZ control has more of them),
price position, and any source missing records (datayes / xtp / feitu all carry every add on 0917 and 1110). A lossy
producer feed is also unlikely: it would drop SH trades too, and ZZXC / ZZTS from the same lake are exact .9+ after the
switch. Builder and engine agree on SH day totals; on SZ the builder (every resting remainder) matches PM's table and the
engine (no market / pending remainders) is 0.7 % lower.

Suspension fingerprint (2026-12-14, PM files only, 601238 suspended 0914-0928, 601059 from 0915): every field of ZZVC
(all nine), ZZQI, ZZUG, ZZGW, ZZHL and ZZSQ goes full -> 2/3 -> 1/3 -> 0 over the first three suspended days and climbs
back the same way: a 3-day mean ending at D that counts a suspended day as 0 (build_hstats --mean-absent zero). ZZQO,
ZZXC, ZZTS, ZZMS, ZZAL, ZZDS and ZZWA persist and drift: a median over 22 market days that skips suspended days (ZZQO
601059 on 1008 then matches like any other stock, ratio p50 1.002). ZZVC was med22 in build_hstats until this; its
"exact .5" on e / ef / f under med21-23 came from lot-size values most windows reproduce, and the thirds in its table
(333.3, 666.7) are the 3-day mean itself.

ZZUG's producer counts resting sizes ALL DAY (2026-12-14, CRUCIBLE_AOS_GATE=day on the zzuc dump, 0917-0930 mean3 vs
PM dir D): SH r50 1.0000 on every field, spearman .999, flat over the day and over volume quintiles (the default
local 09:30-11:30 / 13:00-14:57 gate gave .975-.994 with a ramp from the open). SZ stays .95-.98 low with spearman
.997: a second, SZ-only cause. Reading the label on the local clock or 3 s later changes nothing (ZZVC, ZZUG).
The SZ cause is the size counted (2026-12-14, 0917-0930): CRUCIBLE_AOS_SIZE=all (every order's full size, fully crossed
orders included) gives SZ r50 1.0000 on all six fields, spearman 1.0000 on c / cd / d (.991 / .996 / .966 on a / b / ab:
rank noise, not level), SH unchanged. rem is low (.95-.98), qty without the crossed orders high (1.04-1.06), lvl1 and
multi each miss a field. ZZGW's producer decays with zzfq.hl = 300 s (the term's own cfg hl stays for the model columns):
hl 180 / 240 / 270 / 300 / 360 give r50 .92 / .97 / .99 / 1.005 / 1.05; at 300 SZ is 1.000 and the time profile is flat
to +-0.7 % after 09:51 (09:31 +3.5 %: little decay history). blen is 60 (120 gives 1.67). SH keeps +1.6-1.9 %, the size
and sign of the parked ZZQO SH excess. Final grade (mean3 of the hl-300 dump, 0915-0930): SZ r50 1.0002-1.0004 and
spearman .9996-.9997 on all six fields; SH 1.016-1.019 / .990-.993. The SH excess is NOT the ZZQO one stock by stock:
per-sid spearman of the two ratios is .10 before 0921 and .05 from it, and ZZGW SH steps up after 0921 (1.009 -> 1.016)
while ZZQO SH stays at 1.006-1.007. Two SH residuals, both parked.

General rule (PM_DATA.md section 5): I = 5-minute bars labelled by their end (09:35 .. 11:30, 13:05 .. 15:00); each cell =
the median over the last 22 trading days of a per-(stock, bar) daily value; SSE ticks timed by receive time - 25 ms, SZSE
by exchange time; the opening auction is left out of trade flows; flows come from the trade stream.
A family may have two files: `sampler.nc` (per data day, coarser time rows, the daily values; ZZDS only) and
`samplerS.nc` (under sod/, what most terms read). A term may read either: ZZSO reads `vr` from the daily sampler.nc.
The table the replay of D loads, `hstats/sod/HS300/<F>/<D>/samplerS.nc`, is byte-identical to
`hstats/HS300/<F>/<D-1>/samplerS.nc`; the dated files therefore give the sod tables for every day they cover.

| table | field | consumer (what it is used as) | definition of the daily value | our rebuild vs PM |
|---|---|---|---|---|
| ZZDS (samplerS) | h, l, c | ZZQF int-jumpval terms (h: threshold = 0.01 / h) | see "ZZDS built from ticks"; samplerS = 22-day median | daily value exact (h / l 100 % / 99.8 %); samplerS exact |
| ZZDS | o | none found yet | the snapshot's open-price field | daily value exact |
| ZZDS | ms | none found (ZZLF reads vr, not ms) | mean of the half spread (a1 - b1) / 2 over the two-sided snapshots from 09:30:00 to the row | daily value exact to 1e-9 |
| ZZDS | msr | ZZEL a | mean of the half spread over the mid, same snapshots | daily value exact to 1e-9 |
| ZZDS | mb | ZZAL h (divisor of the size difference) | mean of (a1 qty + b1 qty) / 2, same snapshots; the 15:00 row includes the 15:00:00 closing snapshot (09:30 <= exchange time <= 15:00), duplicate snapshots dropped | 15:00 row, 10 days x 300: exact .450, rel 1e-3 .984, ratio 1.00000 (14:57 cuts are wrong) |
| ZZDS (the 30-minute sampler.nc of D-1, first row -- not samplerS) | vr | ZZSO (band half-width N s / 10) and ZZLF (ladder rungs mid x (1 +- s k / 10)), s = sqrt(vr / 240) | 240 x the SUM of squared log changes of the per-snapshot-step VWAP (snapshot cumulative amount / volume, not trades) from 09:25:00 to before the row | median ratio 1.0000, 44-57 % of stocks within 1e-3, none exact (1202-1204). Window / clock / dedup / grid / rounding / centering variants and trade VWAPs all tie or lose. The big gaps are sporadic stock-day SPIKES in PM's own value (PM / ours 1.17 .. 10.5, always PM higher, mostly STAR, several names on 1118 / 1119) while our streams are clean and the same stocks match at 1.00 on other days: glitches in PM's live feed, not reproducible. PARKED |
| ZZXC | q, n | ZZXC b, d (divisors) | the bar's continuous-session trade volume / amount, bars (prev, L] on receive time minus an exchange offset, SH 24 ms / SZ 31 ms; 22-day median | lunch rule: morning trades received <= 60 s after 11:30 go to the 11:30 bar | 22 days to 1203, both exchanges: q .969, n .970 exact (rel 1e-9; per exchange q .973 / .955, n .975 / .955 before the lunch rule); the 11:30 cell .87-.93 -> .98-1.00; the rest are single cells smaller than the trade flow within +-100 ms of the edge |
| ZZTS | q | ZZTS (the buy-notional baseline) | the bar's buy-initiated amount by the BS flag (section 0), same binning as ZZXC with SH 26 ms / SZ 31 ms and the lunch rule | .952 exact (22 days to 1203; .963 / .933 SH / SZ before the lunch rule) |
| ZZQO | q | ZZQO d (divisor) | per END-labelled 5-minute bar, the total qty that new orders leave RESTING after their cross, both sides (= the engine's zzqo dump value, CRUCIBLE_ZZQO_DUMP, summed over the bar's rows, half-open: a row at hh:m5:00 closes the bar before it); 22-day median (mean, trimmed means, other percentiles and shifted windows all worse) | 1204 vs sod 1207: SZ ratio p05/p50/p95 .991 / 1.000 / 1.009, exact .046; SH +1 % (1.010), a stable per-stock factor (corr .99 across days): the qty traded on the add order's own orderNo within ~50 ms of exchange time after it (per-stock slope 1.00, R2 .75), which PM's table does not count as rested, though PM's runtime does (dump exact vs ours). Subtracting it recentres SH (w 80 ms: p50 1.000) but the exact share stays ~.01 and the spread +-1.5-2 %; SZ gets worse with any w. So it is a per-stock proxy, not the per-event rule: the producer sees a slightly different event stream. PARKED at rule known, +-1 % per cell (SSE stamps are 10 ms-quantised); the 09:30 cell (call period) not built |
| ZZAL | an, bn | ZZAL d, e (resting-amount baseline per side) | total resting amount per side (snapshot totalOfferQty x wavgOfferPx, bid alike) at the last snapshot strictly before the bar end; 22-day median | sod 1203: spearman .9999, ratio .994 / 1.000 / 1.000 (ask), .997 / 1 / 1 (bid), both exchanges; exact 0 (precision / median-variant detail open) |
| ZZAL | da, db | ZZAL f, g (baseline of the log ratio / imbalance of resting size) | small, mostly negative values (~ -1e-6 .. -1e-7 of the amounts); log ratio / imbalance of resting size do not fit (spearman <= .31) | unknown |
| ZZMS | q, n | ZZWA k (n), ZZDW | day-cumulative volume / amount, opening auction included | 22 days to 1203: exact 0, ratio p05 / p50 / p95 .889 / .989 / 1.002 (SH = SZ); trade-stream sums are 1.1 % short; the SNAPSHOT's cumulative volume / amount at the last snapshot <= L fits (ratio .992 / 1.0001 / 1.010, rel 1e-3 .35, exact 0; SH volume x1e-3, SZ x1e-2); the 09:30 cell is the DAY MEAN of the cumulative curve (22-day median of each day's mean over the 241 labels: q ratio .970 / 1.002 / 1.039, n .965 / 1.000 / 1.040), not the open; 09:31 still ~10 % short |
| ZZWA | aq, bq, an, bn | ZZWA a..e (baselines of book size vs traded / free float) | candidates ask_q / Q, bid_q / Q, ask_q / (fs - Q), bid_q / (fs - Q) (CRUCIBLE_ZZWA_DUMP) | PARKED: no book / volume / free-float ratio at the label passes spearman .65 (best ask_q / cumulative volume); fs is in shares (no unit bug); probably a flow or over-days quantity. 2026-12-14: PM's table holds ONE value per label for all 300 sids (0901 / 0915 / 0930, range 0 across sids), so it is a market-wide normaliser, not per stock; the intraday shape matches our cross-sid aggregates (corr .996-.9999), the level does not. Rule: the equal-weight mean over the HS300 (PM's S list) of the per-stock ratio, broadcast (wins every field on 0915 and 0930, per-label pearson .98-.9997); no single stock fits (best max |log ratio| .04-.15, no repeat between days) and no other universe / weighting comes close. Level still +-2-7 % and moves day to day (aq / bq too, which do not use fs): order of median and mean, zero ratios and trimming under test |
| ZZUG samplerS | ab a b cd c d | ZZUC | the 3-day mean of the day's zzuc dump a..f per label (spearman .995-.999, level .94-.98, better than day-only) | not exact |
| ZZUG | ab, a, b | ZZUC a..c (baseline of the mean resting-order size: both / ask / bid) | day-so-far mean size of the orders that came to rest (remainder after the cross), both / asks / bids; samplerSS = the day's final value | CRUCIBLE_ZZUC_DUMP vs samplerSS (1203 / 1204): spearman .99-.996, ratio p50 .96-.99 (ours low), p05..p95 +-15-20 %. Full order qty of the rested orders fits best (ratio 1.016, spread .88-1.16); the 50 ms rule, auctions, age / lot / size filters and time weighting do not close the spread; SS m = p90 of rested order size (spearman .994, ratio 1.00), SS s = p50 (median) of the full order size (.981, ratio 1.00) |
| ZZUG | cd, c, d | ZZUC d..f (scale), ZZXT mode 0 (cd) | the sd of the same sizes (candidate) | spearman .97-.98, ratio .93-.96 |
| ZZUG (samplerSS, daily cube) | ab, cd, s, m, a, c, b, d | ZZYJ, ZZXT, ZZLK | -- | unknown |
| ZZGW | qab, qa, qb, nab, na, nb | ZZFQ (volume-at-price baseline and its day-mean scale) | ZZFQ's V: sums over price buckets of the EMA buy / sell traded qty, plain and price-weighted (CRUCIBLE_ZZFQ_DUMP) | 1204 vs the same-day table: ratio p50 1.02-1.06, spearman .94, but p05..p95 .45..1.9; blen as configured (x0.5 / x2 scale the level); hl x1-2 best but no hl removes the +-2x scatter. Over days a SHORT window fits best: mean of 3 days spearman .984 (nab) / .971 (qab), an EMA with hl 1 day close behind; 22 days and day-only worse; the level still 6-10 % low (qa / na 2x off: field mapping open), no exact; alpha damage .00066 -> .00011 with mean3 |
| ZZVC | cd c d | ZZHI g..l (scales) | tracks the mean resting size at ~0.3x (spearman .89-.93): a within-book dispersion, not a time sd | unknown |
| ZZVC | ab a b / ef e f | ZZHI | mean / median remaining size of the orders in the first zzhi2.lvlId levels (both / asks / bids) at the minute label (CRUCIBLE_ZZHI_DUMP, term zzhi2; the other depth is far off) | 1204 / 1203 one day vs the same-day table: medians exact .28-.50, ratio 1.000; means ratio .97-1.05, spearman .93-.97; OVER DAYS: median over N = 21-23 days (exact .51-.54 / .43-.46 / .50-.52 for ef / e / f vs .46 / .28 / .44 day-only; mean22 .02-.07). Misses are one lot step (ratio .667 / 1.25). Table values: integer .72, x/3 .28-.35, no halves. Lower / upper / avg-of-two / mean-of-middle-3 all give .50-.54 at every N 20..24, so the per-DAY value is the cap (off by one lot in half the cells), and the thirds come from a mean of 3 inside the day value. Day-value variants tried on 1204 (lot floor / round / ceil, last-3-rows mean, median or mean of the three sides, depth +-1) stay at .44-.47 exact; means a / b / c not exact (ratio .93) |
| ZZVC | cd c d | ZZHI | sd (ddof 0) of the remaining size over ALL resting orders of the side (both / asks / bids), as-of at the minute label; zzhi divides (mean - ab) by its day mean, so numerator (first lvlId levels) and denominator (whole side) use different sets. CRUCIBLE_ZZHI_DUMP=1 zzhi2.g-i | 0930 one day (DataYes, host 22) vs the same-day table, 70k cells: r50 1.003 / .979 / 1.031, spearman .971 / .967 / .959, flat across n bins, labels and SH/SZ; PM > ours in .45-.55 of cells. Rejected: lvlId-level sd (thin books .46-.61), 2 x lvlId (.81-.98, n-dependent), qty-weighted (3-4x), ddof 1 (implied n ~2), sd over the day labels (.02-.10), IQR (.18-.22). Residual d +3-5% SH midday, c -2%: book-state candidates |
| ZZQI | ab cd s m a c b d | ZZPP (ab a b / cd c d), ZZIE (s / m = age thresholds, seconds) | OVER DAYS: ab / cd = the 3-day mean of the day's zzie.a / zzie.c output (spearman 1.0000, ratio .998 / 1.000 / 1.002, rel 1e-3 .75-.79); per day, resting-order AGE statistics (local clock, seconds) over the zzie term's levels: cd = sd of ages, ab ~ mean age, c / d per side; m = the p90 age on the LOCAL clock (integer seconds, linear: ratio .9999, exact .006; exchange-clock ages are 3.3 % high); the cells differ by which orders are alive at L, not by the quantile rule; ab / a / b = mean age, both / asks / bids (own book rebuild: ab spearman .981, ratio .997); s unknown (~1/5.4 of the p90 age only through the time-of-day trend; no cross-sectional match: not lifetimes, cancels or level-1 ages) | 1204: cd vs our sd spearman .993, ratio p50 1.01 (.91-1.11); ab vs mean .98, ratio .94; neighbour tables score the same (smooth or mildly over days) |
| ZZQI (2026-12-12) | ab a b cd c d m | ZZIE (zzie / zzie2's lvlId) | SOLVED to rule level: mean3 over days of the per-day minute values of CRUCIBLE_ZZIE_DUMP=4 / 5 / 6 on the zzie term: ab / a / b = mean resting age of both sides / ASKS / BIDS, cd / c / d = sd, m = both sides' p90, local clock | 1130-1204 HS300: ratio 1.0000, spearman .9993-.99999, rel 1e-3 .68-.96, exact 0 (minute-label timing / p90 index). s = the p10 of both sides' ages (CRUCIBLE_ZZIE_DUMP=6 with DUMP_Q=10, column a), mean3: ratio 1.0004, spearman .9985, rel 1e-3 .26 (parametric forms from ab / cd lose, .76-.82). The whole table is solved to rule level |
| ZZHL | n | ZZDW | day-so-far mean (from 09:30) of the total resting bid order count, whole bid side (CRUCIBLE_ZZDW_DUMP; hstats_dump_daily ZZHL). 2026-12-14, 0901-0930: mean3 r50 1.017 (p05 / p95 1.002 / 1.085), spearman .999; day-only .996; the as-of count (= SH snapshot totalBidNumber, same level and shape) is 1.18 high, peaking at 10:00 and .93 at 14:55; EMAs and a top-10-level cap do not fit. Open: the +1.7 % under mean3 (over-days rule to refit) and 09:31 -6 % / 10:00 +6 % (start point) | 1204 one day: spearman .96, ratio p50 .97 (p05..p95 .61..1.40); PARKED: the whole-bid-side count family (SH snapshot totalBidNumber spearman .961, ratio .99), but +-40 % per cell; med22 / mean22 / minute means are not exact |
| ZZSQ | ab, a, b (one row) | ZZOP priors h / i / j (mean order age at fill: all / buy / sell) | the mean over the last 3 days of the day's mean PASSIVE-order age at every fill, seconds (a = passive ask, b = passive bid) | sod 1204: spearman .994-.996 over 5 sod days, ratio .92 / .98 / 1.06 (day-only .85); alpha damage .0025 -> .00012 |
| ZZSQ (2026-12-12) | ab, a, b | lake only (research/pm_daily/zzsq_daily.py) | per fill, exchange clock, lunch break INCLUDED, mean3: 1127-1204 HS300 ratio .977-.979, spearman .995-.997 (ours ~2 % low). Refuted: lunch excluded (x.70), local clock (.969), qty-weighted (x1.20, spearman .955), one value per resting order (first / last fill, .93-.96, spearman .95); dropping zero-age makers lifts it only .3 %; a young-maker cut (--min-age) crosses ratio 1.000 near 0.08 s and its near-exact share peaks at 0.1 s (rel 1e-3 .10-.13 vs .01 per fill: makers of exactly 100 ms dropped), but spearman falls (.993 / .990 / .995) and exact stays 0 | PARKED at per fill; 100 ms looks real but not the whole story |

### ZZDS built from ticks (research/pm_daily/zzds_daily.py)

The daily sampler.nc of D (PM's hstats/HS300/ZZDS/<D>/sampler.nc) has a 15:00:00 row and on most days one earlier row whose
label rotates (10:00 .. 14:30). Fitted on 97 against PM's file, per stock and row label L; "time" is the snapshot's
exchange time, "last" means last in receive order. On a row labelled 11:30 every cut below is "time < 13:00:00" (before
the afternoon session, the lunch snapshots included).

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
self-test of every cut.

## 2. Order-size quantile tables (hstats samplerR, parquet)

| table | fields | consumer | definition | our rebuild vs PM |
|---|---|---|---|---|
| ZZAC | {as, bs} x {q5 .. q98}, 48 five-minute rows per stock | ZZSO, ZZOE (the "large order" bound), ZZLF (size bound) | quantiles of submitted order sizes in shares, from a random sample of about 40 orders per bin | open: seed = day (probed); producer of the raw sizes and the over-days step open (section 0) |
| ZZCR | {as, ps, ab, pb} x {q50, q90, q95, q98}, one row per stock | ZZWF (threshold on a taker order's cumulative fill: ab buy / as sell) | quantiles from a random sample of about 100 orders; a / p = active / passive, s / b = sell / buy | open: as ZZAC |
| ZZQO | its own quantile columns | ZZQO | as above | open: as ZZAC |

ZZCR from PM's files alone (2026-12-14, 0901-0930, 25,200 cells per quantile): every q50 / q90 / q95 / q98 cell ends in
.0 or .5 (~.5 / .5 each), nothing else. A linear quantile of a fixed-size sample cannot put all four on a .5 grid (n - 1
= 25 gives q98 24.5 but q95 23.75), so the per-cell rule is numpy "midpoint" (mean of the lower and higher order
statistic) of ONE sample, not an even-window median of daily values. Cells change almost entirely day to day (same as
the previous file .02) while medians drift smoothly. ZZAC: whole numbers only, lot-100 multiples ~.26, ~19 % of cells
equal to the previous day's. Population / window fit: research/pm_daily/samplerr_daily.py (per-order sizes from the
lake) + samplerr_fit.py (session x quantile method x day / medN / meanN / poolN x lag).

Until the sampler is verified the engine reads PM's own files. If the seed turns out not to be day-derived, an own table
with the same definition gives the same factor in distribution only. Still to settle either way: the population sampled
(all submitted orders, or only resting / only taker ones per column), the sample size, and for ZZCR whether the size is
the order's own qty or its cumulative filled qty (ZZWF compares it with a cumulative fill).

## 3. Minute bars (1min_src)

| file | fields | consumer | our rebuild vs PM |
|---|---|---|---|
| 1min_src/<D>.nc and p1..p10 | volumeTotal, dollarVolumeTotal, tradesTotal, lastTradePrice, askPrice, askSize, bidPrice, bidSize, close, midPriceLastValid | ZZZL (midPriceLastValid lags), ZZJA (dollarVolumeTotal of prior days) | exact, every field (rules in PM_DATA.md section 3) |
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
| h/HS300/sod/p1_intrading_dcp/<D>.jz | about 7500 keys per stock: EMAs (sum / wgt / t), day highs / lows, profiles, scalars of the families with state | every family with carried state | the end-of-day state of D-1 written by an evening batch job that runs the same factor code seeded with the previous file, with 14 day-level keys cleared at its start (INPUTS.md) | open (2026-12-10 chain test): our end dump equals PM's dump_end, NOT this seed. With CRUCIBLE_DAY_RESET=1 (bc8a4b7) the day keys (zzpk / zzxu high, low, open; zzqj / zzvm totals) start fresh as here; what still differs is every Ema .t, 1-14 ms later in ours per stock (and one event PM has that we lack), i.e. the evening job reads another receiver's local stamps. 2026-12-11 chain test (seed runs with DAY_RESET, graded runs from them): zzfb.c matches once written as whole yuan (round; .0625 -> .9999, ceb2826); zzgh / zzgh2 .c differ only in the opening bins 09:30:00-09:31:20 (exchange-clock placement is worse overall: refuted); zzxu.lower / dir differ (the band rule); the rest is the Ema .t gap. No stored 1202 .mp exists; next test: lake runs per --local-source |
| chan.bin (ours) | previous days' snapshot high / low | ZZEG, ZZEG2 (channel start) | from the lake's merged snapshot layer | ours by construction |

## 6. Order of work

1. The sampler: the seed check and a dump run (section 0). If it holds, the daily values of every family and the
   samplerR tables come from PM's own code path.
2. ZZDS leftovers: mb on the 15:00 row (the closing call), vr (not bit-exact), the 11:30 row's mean set.
3. The tables whose definition the intraday decode has already given: ZZUG (ZZUC), ZZGW (ZZFQ), ZZSQ (ZZOP), ZZTS,
   ZZXC, ZZMS, ZZAL an / bn. Build each daily value with the engine itself (the family's own state at each bar end),
   apply the over-days rule, compare with PM's file.
4. The unknown ones: ZZWA, ZZAL da / db, ZZUG cd / c / d and the daily cube, ZZVC, ZZQI, ZZHL; the over-days rule of the
   non-median families.
5. ZZQO q: the rule fits (row above); the last ~0.9 % level gap and the 09:30 call cell. The SSE side of ZZAL an / bn.
