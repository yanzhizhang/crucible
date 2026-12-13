# PM's data and models -- reference

What PM's high-frequency alpha reads and writes, file by file: layout, meaning, and the crucible code that reads it.
How a day flows through these files: docs/PM_DAILY_PIPELINE.md. Running PM's runtime: docs/PM_RUNTIME_RUN.md. Per-family
input bindings: docs/specs/INPUTS.md. Status of the reproduction: docs/specs/STATUS.md.

## 1. Where the files live

- `<prod>` = PM's prod tree. 224: the runtime's prodfiles. 2.23: PM's working tree (read-only for us). 97: copies under
  /data/prod (historical days) and replay mirrors under /work/pmrun/<D>/prodfiles.
- Paths below are relative to `<prod>`. `<D>` is a trading day, `<D-1>` the trading day before it.
- **sod naming.** Everything under a `sod/` folder named `<D>` holds the data of `<D-1>`: it is what is known at the
  pre-open of D. Folders without `sod/` are named by the day whose data they hold.
- Never copy configs (*.json5, policyserver.xml, mysql.xml) out of these trees; they carry credentials.

## 2. Raw market data (.mp)

- Path: `mp/<D>/{SH,SZ}_{HS300,ZZ500,ZZ1000}_{order,trade,snap,index}.mp`. One file per exchange, universe and kind;
  each holds that index's constituents on that exchange.
- Format: zstd-compressed msgpack stream, one array per record. Timestamps are float epoch seconds (UTC): field 1 =
  local arrival, field 2 = exchange time.
- Record layouts:

| file | fields |
|---|---|
| SZ order (10) | code, local ts, exch ts, appl seq, price, qty, ord type ('1' market / '2' limit / 'U' own best), side ('B' / 'S'), channel, seq |
| SH order (10) | code, local ts, exch ts, order no, price, qty, type ('A' add / 'D' delete), side, channel, biz index |
| trade (9) | code, local ts, exch ts, buy order, sell order, price, qty, channel, seq / biz index. No BS flag. SZ price 0 = a cancel |
| snap (51) | code, local ts, exch ts, cum volume, cum amount, ask px 1-10, bid px 1-10, ask vol 1-10, bid vol 1-10, pre close, last, n trades, open, high, low |
| index (7) | 10000000 + code, local ts, exch ts, pre close, last, volume, amount |

- Trade side: the aggressor is the leg with the larger order number (it arrived later). On SSE this equals the
  exchange's BS flag on every trade.
- The .mp files carry no per-level order counts, no whole-book totals and no price limits.
- The .mp content is the same tick stream as the feitu (non-convex) archive: same orders, and the local stamp equals
  feitu's spider_ts within float rounding. PM's recording has a few fewer SSE trades and more snapshots.
- The .mp files are PM's recording only. PM's runtime never reads them: it reads the DataYes shm rings
  (docs/PM_RUNTIME_RUN.md).
- Code: `research/decode_pm_mp.py` (to the feitu raw Parquet layout, with `--check`), `research/pm_factors/mp_load.py`
  (decoded cache), `research/engine/export_mp.py` and `run_cpp.py --pm-mp` (engine events from the cache). The
  quality gate fails these days by design (constituents only): build bars with `--allow-fail`.

## 3. One-minute bars (1min_src)

- Paths: `1min_src/<D>.nc` (the day) and `1min_src/p1..p10/<D>.nc` (k days back, for day D). Index bars:
  `index/1min_src/p1..p3/<D>.nc`.
- netCDF, one variable `x(S, D, I, V)`. Stocks: I = 257 minute labels, 09:15-11:30 and 13:00-15:00. V = volumeTotal,
  dollarVolumeTotal, tradesTotal, lastTradePrice, askPrice, askSize, bidPrice, bidSize, close, midPriceLastValid.
  Index file: S = 10000000 + code, V = cumVol, cumTo, lastTradePrice.
