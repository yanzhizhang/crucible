# TRAIN -- the tk5m training skeleton

`research/train/` trains and runs LightGBM ensembles in the shape of PM's tk5m models (`PM_DATA.md` section 7), so a
real training run needs a panel and a config only. It has been run on synthetic data only.

| file | what it is |
|---|---|
| `train_tk5m.py` | panel + featFile + TOML config -> `<out>/<tag>/lgb/<prefix><k>/model_<session>.txt`, featFile copy, `manifest.json` |
| `predict_tk5m.py` | a model folder (ours or PM's) + panel -> alpha parquet in PM's shape |
| `labels.py` | the label registry |
| `tk5m_example.toml` | an example config with every key |
| `test_train_tk5m.py` | tests on a synthetic panel (pytest, or run the file itself) |

## Shape reproduced

- Sessions by exchange time of day, PM's map by default: s1 before 09:40, s2 before 10:00, s3 before 14:30, s4 after.
  A row exactly at a cut belongs to the EARLIER session (PM's alpha on 1208: all 574 cut rows within 1e-9 that way, none
  the other way); a row before the first cut goes to s1. Each session model is trained
  on its own rows only.
- N fits per session (default 3, folders `livev1_fit1..3`), each with its own seeds; prediction = mean of the row's
  session fits, computed by `research/pm_capture/alpha_cmp.py`'s `ens` (sum in fit order, divided by N).
- Parameters: PM's block (`research/pm_factors/pm_lgb_params.json`), its 0 / 1 booleans passed as false / true, then
  the config's overrides, then the fit's seeds (`seeds = "pm"`: PM's six seeds per fit).
- Feature names `Column_0 ..` in featFile order (`Column_i` = featFile data line i, read by
  `research/engine/matrix.py`'s `feature_names`). Inputs are float32 in training and prediction; NaN takes the default
  branch.

## Config keys (TOML)

| key | meaning | default |
|---|---|---|
| `columns.date / sid / exch / local` | panel column names: YYYYMMDD, stock id, exchange second of day, local second of day | `date`, `sid`, `s`, `lsod` |
| `window.start`, `window.end` | inclusive date range of panel dates | all |
| `window.asof`, `window.days` | the `days` latest panel dates before `asof` (overrides start / end) | - |
| `window.skip` | dates left out | `[]` |
| `sample.tod` | exchange second-of-day ranges `[lo, hi)` kept for training | continuous trading to 14:57 |
| `sample.subsample`, `sample.seed` | share of rows kept, seeded draw | 1.0, 0 |
| `sample.min_rows_per_session` | fewer rows in any session x fit stops the run | 1000 |
| `sessions.names`, `sessions.cuts` | session names in time order and the exchange-time cuts between them | PM's map |
| `fits.prefix` | fit folder name prefix | `livev1_fit` |
| `fits.seeds` | `"pm"`, or a list of ints (LightGBM `seed`), or a list of six-int lists | `"pm"` |
| `fits.row_subsample`, `fits.row_seeds` | below 1: each fit draws its own rows | 1.0 |
| `lgb.params_file` | parameter JSON (a `params` table or a flat one) | PM's |
| `lgb.params` | overrides, e.g. `num_iterations`, `num_threads` | none |
| `lgb.save_trees` | trees written per file (0 = all) | 0 |
| `label.name` + parameters | the label, below | required |

CLI overrides: `--set key.path=<TOML value>`, repeatable.

## Label registry

A label function gets the panel (sorted by date, sid, exchange time), the column names, the index series and its
parameters, and returns one float64 per row; NaN rows are not trained on. A new definition is one function in
`labels.py` decorated with `@register("name")`. The label is computed on the whole window before the time-of-day
filter and subsample. Forward values come from a search on (date, sid, clock), never a row shift.

| name | value |
|---|---|
| `fwd_return` | price at t + h over price at t |
| `fwd_mean_return` | mean price over (t, t + h] over price at t |
| `fwd_return_xs` | `fwd_return` minus its cross-sectional mean per (date, `bucket_s` bucket of exchange time) |

Parameters common to all:

| key | meaning |
|---|---|
| `price` | panel column of the row's price (mid or last) |
| `horizon_s` / `horizon_rows` | horizon in seconds on the clock, or rows of the same (date, sid); exactly one |
| `units` | `ret`, `bp`, `log` |
| `clip` | c (to [-c, c]) or [lo, hi], in the output units, applied last |
| `clock` | `trading` (lunch removed, a horizon spans the break) or `session` (no label when the horizon leaves the morning) |
| `day_end` | no label past this exchange second of day; default 14:57:00 |
| `max_stale_s` | no label when the as-of price is older than this before the target |
| `hedge.index_col` / `hedge.index_file` | index price: a panel column (the series is its distinct (date, time) values) or a parquet (`index_date_col`, `index_time_col`, `index_price_col`) |
| `hedge.method`, `hedge.beta` | `diff` (stock - index) or `beta` (stock - beta x index; `beta` a number or `ols` per sid over the window) |

## Commands

```bash
uv run python research/train/train_tk5m.py --panel <parquet or dir> --featfile <lgb_fn_v1_209_cte.csv> \
    --config research/train/tk5m_example.toml --tag <tag> --out data/models [--set lgb.params.num_threads=16]
uv run python research/train/predict_tk5m.py --panel <parquet> --models data/models/<tag> --out alpha.parquet
uv run python research/train/predict_tk5m.py --panel matrix_<D>.parquet --models <models>/tk5m/<YYYYMM> \
    --featfile <models>/lgb_fn_v1_209_cte.csv --out alpha_<D>.parquet     # PM's folder, prefix livev1_fit
uv run python -m pytest research/train/test_train_tk5m.py -q              # or: uv run python research/train/test_train_tk5m.py
```

The panel may be an engine `matrix_<D>.parquet` for prediction (date and exchange time are derived from `src_epoch`).
The alpha parquet has PM's columns `sid, date, src_epoch, rec_epoch, alpha` (`--with-session` adds `session`) and is
read by `alpha_cmp.py --alpha` and by `lake_to_md.py signals ... --symbol-col sid --local-col rec_epoch --exch-col
src_epoch --value-col alpha --time-unit s --date-col date`.

## Not known / not matched

- Label facts read from the boosters (tk5m 202612 livev1_fit1, 2026-12-12): boost_from_average 1, learning_rate 0.03, label_column
  empty. Tree 0's leaf-count-weighted mean (the training label's mean) is s1 -1.21e-4, s2 -1.28e-5, s3 -4.84e-6, s4 -2.60e-5, and
  the leaf spread of trees 1-9 / 0.03 is about s1 3.3e-3, s2 1.4e-3, s3 6.3e-4, s4 9.0e-4: the label is a FRACTION (not bp), near
  zero mean (demeaned or hedged), most volatile at the open. Training rows per session (tree-0 leaf counts) are s1 53.2M, s2
  51.2M, s3 45.6M, s4 44.7M: near equal despite very different session lengths, so each session's training set is sampled to
  a similar size (sample.* knobs).
  Divided by the bagging fraction (0.9) and by each session's rows per day on 1208 (HS300: s1 59801, s2 118799, s3 1042477,
  s4 160107), the training sets are worth 988 / 479 / 49 / 310 such days: not one window for all sessions. PM samples per
  session to a near-equal size (s3 thinned about 20x relative to s1), whatever the universe and window are.
- Label scan (7 days, PM's replay alpha vs candidate forward returns, 2026-12-12): the best candidate in every session is the
  1-minute VWAP return, VWAP over (t, t + 1 min] / mid(t) - 1 (Spearman s1 .108, s2 .148, s3 .238, s4 .267); the correlation falls
  monotonically with the horizon (5-min mid: .002 / .046 / .105 / .161), mid and last returns are weaker, hedging barely matters,
  and the label spread (p5 / p95 about +-1e-3 to +-3e-3) fits a fraction. PROVISIONAL: a fast-decaying alpha ranks the
  shortest horizon best whatever it was trained on, so the correlation shows the decay, not the label; the discriminating test
  is SCALE. Fine scan with the scale test (7 days): the tick windows (VWAP over 3-10 s) correlate best but the alpha would explain
  33-73 % of their variance, implausible for a trained target; candidates with a sane R^2 (.01-.05) and the slope closest to 1 are
  minute-scale: s1-s3 the lagged VWAP over (t+60 s, t+120 s] (slope .47 / .63 / .80), s4 a TO-CLOSE return (close / last(t) - 1 or
  the 14:57-close VWAP, slope 1.03, R^2 .018). Working read: a minute-scale forward return in s1-s3 (1, 2 or 5 min open; "tk5m"
  may mean 5-min bars, `to = "bar:300"`) and a close-anchored label in s4 (`to = "close"`).
  Pass 3 (7 days): the alpha's cross-sectional std is flat within each 1-min and 5-min bar (+-5 %, no sawtooth), so the label is
  NOT anchored to a bar end; it slides. Bar-type labels still out-correlate (R^2 .15-.52) because they average a ~30-90 s window.
  Working read: a sliding VWAP window of roughly 1-2 min, possibly starting a few seconds after t; a grid over (t+a, t+b] is
  queued to find where the slope nears 1.
  Pass 4 (grid of VWAP(t+a, t+b] / mid(t), 7 days): correlation peaks at (0, 60] in every session and decays with b; no single
  window matches the booster-implied std in all sessions (std / implied ~1 needs b ~150-180 s in s1, ~60 s in s2, < 60 s in s3, ~120 s
  in s4). The implied std (leaf spread / lr) is a LOWER bound (between-leaf variance only), so the criterion is a CONSTANT ratio
  across sessions, not a ratio of 1. Candidates queued: a per-cross-section winsorized return, a vol-normalized return.
  CORRECTION: the implied stds above (3.3e-3 / 1.4e-3 / 6.3e-4 / 9.0e-4) were the UNWEIGHTED leaf spread, dominated by small extreme
  leaves. Weighted by leaf count (tree 0, / lr): s1 3.39e-4, s2 2.58e-4, s3 2.49e-4, s4 3.08e-4, nearly flat (1.10 : .84 : .81 : 1)
  while raw returns differ 2-4x across sessions: the label is very likely normalized (vol-normalized or clipped per cross-section).
  `compute()` takes `vol_norm` = {price, ret_s, window_s} and `winsor_mad` = k (+ `winsor_bucket_s`) as post-steps for any label.
  A third explanation of the flat scale is a VOLUME-CLOCK horizon ("tk5m" = until 5M traded?): `horizon_turnover` = N with
  `turnover_col` ends the label when the stock's cumulative turnover / volume has grown by N.
  Passes 6-7 (7 days): the volume clock gives the flattest session profile (VWAP over the next 1M yuan: CV .143 vs .32 for time
  windows); relative-to-ADV N is never better than absolute N; capping s4 at 14:57 (no closing auction) helps s4 (P .309 vs .295
  at 1M). The std / implied ratio stays 2.1-2.9 in s1-s3 and 1.7-1.9 in s4 at every N, so s4's gap is on the implied side (a
  better tree-0 split), not a separate label. Correlation keeps rising as N shrinks (0.25M yuan, ~12 s median: P .183 / .232 /
  .307 / .291), which again reflects the alpha's decay, so N itself is NOT pinned by these tests. Working label: VWAP over a short
  volume-clock horizon (~0.25-1M yuan) / mid(t) - 1, capped at 14:57, one rule for all sessions. The final arbiter is a retrain:
  train on the candidates and compare each model's predictions with PM's alpha.
  RETRAIN ARBITER (2026-12-12; PM's own captured 209 inputs, 300 trees with PM's params, train 5 days / test 2, score =
  corr(prediction, PM's replay alpha) on the held-out days): the volume-clock labels beat the fixed-time ones decisively (s1 .36 vs
  .24 / .10 for 60 / 120 s; s2 .53 vs .41 / .31), so the label IS a volume clock. 0.25M vs 1M yuan: s1 / s2 favour 0.25M by
  .03-.04, s3 / s4 favour 1M by .01-.02; a seed / split noise reference and 0.05M / 0.1M / 0.5M are running to settle N.
  Full table (3 splits, seeds 7 / 11): seed noise |dP| <= .007; the best N depends on the SESSION beyond noise and on all 3
  splits: s1 / s2 the smallest N (50-100k yuan, still flat at 50k), s3 500k-1M, s4 1M (t60 close behind). That fits a horizon
  scaled by each stock's activity per session; k x the stock's median 60-s turnover in the session was tested.
  Activity-scaled (k = 0.25-2): no single k wins all sessions. s1 / s2 still prefer the shortest horizons (vc50k / t15 / k = 0.25,
  not bracketed from below yet), s3 / s4 prefer k 0.5-2 (+.03-.05 over fixed N on two of three splits). Open: one short label with
  smoother alphas in s3 / s4, or a different label per session model.
  Finer bracket (t5 / t10, vc10k / vc20k, k 0.05 / 0.1): s1 peaks at ~10 s / 10k yuan (t5 turns down), s2 keeps rising (decay), s3 /
  s4 keep preferring long horizons (s4 around k 0.5-1 / 1M yuan). The session dependence in s3 / s4 survives the bracket. The horizon may be shorter than 1 min (finer scan
  queued); s4 holds its correlation to 30 min (a close-anchored label is possible). Label `fwd_vwap_return` implements it.
- TODO(label): PM's label is unknown. The name tk5m suggests a 5-minute horizon, but the price (mid / last), the hedge
  (index, beta, or none), the units, the clip and the treatment of the break and the day end are all open until PM's
  training config is read. `tk5m_example.toml` carries a placeholder.
- PM's training window, sample filters and subsample are unknown; the three generations' date ranges are not read.
- PM's fit1 and fit3 are the same training run twice: the same 111-line parameter block and seeds, and the same bags
  (the leaf_count sums of trees 0 / 1 / 2 / 3 / 1999 are equal; s3 202612: about 45.55M rows per bag, the bag changes
  every 2 iterations, ~50.6M rows in all). They differ from tree 0 on (`deterministic` 0, `num_threads` 70), and that
  thread non-determinism compounds over 2000 trees to single-fit pearson .95-.99 per session (1208 / 1209, relay). fit2
  differs in its 6 seed keys only. With `seeds = "pm"`, the same rows and `deterministic`, our fit1 and fit3 come out
  byte-identical. PM's fits cannot be reproduced file for file.
- Acceptance for training is statistical and on the 3-fit MEAN: our ensemble vs PM's ensemble per session, judged against
  how much PM's own averaging tightens its single fits: PM's 3-fit mean vs each single fit, pearson .993 (s1), .992 (s2),
  .997 (s3), .979-.994 (s4) on 1208.
- Predict parity with PM's models on PM's captured rows (1208 / 1209): not bit-exact, p50 |d| 1.5e-14, max 2e-13, the same
  row by row, single-threaded or batched and for every mean formula; likely PM's LightGBM build vs ours (v3 vs v4).
  Parked: far below anything the strategy reads.
- PM's files hold 2000 trees while its block says `num_iterations` 3000 (saved at a chosen iteration, custom metric);
  the example config trains 2000. The selection rule is unknown.
- Files are written by the installed LightGBM (`version=v4`); PM's are `v3`; predict_tk5m.py loads both with the installed LightGBM.
- The ensemble formula (sum / N in fit order) is alpha_cmp's; `grade.py` searches the exact form per run.
- No panel builder yet: joining a label price (mid / last) and an index series to the engine matrix is not built.

## Training data on the intranet (coverage check, 2026-12-12)

For 2026-09-01 .. 12-09 on 97: the DataYes lake (ticks + snapshots) covers every trading day; PM's hstats tables cover every
day to 1204; PM's seed .jz exists only for 1130-1204 and the CED files only for 1201-1203. So PM-identical engine features
exist for 3 days. Training at PM's scale (~60 days) needs either copies of PM's daily .jz and CED for Sep-Nov from 224 / 2.23
(the user's call) or our own chain: a cold start on an early day with the engine's own day-end state as the next seed, plus
CED built for those days, accepting seed error for the first days.

Decided (user, 2026-12-12): both. Our own chain (cold start 0901, each engine day-end state -> the next day's --prev) and PM .jz
checkpoints (0908 / 1015 / 1125, copy pending the user's yes) to measure drift. A 1201-1203 A/B showed the carried state does not
depend on CED at all (identical to 1e-12 with and without it), so the state chain runs without CED: 59 days 0901-1130, started
2026-12-12 on the engine at 270ba21, universe from each day's ZZAC samplerR. The CED columns are start-of-day constants, filled in
per day later. Between chained days the seed is the previous engine_<D>.json.gz with these 14 day keys set to 0 (strip14e.py on
the intranet, the INPUTS.md list): zzqj.v, zzqj.tpv, zzvm.c.v, zzvm.c.tpv, zzpk.high, zzpk.low, zzpk.open, zzvx.high, zzvx.low,
zzxu.high, zzxu.low, zzmh.hm, zzeg.c.high, zzeg.c.low.

Dry run on our chain (2026-12-12, CED-free; matrices from the engine at 270ba21). Train 0901-1030 (38 days), test 1102-1130
(21 days), 25k rows per day per session; labels vc50k (s1 / s2) and ak1 = 1 x the stock's same-day median 60 s turnover (s3 /
s4); PM's model_s{s} parameters, 300 trees, seed 7; 28 columns dropped as empty or constant (CED / Barra-fed zzpe, zzzl,
zzzl2, zzfb, zzfb2, parts of zzwa, and zzel.b, zzja, zzal.f, zzoe, zzso, zzlf). Nov corr(pred, label): s1 .344, s2 .400,
s3 .293, s4 .375 (per-day medians .348 / .396 / .289 / .380). On PM's inputs (2-day test, vc50k) the same booster gave .364 /
.393 / .44 / .469: s1 / s2 are on par despite the missing columns, s3 / s4 lower (different label and test span). Top gain
everywhere: zzeu2, zzel.a, zzro2.a, zzeu, zzbt.b / zzef. Labels for 59 days take ~4 min, training ~3 min. Real training waits
for the CED / Barra source (the user's decision).

Ablation (2026-12-12): the s3 / s4 gap is the label, not the inputs. corr(pred, label) / corr(pred, PM alpha):
- arbiter (PM's inputs, train 5 / test 2), ak1: s3 .309 / .661, s4 .424 / .681; the same with the 28 CED / Barra-fed columns
  dropped: .310 / .658, .426 / .682 (no change, so those columns carry no s3 / s4 signal on this test);
- arbiter, vc50k: .44 / .654, .469 / .645;
- our chain, vc50k (Nov test): s3 .432, s4 .475 = the arbiter's; with ak1 .293 / .375.
So our engine's matrices train as well as PM's captured inputs in all four sessions. ak1 is harder to predict but tracks PM's
alpha slightly better (.661 / .681 vs .654 / .645). Caveat: PM's-input numbers rest on a 2-day test.

Correction (2026-12-12): PM's own tk5m 202612 boosters (3 fits x 4 sessions, 2,000 trees) put 26.6 / 23.5 / 11.6 / 12.2 % of
split gain (s1..s4) on those 28 columns, every one used in every session. CED / Barra / dsod-fed: 22.7 / 19.5 / 10.2 / 10.4 %
(Barra exposures zzpe.a-e, SRisk zzel.b, PBeta + adjusted D-1..D-3 prices zzzl / zzzl2, dsod freeshare zzwa.c-g / j, EOD zzja).
The ablation above cannot see them: they are start-of-day constants per stock, so a 5-day train / 2-day test learns no
cross-day structure from them. So the drop-28 result does NOT say CED / Barra are unneeded at PM's scale. Also, zzfb.b and
zzfb2.a (no sod input; zzfb2.a ranks #3 / #4 in s1 / s2) are null in our chain for an engine reason still to find; zzso, zzlf,
zzal.f, zzoe read PM's hstats samplers (ZZDS30 / ZZDS / ZZAC), under 0.5 % each.

Full-scale config (2026-12-12): research/train/tk5m_chain.toml, for the chain rerun with index turnover (engine 3f7d06f,
lake 884a1d3). PM's shape: 4 sessions x 3 fits (PM's seeds), 2,000 trees, PM's parameter block. Labels per session through
[label.session.<s>] (a session horizon replaces the shared one): vc50k for s1 / s2, activity-scaled for s3 / s4
(horizon_turnover_k = 1 over the session's own window, labels.py). Rows per session through [sample.session_subsample]:
every row for s1 / s2 / s4 (PM's 988 / 479 / 310 HS300-days exceed our 59), 0.83 for s3 (49 / 59). The label input column
names (mid, cum_amount) are to be checked against the intranet panel before the first run.

PM's training size (2026-12-12, tree-0 leaf counts of model_s1..s4, bagging 0.9): unbagged ~59.1 / 56.8 / 50.6 / 49.6 M rows
per session. With 200 / 400 / 4,200 / 540 three-second slots per stock-day in s1..s4 that is 985 / 473 / 40 / 306 HS300-days
(the day-equivalents above). All four near 50-59 M points to a per-session cap with sampling; s1 alone needs ~295k
stock-days: HS300 x ~985 days, HS300 + CSI1000 (~1,300 stocks) x ~227 days, or all A x ~59 days. Our chain (59 HS300-days,
~3.5 M s1 rows) is ~17x short in s1; the window / universe is still open.
User, 2026-12-12: "pm, mostly use all feitu v3 data" -- PM's training set is (mostly) the whole feitu (非凸) v3 tick archive,
which explains the ~59 M s1 rows (wide universe and / or long window). Our chain is built from the DataYes lake for HS300
only; matching PM's size means running the engine over feitu v3's stocks and days. The feature_infos fingerprint (model
min / max of the stock-level day constants) is the check on which stocks / days that covers.

PM's training universe (2026-12-12, user + 97 check): the union of the nine broad indices in index_universe (SSE 50, CSI 300,
CSI A500, CSI 500, CSI 1000, CSI 2000, CNI 300, CNI 1000, CNI 2000). PM's runtime stock list CEDxr4d/index/<D>.nc holds
exactly 3,962 stocks (1,749 SH, 2,165 SZ, 48 BJ) on 1130-1209, every one with a weight in at least one index. With s1's
~295k stock-days that is ~74 trading days (~3.5 months). The booster's extremes agree and need CSI 2000 (LIQUIDTY max 3.82:
only CSI 2000 reaches 3.785 in December); SRisk 8.59 / 110.1 and LIQUIDTY 3.82 lie outside every December value, so the window
reaches back before December. A full-size retrain needs our engine over those 3,962 names and their prior-day tables: PM's
hstats on 97 cover HS300 only, so the tables for the rest come from our own builder (build_hstats.py).
base1212n (60bb1e6, zzbs fix default): 7 days 61,182 -> 59,559 missed cells, nothing worse; golden14 frozen (1,160 pairs).
Window end: PM's 202612 boosters (model_s1..s4.txt) have mtime 2026-10-22 09:18; if that is the fit date, the ~74-day window
is ~early July to ~10-21. That lies inside 97's per-symbol feitu v3 TDF zips (/data/share/feitu_v3_tdf, 0601-1113) but not
inside the lake's merged feitu days (0901-1113). The 48 BJ names have no tick source on 97 and are skipped (~1.2 %).
Wide-universe smoke run (1113, 3,909 of the 3,914 non-BJ names, engine 60bb1e6): rc 0, 532 s, peak RSS 161 GB with
CRUCIBLE_DUCKDB_MEM=400GB (the 48 GB default runs out of memory); no family crashes or goes all-NaN on STAR / ChiNext; the
constant columns are the hstats-fed ones outside HS300 and the CED-fed ones (no CED that day).
Plan for a PM-shaped retrain (2026-12-12, not started): (1) ticks for ~0601-1021 on the 3,914 names; the lake's merged layer
has feitu stamps only for 0901-1113, so ~0601-0831 must be decoded from /data/share/feitu_v3_tdf by tickaudit; (2) a training
chain cold-started ~late June to 10-21 on the union; (3) CED / Barra for 0601-1021 from research/ced (Barra repo mounted; the
daily DB part needs an account on 97); (4) our hstats tables for the union over the same span. The graded 1201-1209 alpha
comes from boosters fit through ~10-21, i.e. ~6 weeks out of sample; a retrain test should hold out 10-22 onward the same way.

Pipeline pieces for the PM-shaped retrain (2026-12-13, tested on synthetic data): research/engine/sod.py reads our research/ced
Parquet store when CRUCIBLE_CED_STORE is set (barra at D-1, daily_sod at D, p{k} lags; the 28 CED / Barra columns are engine
outputs, so no join is needed); research/train/build_members.py turns the CED index weights into a per-day (date, sid)
membership table; train_tk5m's [sample] members keeps only those rows. 1min_src (ZZZL / ZZJA minutes) is not CED and still
needs a builder from the lake.

Source rule and chains (user, 2026-12-13): market data = 97's feitu where it exists (0601-1113), DataYes only on days
without it (1114 on, the graded 1201-1209 included); no PM .mp feed, no other vendor. The engine reads merged ticks with
--local-source feitu and feitu snapshots (0901: 0 rows without local_feitu). Chain A: cold start 0901 on feitu, DataYes
from 1116 (logged "CA SOURCE BOUNDARY"), through 1209 -- the interim train (0901-1021) / test (1022+) set. Chain B: cold
start 0601 once the summer decode lands, through 0831, then A rerun on its state: the final chain for the PM-shaped window.
Static inputs per day on the same source: ZZDS / ZZMS / ZZAL / ZZHL / ZZXC / ZZTS / 1min from the producers, ZZQO / ZZQI /
ZZUG / ZZVC / ZZGW from the r1-r4 dump runs on the chain (hstats_dump_daily.py); ZZSQ is on exchange times (source-free).
The DataYes runs of 0901-1113 are kept on 97 as *_datayes for comparison.
Chain B universe: one constant set every summer day, the union of all 9-index members over 0601-1209 (4,059 sids,
build_members.py --dataset index_universe_hist), so a stock entering the index after 0831 starts chain A's final rerun
with warm state; per-stock engine state is independent, so the extra stocks change nothing for the others. Chain A keeps
its per-day members (3,901-3,917 a day). Summer feitu coverage: 0601 / 0706 / 0831 have 0 rows without local_feitu.
