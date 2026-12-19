# model -- features and the session models

Covers the layer between the factor families and the strategy: the 209 model inputs, the 4 x 3 LightGBM ensemble
that turns them into an alpha per snapshot, and the training that produces it. Evidence: docs/TRAIN.md (training
skeleton, label scans, retrains), docs/PM_DATA.md section 7 (model files), docs/STATUS.md sections 0b / 2 / 4,
docs/specs/LOGIC_CONFIG.md (cfg sampler / regressors), docs/specs/PARAMS.md (per-term keys, names only).
Parameter values of PM's terms stay on 97; this page names keys only.

## 1. Features

### Purpose

Give the model a per-stock, per-snapshot description of the instant: who is pushing (flow), where liquidity sits
(book), what the resting queue is made of, where price is in its path, how active the stock is against its own
history and the market, and its slow risk profile. Most inputs are normalized against the same stock's same
time-of-day history so the model sees "unusual for this stock now", not raw levels.

### PM's implementation

- 124 terms of 73 families (cfg `term` list); 209 term outputs are model inputs, named `<term>.<output>` (e.g.
  `zzri2.a`), in the order of PM's featFile `lgb_fn_v1_209_cte.csv` (`Column_i` = data line i). The featFile itself
  is on the PM hosts only (STATUS.md section 4); the families that feed no column (ZZBD ZZEB ZZQJ ZZTX ZZUI, CDC)
  are carried state only.
- Sampling: one model row per SCORED L2 snapshot, 09:30:00 - 14:56:59, none in the lunch break. A snapshot is
  scored when its cumulative amount, bid1 size or ask1 size changed vs the previous snapshot (PM_QUIRKS 21; exact on
  1208). PM also scores 26-65 quote-only snapshots a day whose rule is open (PM_DAILY_PIPELINE.md M4).
- Transform between term output and model input: none beyond a cast. The state stays double; the row is passed to
  LightGBM as float32 (`LGBM_BoosterPredictForMat`, nrow 1, one call per fit). NaN takes each split's default
  branch; 0 is a real value. All other shaping (ratios to prior-day tables, cbrt / signed sqrt, clipping, Emas,
  imbalances) is inside the terms (STATUS.md 0b, design patterns).
- Several scales per idea: one class runs several terms with different half-lives, levels, bins or lists (zzxt ..
  zzxt6, zzqf .. zzqf10, zzie .. zzie5, ZZYG `hls` / `btsList`); the model picks among them.
- Prior-day inputs: hstats samplerS / samplerR tables (samplers.md), the previous day's .jz for 13 families,
  CED daily bars and Barra (start-of-day constants: ZZPE, ZZEL, ZZZL, ZZWA, ZZJA).
- Match reached (STATUS.md section 2, 4 capture days on 22): every column >= .99 exact, 207-209 >= .999, 170-173
  exact on every shared row. Our alpha from our features with PM's boosters (1204): .9966 of rows within 1e-9.

### Feature groups

Themes as in STATUS.md 0b. Per-family column counts are reconstructed from the column names in the repo
(research/pm_daily/golden.tsv, docs/specs/columns.tsv, research/engine/baseline_r41c.txt; their union is 209
names); the authoritative list is PM's featFile.

| group | families | columns |
|---|---|---|
| order flow and aggressors | ZZAV ZZKP ZZOE ZZSO ZZRB ZZWF ZZHO ZZSF ZZAA ZZQO ZZXC ZZTS ZZKO ZZHT ZZOP | 30 |
| book shape and depth | ZZEF ZZEU ZZHK ZZRI ZZRO ZZOW ZZWJ ZZYG ZZPZ ZZBO ZZWA ZZAL ZZMO ZZLF ZZCB | 50 |
| resting-order population | ZZAG ZZIE ZZPP ZZHI ZZLK ZZOR ZZXT ZZYJ ZZUC ZZDW | 49 |
| price path, trend, volatility | ZZAB ZZSA ZZBA ZZPK ZZHX ZZMH ZZXU ZZVX ZZUP ZZZS ZZRG ZZQF ZZXO ZZJX ZZBS ZZBT ZZJB ZZHJ ZZEG ZZVM ZZFQ, ZZFE (snapshot-return ring; not in the 0b table) | 59 |
| activity vs history and market | ZZFB ZZJA ZZZL ZZGH | 14 |
| static risk and style | ZZPE (5 Barra exposures), ZZEL (2 start-of-day constants) | 7 |
| total | 68 families | 209 |