- PM's construction rules (every field reproduced exactly on the stock and index cubes):
  - Snapshots are read by exchange time. A snapshot stamped exactly on a label belongs to that minute.
  - 11:30 reads the last snapshot at or before 13:00:00 (on SZSE the 13:00:00 snapshot already holds the first
    afternoon trades). 15:00 reads the day's last snapshot.
  - Book fields and lastTradePrice: the last snapshot inside the minute, no carry-forward. A minute with no snapshot
    is empty.
  - midPriceLastValid: the same snapshot; both sides -> mid, one side (limit) -> that side, neither -> 0.
  - volumeTotal / dollarVolumeTotal / tradesTotal: snapshot day totals minus the opening-auction trades (exchange time
    before 09:30:00). Empty through 09:30. 13:00 = 11:30. 14:58-15:00 hold the 14:57 value (close auction excluded).
  - close: snapshot price of the last minute the day volume grew, carried forward, empty through 09:30. A stock that
    never trades takes the snapshot price.
  - Index cumVol / cumTo: index cumulative minus its 09:30 value. Index lastTradePrice: last index record inside the
    minute, no carry-forward.
- Used by: ZZZL (midPriceLastValid lags), ZZJA (dollarVolumeTotal of prior days).
- Code: `research/build_bars_from_l2.py` (our bars), `research/compare_bars_pm.py` (the rules above as candidates),
  `research/engine/sod.py` (`zzzl_refs`, `zzja_refs`).

## 4. samplerR (order-size quantiles)

- Paths: `hstats/HS300/<FAM>/<D>/samplerR.parquet` (data of D) and its copy
  `hstats/sod/HS300/<FAM>/<D+1>/samplerR.parquet` (identical file). Families: ZZAC, ZZCR, ZZQO.
- ZZCR: one row per stock. `sid` (float64, the 6-digit code as a number: 000001 -> 1.0) plus
  `{as, ps, ab, pb} x {q50, q90, q95, q98}`.
- ZZAC: 48 rows per stock, `rec_epoch` every five minutes (09:35 .. 15:00), `{as, bs} x {q5 .. q98}`.
- Column letters: `a` / `p` = active (aggressor) / passive side, `s` / `b` = sell / buy. Values are quantiles of
  order sizes in shares.
- The values come from a random sample of submitted order sizes (about 100 orders for ZZCR, about 40 for ZZAC). The
  engine reads PM's own files. Whether the sample can be reproduced (PM's factor library holds a seeded random row
  sampler, off in production) is open: docs/specs/STATIC_INPUTS.md section 0.
- How PM uses them: the runtime loads ZZAC and ZZCR at start-up (cfg `init_load`). ZZSO / ZZOE read ZZAC's
  per-bin quantiles, ZZWF reads ZZCR's thresholds, ZZQO reads its own.
- Code: `research/engine/sod.py` (`samplerR_table`: latest folder before D, labels = local time of day of
  `rec_epoch`).

## 5. samplerS / samplerSS (prior-day time tables)

- Paths: `hstats/sod/HS300/<FAM>/<D>/samplerS.nc` (data up to D-1 under D's name). ZZUG also has `samplerSS.nc`, a
  daily cube (V = ab, cd, s, m, a, c, b, d) read by ZZYJ / ZZXT / ZZLK.
- The non-sod `hstats/HS300/<FAM>/<D>/samplerS.nc` (97 prodmix) is the same table filed under the data day: it equals
  sod `<D+1>` in every cell, and both carry D = the data day (checked 2026-12-11 on nine families, 1204 vs 1207). It is
  not a daily file; no per-day `sampler.nc` for these families exists on 97. On 2.23 (prod/hstats, listed 2026-12-11)
  `sod/HS300/<F>/<D+1>` is a symlink to `HS300/<F>/<D>`, so there is one table per day. 16 families (the 9 above + ZZAC
  ZZCR ZZDS ZZMS ZZTS ZZXC ZZUG2), 69 days 0429..1211; ZZUG2 from 0901 with no sod link. No per-day raw file and no
  term-named folder. The producer runs late in batches (the 1204 files are stamped 12-06 20:37) and creates day folders
  ahead (1210 / 1211 still empty).
- 224's prodfiles tree is a synced mirror of 2.23 prod (same relative sod links, made in sync batches); nothing on 224
  writes hstats (checked 2026-12-11: our crontab, cron.d, timers, scripts, ELF strings). The producer is on 2.23's side.
- On 224 the `<FAM>/<D>` folders are often symlinks to directories: list them with `find -L` / `rsync -L`.
- netCDF, one variable `x(S, D, I, V)`. I = local time labels 'HH:MM:SS'; the bar size and label side differ per family
  (sod 1207): ZZQO 48 x 5-min labelled by END (09:30 .. 11:30, 13:05 .. 14:55; 09:30 = the call period [09:25, 09:30), no 13:00, no 15:00); ZZUG 236 x 1-min labelled by END (09:31 .. 11:30,
  13:01 .. 14:55, with '14:55:00' listed twice); ZZDS one row '15:00:00'. Check the labels before pairing bins.
- Each cell is the median over the last 22 trading days, D included, of a per-(stock, bar) daily value. N is even, so
  the median is the mean of the two middle values.
- Daily values were checked against PM cell by cell.
  SSE ticks are timed by spider_ts - 25 ms, SZSE ticks by exchange time; the opening auction is left out of trade
  flows. Flows come from the trade stream, not from snapshot differences.

| column | definition | vs PM |
|---|---|---|
| ZZDS h / l / c | snapshot fields: h / l = high / low field of the last snapshot at or before the cut (14:57:00 on the 15:00 row); c = last price of the last snapshot strictly before the label (closing auction in); see STATIC_INPUTS.md "ZZDS built from ticks" | exact |
| ZZXC q / n | the bar's continuous-session trade volume / amount | 0.97 exact |
| ZZTS q | the bar's buy-initiated amount by the BS flag | 0.965 exact |
| ZZQO q | new-order volume from 09:30 (SZSE net of the order's own aggressive fills, SSE as published) | SZ close; SH biased, open |
| ZZAL an / bn | resting amount at the last snapshot strictly before the bar end | SZ +-0.06 %; SH open |
| ZZMS q / n | day-cumulative volume / amount, opening auction included | +-0.5 % |

- How PM uses them: per stock, at the current time. Tables labelled by bar END (first label after 09:30:00: ZZQI, ZZVC,
  ZZHL, ZZGW, ZZUG, ZZAC) are read at the first label >= now; START-labelled tables (ZZAL, ZZWA, ...) at the last
  label <= now. Before the first label: row 0.
- Code: `research/engine/sod.py` (`load_tables` -> tab.bin, `CUBES` lists the files), `research/engine/cpp/daytab.hpp`
  (`day_table::end_labelled()` / `row_at()`). PM's own seek as read in the binary: docs/specs/TABLES.md.

## 6. Day-end state (.jz)

- Path: `h/HS300/p1_intrading_dcp/<D>.jz` = the state at the end of D. The runtime loads
  `h/HS300/sod/p1_intrading_dcp/<D>.jz` (cfg `loadCpFile`), which is the end of D-1 (a symlink on 224, md5-equal).
  So the pair (sod/<D>.jz, sod/<D+1>.jz) is the seed and the answer of day D.
- Who writes it: a batch job in the evening on an upstream host, with the day-level keys cleared at its start
  (docs/specs/INPUTS.md). A replay writes a real end state only for terms with `"dumpCp": true`; with `dumpCpFile`
  alone the dump is the state as loaded (docs/PM_DAILY_PIPELINE.md, S8 - S10).
- Format: gzip JSON `{sid: {key: float}}`, 300 stocks x about 7500 keys, the same key set for every stock.
- It is the factor terms' carried state, not the model features: price lists, EMAs (`<p>.sum`, `<p>.t`, `<p>.wgt`;
  value = sum / wgt), per-slot profiles (`<p>.c.<bin>`) and scalars. Families with no state (ZZQF, ZZRO, ZZEU,
  ZZZS, ...) have no keys.
- Clocks: `.t` keys are trading-clock seconds (09:30 = 0, lunch removed) of local arrival. They are "last updated"
  stamps, not inputs.
- Key rules confirmed on several days (`research/pm_factors/dcp_multiday.py`, rebuilt by `dcp_build.py`):

| key | rule |
|---|---|
| `zzpk.high/low/open`, `zzvx.high/low`, `zzxu.high/low` | the day's high / low / open |
| `zzmh.hm` | highest snapshot last price over 09:30-14:57 exchange time |
| `zzxu.last`, `zzxo.last`, `cdc.lp` | the day's last price |
| `zzqj.v/tpv`, `zzvm.c.v/tpv` | volume / amount of all trades from 09:30:00 exchange time, close auction included |
| `zzxo.r.0..29`, `zzui.r.0..9` | last snapshot received at or before 14:57:00 - (n-1-k) x 10 s |
| fast clock (`zzba.p.t`, `zzeb.*.t`, `zzpk.p.t`, `zzup.*.t`, `zzxu.*.t`) | local arrival of the last snapshot received before PM stopped |
| slow clock (`zzbd.*EmaT.t`, `zzqj.r.t`, `zztx.r.t`, `zzvm.c.re.t`) | local arrival of the stock's last trade |

- EMAs are intraday, weight 1 per update, on the trading clock of local arrival (`research/pm_factors/dcp_ema.py`):

| prefix | updates | half-life | value |
|---|---|---|---|
| `zzpk.p`, `zzab2.r`, `zzup.pf`, `zzxu.p` | snapshots | 300 s | price |
| `zzup.ps` | snapshots | 600 s | price |
| `zzxu.a` | snapshots | 300 s | day range (high - low) |
| `zzvx.trEmaD/O`, `zzvx.trDEmaD/O` | snapshots | 30 s | day range |
| `zzvx.rEmaD/O` | snapshots | 30 s | 1 |
| `zzbd.pEmaS` / `zzbd.pEmaT` | snapshots / trades | 100 s | log price |
| `zzeb.p` | snapshots | 100 s | mid |
| `zzbd.rEmaS` / `zzbd.rEmaT` | snapshots / trades | 200 s | log return vs the previous update |
| `zzqj.r` | trades | 30 s | the day's VWAP so far |

- Per-slot profiles over the 14220 s continuous session:

| prefix | grid | content |
|---|---|---|
| `zzfb` | 711 x 20 s | the snapshot's own total amount at each slot end |
| `zzgh` / `zzgh2` | 948 x 15 s / 1422 x 10 s | per-slot amount imbalance, binned at -0.6 / -0.2 / 0.2 / 0.6 into 0..4 |
| `zzjb` / `zzjb2` | 948 x 15 s / 1422 x 10 s | 0 when the slot's price is 3.04 % or more below the previous close, else 4 |
| `zzhj` | 474 | the mid 30 s before each quarter-hour end; the 16th entry at 14:56:30 |

- The tables above are the rules fitted from the files alone. Every term's full state rule is its engine family
  (research/engine/cpp/families); the per-term state grade against PM's .jz is in docs/specs/SCOREBOARD.md.
- Load rule: an Ema's `.t` is rebased by -14220 s (PM's trading-day length) at load, sum and wgt verbatim; on an
  ex-rights day price-like keys are rescaled (docs/specs/INPUTS.md, docs/specs/EX_RIGHTS.md).