Largest families by columns: ZZQF 21, ZZWA 11, ZZYJ 10, ZZHI 9, ZZZL 9, ZZAL 8.

Importance (split gain of PM's 202612 boosters, TRAIN.md): the 28 CED / Barra / dsod-fed columns carry 26.6 /
23.5 / 11.6 / 12.2 % of the gain in s1..s4 (every one used in every session); s3 / s4 are led by zzro2 in every
fit. In our own dry-run training the top gain was zzeu2, zzel.a, zzro2.a, zzeu, zzbt.b / zzef.

### Our definition

- A feature is a term output defined on exchange time and on the order / trade / snapshot content, with one
  receive clock per host used only for ordering; no vendor field names. The term definitions live in
  factors/*.md and samplers.md.
- Score a row on every snapshot whose traded amount or best-level sizes changed (the purpose: score on
  information, skip repeated snapshots). Keep float32 at the model boundary (cheap, harmless).
- Start-of-day constants (risk exposures, specific risk, adjusted prior prices, free float, prior-day bars) come
  from our own CED / Barra store (research/ced), one date-partitioned table per dataset.
- Feature set: start from PM's 209 so the reproduction can be graded; later pruning is a model decision, judged by
  retrain, not by single-column IC.

### PM artefacts

| artefact | copy for verification | ours |
|---|---|---|
| the 26-65 quote-only rows PM scores by an unknown rule | yes (row oracle in grading) | drop: score by the stated rule |
| SH snapshot holding L3 records that arrive after it (zzal, zzwa, zzxc) | yes (CRUCIBLE_SNAP_HOLD) | decide per source: a snapshot sees the events with exchange time before it |
| receive-time stamps at the open, 13:00 ring restart (zzho zzyg zzfe zzeu zzwj) | yes | define on exchange time; restart rule stated per family |
| prior-day tables built for HS300 only on PM's research hosts | -- | build tables for the whole training universe (else ~60 table-fed columns are constant defaults off HS300) |
| ex-rights handling of price-channel terms (zzeg, zzeg2) | best variant only (EX_RIGHTS.md) | rescale prior prices by the adjustment factor |
| float32 cast at predict | yes | keep |

### Verification

- Against PM: per column, float32(ours) == PM's captured input on the shared rows; golden columns frozen per day
  (research/pm_daily/golden_check.py).
- Second source: run the engine on feitu and on DataYes for the same days (both exist 0901-1113) and compare
  feature distributions and, better, the alpha of one fixed model on each.

## 2. Model

### Purpose

Map the 209 inputs of one snapshot to one number: the expected short-horizon forward return of that stock,
in the units the strategy thresholds on. Split by time of day because the open, the first half hour and the close
behave differently and have very different row counts.

### PM's implementation

- Files: `models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt`, plain LightGBM v3 text,
  `objective=regression` (plain L2), 209 features `Column_0 ..`, exactly 2,000 trees in every file. One parameter
  block in all 36 files apart from six seed keys (research/pm_factors/pm_lgb_params.json): learning rate .03,
  bagging .9, `num_iterations` 3000 of which 2000 trees are saved.
- Sessions by exchange time of day: s1 before 09:40, s2 before 10:00, s3 before 14:30, s4 to the close; a row
  exactly at a cut belongs to the earlier session; each session model trained on its own rows only. cfg
  `sampler.eHms` switches the sub-model (4 strings; parse open).
- Three fits per session; alpha = mean of the row's 3 session fits (cfg `regressors[].models[].w`; weight 1/3
  confirmed from PM's rows). fit1 and fit3 are the same training run (same rows and seeds, differ only through
  thread non-determinism: single-fit pearson .95-.99); fit2 differs in its seeds and row sample.
- Generations: three distinct fits (2026-08-02 for months 202509-202604; 09-04 for 202601.updated and
  202605-202608; 10-22 for 202609-202612). Month folders are links; the December model is the 10-22 fit.
- Output: column `alpha` (cfg `colName`; an `alpha.1` also exists, meaning open), written to alpha.parquet and sent
  by libregression in an 88-byte signal_v1 frame (prediction only, no trading decision).
- Training data (read from the boosters, TRAIN.md / STATUS.md 4): unbagged rows per session for the 10-22 fit
  ~59.1 / 56.9 / 50.6 / 49.6 M (s1..s4), near equal despite very different session lengths, so each session is
  sampled to a similar size. The s1 counts fit the 9-index union (~3,950 names) over a ROLLING window of 63
  trading days (08-02, 09-04 fits) and 75 days (10-22 fit, about 07-01 .. 10-21). The user states PM trains
  mostly on all feitu v3 data, not on HS300 / DataYes only.
- Label: unknown (PM's training config and program are not available, user 12-15). What the boosters and
  retrains say: a fraction (not bp), near zero mean, its leaf-weighted scale nearly flat across sessions; a
  retrain on PM's own inputs prefers a VOLUME-CLOCK forward VWAP return over fixed-time ones, with the best
  horizon differing by session (s1 / s2 short, s3 / s4 long); the 12-17 out-of-sample calibration favours a RAW
  (not z-scored, not vol-normalized) short forward return. Short fixed-time mid vs session-growing volume-clock
  VWAP is not split yet.
- Our predict parity on PM's captured rows: p50 |d| 1.5e-14, max 2e-13 (LightGBM v3 vs v4; parked).

### Our definition

- Same shape: 4 sessions by exchange time, cuts as above, N fits per session averaged. Make the N fits genuinely
  different (distinct seeds and row draws); a duplicate fit adds nothing.
- Label (working, until a retrain settles it): forward VWAP over a volume-clock horizon divided by the mid at t,
  minus 1, capped at 14:57 (no closing auction), one rule written per session (`fwd_vwap_return` with
  `horizon_turnover` / `horizon_turnover_k`, labels.py; per-session blocks in tk5m_chain.toml). A volume clock is
  source-independent: it needs only trades, which every L3 vendor carries.
- Training set: the broad-index union per day (build_members.py from our CED index weights), a rolling window, a
  per-session row cap with a seeded draw, rows sampled by the same scoring rule as live.
- Fixed tree count (no early stopping), as PM; the count is a config key, not a value taken from a metric we do not
  know.

### PM artefacts

| artefact | ours |
|---|---|
| fit1 == fit3 (same run twice) | drop: three distinct fits |
| 2000 trees saved of 3000 by an unknown rule | a stated fixed count, chosen on a held-out window |
| monthly folders that link one fit | one model per training run, dated by its window end |
| `alpha.1` column | ignore until its meaning is read |
| LightGBM v3 text | v4 reads both; parity 1e-13, irrelevant to trading |

### Verification

- Predict: our predictor on PM's boosters and PM's captured inputs equals PM's alpha to ~1e-13 (done).
- Retrain acceptance (TRAIN.md): statistical, on the 3-fit MEAN, per session: our ensemble vs PM's ensemble,
  judged against how much PM's own averaging tightens its single fits (PM 3-fit mean vs one fit: pearson .993 s1,
  .992 s2, .997 s3, .979-.994 s4 on 1208). Hold out 10-22 onward, as PM's December alpha is out of sample.
- Second source: the same recipe trained on feitu-era days and scored on DataYes days (the graded 1201-1209 are
  DataYes); compare against a feitu-only test.

## 3. Training pipeline

### Built (research/train, tested on synthetic data and on 7 days of PM's captured inputs)

- `train_tk5m.py`: panel + featFile + TOML -> 4 sessions x N fits, PM's parameter block and seeds, manifest.
- `predict_tk5m.py`: our or PM's model folder + panel -> alpha parquet in PM's shape.
- `labels.py`: registry (`fwd_return`, `fwd_mean_return`, `fwd_vwap_return`, `fwd_return_xs`) with price, horizon in
  seconds / rows / turnover, units, clip, clock (trading / session), day end, staleness, index hedge, and post-steps
  `vol_norm` / `winsor_mad`; forward values by search, never a row shift.
- `build_members.py`: per-day (date, sid) membership of the nine-index union; `[sample] members` filters on it.
- `tk5m_chain.toml`: full-scale config for our engine's day chain (per-session labels and subsample).
- research/engine/sod.py reads our CED store (`CRUCIBLE_CED_STORE`), so the 28 CED / Barra columns are engine
  outputs.
- Dry run (our chain 0901-1030 train, 1102-1130 test, HS300, CED-free, 300 trees): Nov corr(pred, label) s1 .344,
  s2 .400, s3 .293, s4 .375; our matrices train as well as PM's captured inputs in all four sessions.

### Known about PM's training

Session split and cut rule, 3 fits and their seeds, the parameter block, 2000 trees, bagging .9, near-equal
per-session row counts, rolling 63 / 75-day windows, the 9-index universe, mostly feitu v3 data.

### Unknown

Label (price, horizon, normalization, per-session or shared); the per-session sampling rule; exact window dates;
sample filters; the 2000-of-3000 tree selection; whether PM's prior-day tables covered the whole universe.

### To build before an independent training run

1. Panel builder: join the label inputs (mid, cumulative turnover / amount, index price if hedged) to the engine
   matrix (`columns.*` names to be checked against the intranet panel).
2. Ticks for the window on the union: the lake has feitu stamps 0901-1113 only; ~0601-0831 must come from the
   feitu v3 TDF decode (tickaudit); BJ names have no tick source (~1.2 %).
3. Day chain: chain B cold-started 0601 through 0831, then chain A rerun on its state (TRAIN.md "Source rule").
4. Prior-day tables for every union name over the window (build_hstats.py / samplers.md builders).
5. CED / Barra for the window from research/ced; a 1min_src builder from the lake (ZZZL / ZZJA minutes).
6. Label decision by retrain arbiter, then the full run, then the acceptance above.

State: lane D (learn PM's training) was dropped on 12-17 by the user: factors, samplers and alpha come first.

## 4. Open questions

- The 209-column list: settled for zzow (3d4df47): PM's featFile models/lgb_fn_v1_209_cte.csv has zzow2 and no
  zzow, matching the reconstruction; the full featFile is still to be compared column by column.
- PM's label: price (mid / last / VWAP), horizon (time or volume clock, size, per session or shared), normalization,
  clip, day end. Only a retrain arbitrates; the fixed-mid vs volume-clock VWAP split is open.
- Per-session sampling: how the near-equal row counts are drawn (cap, ratio, by time bin); whether the cfg
  `ratios` per-time-bin sampler (off in production) is the training-time sampler.
- Window and universe per fit: exact dates; whether "mostly all feitu v3" means a wider set than the 9-index union.
- Tree count: why 2000 of `num_iterations` 3000; which metric (custom) chose it.
- Whether PM's training-time prior-day tables and CED inputs existed for non-HS300 names (else ~60 columns were
  constant there in PM's own training too).
- `alpha.1`, and the `eHms` string parse.
- What retraining cadence we want: PM refit three times in ~3 months with a growing window (63 -> 75 days).
- Which quote-only snapshots PM also scores (26-65 a day) and whether training rows follow the same rule.