- Trade-volume keys on SSE do not match on the older live days: PM's live feed lost SSE trades there. SZSE is the
  reference for trade keys.
- Code: `run_cpp.py --prev <.jz>` (seed for the engine), loaders in `research/engine/run.py`,
  `research/engine/eng_vs_jz.py` (engine state vs a .jz).

## 7. tk5m LightGBM models

- Path: `models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1,2,3,4}.txt`: 12 files per month folder. Month folders
  202509 .. 202612 plus `202601.updated`. cfg `regressor` selects the month.
- By training ranges there are three generations: 202509-202604; `202601.updated` + 202605-202608; 202609-202612.
- Each file: plain LightGBM v3 text, `objective=regression`, 209 features named `Column_0 ..`, `feature_infos` = each
  column's training [min:max], 2000 trees. The parameter block is the same in every file apart from seeds:
  `research/pm_factors/pm_lgb_params.json`. Per-file ranges and split counts: `research/pm_factors/pm_lgb_meta.py`.
- Fits x sessions: s1..s4 are session sub-models, each trained on its own rows. Prediction = mean of the 3 fits of the
  row's session (weight 1/3). Session map by exchange time of day: s1 09:30-09:40, s2 to 10:00, s3 to 14:30, s4 to
  the close.
- A NaN input takes each split's default branch; 0 is a real value.
- PM calls `LGBM_BoosterPredictForMat` with a float32 matrix, nrow 1, one call per fit. So a model input equals
  float32 of the value; the state stays double.
- featFile: `models/lgb_fn_v1_209_cte.csv`, a header line plus 209 lines; `Column_i` = data line i. Names are
  `<cfg term>.<output>` (e.g. `zzri2.a`).
- Code: `run_cpp.py --matrix <featFile>` (engine matrix in featFile order), `--gain` (gain shares),
  `research/pm_capture/` (capture of PM's model input rows, `grade.py`, `alpha_cmp.py`).

## 8. CED inputs (CEDxr4d)

- Built from the user's CED for PM and re-cut into netCDF, one variable `x(S, D, I, V)` per file. PM may have
  converted them further: always use PM's copies as opened.
- Layout:

| file | holds | used by |
|---|---|---|
| `CEDxr4d/index/<D>.nc` | the day's sid list (cfg stockid_path; index ids carry the market, e.g. 10399300) | runtime start-up |
| `CEDxr4d/daily/<D>_SOD.nc` | day D itself (ret_adj, freeshare, ...) | ZZZL, ZZWA |
| `CEDxr4d/daily/p1..p10/<D>_{SOD,EOD}.nc` | k days back (symlinks on 224) | ZZZL, ZZJA |
| `CEDxr4d/sod/barra/<D>_{exp,stats,cov,fret,rate}.nc` | D-1 barra under D's name | ZZPE (exp), ZZEL / ZZZL (stats) |
| `CEDxr4d/index/daily_eod/p1..p3/<D>.nc` | index open / close k days back | ZZZL |

- Stock keys are bare numbers ('1' = 000001). I is 09:00:00 for SOD / index files and 15:00:00 for EOD / barra.
- PM looks up a field by its exact name; a miss is an error (ZZPE's first field is STREVRSL).
- Code: `research/engine/sod.py` (start-of-day constants -> sod.bin, `run_cpp.py --sod-prod <prod>`).

### Rebuilding CED in crucible

- `research/ced` (datasets listed in `research/ced/__init__.py`), driver `research/run_ced.py`. Same SQL and rules as
  shtcommon's ced, written as one date-partitioned Parquet table per dataset (`store/ced/<dataset>/date=D/`).
- hist is the default basis: SOD fields from that day's AShareEODPrices row, nothing written past its last
  TRADE_DT. `--live` selects the pre-open basis.
- Deliberate differences from CED: concept boards count from the day after listing; Wind industry queried per range;
  null instead of -1 / 'None' sentinels; checks also stored as Parquet (`store/ced/_checks/`).
- Database settings live in `research/ced/db.py` (env `CRUCIBLE_WIND_URL` / `_JY_URL` / `_ZY_URL` override). The
  account is filled in on 97 only; the committed user and password stay empty.
- Trading calendar: `run_ced.py calendar` caches the SSE calendar; `CRUCIBLE_TRADING_DAYS` points
  `almanac.TradingCalendar` at it.
- Checks: `tests/test_ced.py` (offline, fake database), `tools/ced_vs_share.sh START END` (against production CED:
  reproduced apart from rows revised in Wind later), `research/compare_ced.py --ext .nc` (against CEDxr4d).
- 2026-12-13 build on 97 (all-hist + daily-sod --live, 20261102-20261209, 28 days) vs PM's CEDxr4d (pmrun/20261203 holds
  only daily 1201-1203 SOD, 1202 EOD / EOD_R / idx_EOD, index 1202-1203, barra 1202):
  - barra_exp / stats / fret / cov and index_universe_hist: identical.
  - daily_sod: PM's file is the LIVE (pre-open) basis; 5,581-5,583 rows match. 19-36 cells a day differ, all
    freeshare / circshare / totshare (Wind revised share counts later). The hist build adds ret_adj ~1e-8 diffs and
    null vs 0 limits on 920319.BJ, so sod.py reads the live `daily_sod`.
  - daily_eod 1202: 1 cell (688845 ret_o_pc: listing day, PM writes 1.0; builder now does too). index_eod 1202:
    3 cells (vol off by units, tot rounding).
  - Grade ced1 (base1212q + CRUCIBLE_CED_STORE, 7 days): engine.log shows every CEDxr4d template resolved to our store.
    Only zzwa.c/d/e/f/g/j move: one HS300 stock a day whose freeshare Wind revised after PM's file (603501 on 1202, ratio
    0.99959), ~4.7-9.8k cells a day because every 3-s row of that stock counts. zzeg / zzeg2 unchanged: our ret_adj is
    bit-identical to PM's, so the ex-date misses are not CED.
