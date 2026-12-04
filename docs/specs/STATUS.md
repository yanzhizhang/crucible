# PM alpha reproduction: status per term (sections are dated; latest update 2026-12-04)

## 2026-12-04 update -- current state, read this first
Sections below are dated logs; where they disagree with this block, this block and docs/specs/SCOREBOARD.md win.
- Graded days: 1202, 1203, 1204. Truth = PM's LightGBM-input capture (research/pm_capture), graded per column against
  the engine on the same rings, mirror and seed. `engine --grade` writes grade_<D>.tsv itself (7545c0e); since 4e0c19a it
  has exact, close, pearson and spearman per column (rows where both are finite).
- 1203 vs 1202: >= .999 exact 25 -> 25, >= .9 46 -> 49; fixes hold on a second day. 1204 (third day, day-chain rings):
  exact >= .999 29 / 209, >= .9 55, mean exact .4422; pearson >= .999 81. PM's replay of 1204 is deterministic.
- Category 1 (output-exact) is no longer empty: see SCOREBOARD.md for the per-column list.
- Built since the 12-03 "not built" list: zzfb (index amount input, 399300 only by default), zzpk (slots 5 / 7, loadCp
  seed from the .jz), zzab / zzab2 (px = last price), zzhj (v[k] from yesterday's .jz), zzop a..g, zzja (H solved), zzsa,
  zzeg (PM slots 5 / 7). Still without output on 1204: 16 columns (nan); per the 12-03 list this includes zzqo.a..d / f,
  zzmo, zzlf, zzvx.a (not rechecked one by one).
- 12-04 fixes: zzeu sides swapped (V1 = ask qty) -> .9995; zzbo.c = b - a (pearson +.98); zzsa .957-.976 (misses =
  1 float32 ulp); zzqf window drop rule; zzop order lookup after the fill; carried Ema restart at the term's half-life
  (carry_time hl, empirical best fit, PM's restore code still unread).
- Open: zzfb.b (second index unproven, registry 1b7e10 to read); zzbo.a (morning-only scale gap, a double-clock call in
  ZZBO slot 5, fix under test); zzeg (needs chan.bin: always run with --lake; one more drop to bisect); the "shape right,
  numbers off" set (zzko, zzal, zzwa.a, zzpk, zzab, zzdw, zzav, zzrb, zzgh.b) is stable across the three days, so it is
  formula detail, possibly a shared helper; the ~28.5k extra in-session rows (M4).
- Daily inputs, the seed / answer identity (sod/<D>.jz = end of D-1) and the data-error table: docs/PM_DAILY_PIPELINE.md.
  PM's end-of-day .jz is written by an upstream evening job (S9) and a replay's dumpCpFile writes the state as loaded
  (S8), so a replay cannot yet produce PM's end of D.

Ground truth: 97 /work/pmrun/20261127/out_r1/alpha.parquet. This is PM's own runtime replaying 1127 from the DataYes shm rings. It matches PM's live alpha at corr 0.9856, 98.4% of rows within 1e-4; the residual comes from the stand-in barra files (1126 used for 1127).
Model: 4 sub-models by session (s1 to 09:40, s2 to 10:00, s3 to 14:30, s4 to 15:00), each the mean of 3 fits (livev1_fit1-3, w 1/3); 209 input columns named `<cfg term>.<output>`.
Scoreboard (1119, vs QD's 224 alpha, rB_zzelop): per-session corr s1 .200 / s2 .277 / s3 .336 / s4 .394. s1 has a +0.0023 level bias, about 2/3 of it from unassigned columns (rC pred_contrib).

State check, corrected (engine 89c588d; seed = PM's end of D-1, reference = PM's live end of D; seed_probe/<D>.jz is named by END day, prodfiles sod/<D>.jz = start of D = end of D-1). 1126 on tickaudit's lake (DataYes), 1119 on PM's .mp feed recording (close to, not identical with, PM's production feed). Share of 300 stocks within 1e-6 / 1e-3:
- matches: zzxo (1.000 both days), zzhj (.998), zzjb / zzjb2 (1.000 lake; .88-.94 on the .mp cache = feed), zzfb (1.000 on PM's feed; .333 on the lake, which lacks its index input).
- feed-level (all keys within 1e-3 on the PM-feed day): zzab2, zzeb, zzpk, zzup, zzvx, zzmh, zzqj, zzba (SH .67 on the lake, 1.000 on PM's feed).
- real gaps (same pattern on both days and feeds): zztx (SH .37-.39 / SZ .74-.75), zzvm (SH .62-.72 / SZ .91-.97), zzbd (.61-.77; drSumS / drSumT not produced), zzui (~.91), zzeg (high / low / span exact, rEma wrong), zzxu (.75), zzgh / zzgh2 (.96 / .93). Trade-clock wgt PM / ours ~1.005 SH, 1.0007 SZ, explained by receive latency, not event count: PM's zztx.r.t sits 1.4-9.4 s after 15:00 (never exactly 15:00:00), ours later in the tail (1126 SH median 5.3 vs 7.6 s), i.e. PM stamps by its own receive time and got the closing burst sooner and more compressed (less decay). To confirm on 1127 with PM's own ring feed against 224's end-of-1127 dcp (97 prodfiles_224/h/HS300/p1_intrading_dcp/20261127.jz, md5 3fd3b390).
- not comparable: zzcb (not produced); ZZOP, ZZZL, ZZEL not in the engine.
- replay 2's dump.jz (/work/pmrun/20261127/out) = the LOADED state (end of 1126), not end of 1127: no PM end-of-1127 reference on 97.

## Verification categories (2026-12-02) -- read this first
A class is "bit-exact" ONLY when its model columns equal PM's own per-column values, row by row. PM's live alpha holds no
feature columns and PM's .jz holds internal state, not outputs, so today NO column has been graded at the output level.

| category | meaning | classes |
| --- | --- | --- |
| 1. bit-exact (output) | our 209-column values == PM's, graded per row | none on 12-02; since 12-03 graded per column from the capture (1202 / 1203 / 1204), list in SCOREBOARD.md |
| 2. state-exact (end of day) | our end-of-day state == PM's .jz state | zzxo, zzjb / zzjb2 (lake), zzfb (PM feed); zzhj .998 |
| 3. decoded + in engine, ungraded (group C, and group B / A as crucible adds them) | spec complete, coded, checked only against our own Python ports / hand-worked cases | per crucible: ZZXU, ZZJX, ZZSF, ZZGH, ZZDW, ZZXO, ZZIE, ZZXC, ZZPP, ZZHI, ZZAG, ZZAA, ZZBA, ZZEG, ZZCB, ZZUP, ZZRO, ZZQF, ZZPE / ZZEL / ZZOP (start-of-day), zzjb / zzhj / zzmh / zzab2 / zzeb / zzvm |
| 4. decoded, not in engine yet (group B remainder) | spec complete, not coded | see crucible's group-B list (ZZZL, ZZWA, ZZAL, ZZFB, ZZSA, ...) |
| 5. group A still open | spec has open items | ZZBT, ZZPZ, ZZRI (a, dir), ZZJA (H), ZZKO (bin reset), ZZFQ, ZZBO, ZZRG, ZZWJ, ZZHO, ZZOW, ZZYG, ZZHK, ZZTS, ZZOR, ZZEF, ZZBS, ZZHX, ZZWF, ZZSO, ZZRB, ZZOE, ZZZS |
Group A closed 2026-12-02 (specs complete, now category 3 or 4): ZZXU, ZZJX, ZZSF, ZZDW, ZZXO, ZZUC, ZZGH (seeded runs).
2026-12-04 update: categories 3-5 are superseded by the per-column grade (SCOREBOARD.md). Of category 4, ZZZL, ZZWA, ZZAL,
ZZFB and ZZSA are now in the engine and graded; ZZJA's H is solved (629dd1d) and ZZBO's c = b - a (1b621b7).
Moving anything into category 1 requires the per-column truth: a replay of PM's runtime on 97 that records its LightGBM input
rows, then research/pm_capture/grade.py against our matrix for the same day and inputs.

## Alpha grid and references (2026-12-01)
- PM's live alpha (224 /tmp/o/sig/<D>/alpha.parquet; 97 copies in crucible_data/from224/<D> for 1117-1120, 1123, 1126, 1130) holds only sid, date,
  src_epoch, rec_epoch and alpha: no feature columns. 1119 has 1,364,989 rows and 300 sids, with about 4550 rows per sid, i.e. one row
  per L2 snapshot (event-driven, not a fixed grid). src_epoch is the exchange second (09:30:00 .. 14:56:59 CST); rec_epoch is
  0.6 s later on average (max 2.3 s). So PM's sampling grid = every snapshot in the window, keyed (sid, src_epoch).
- Per-term references are therefore only the .jz end states. The sampler's "debug" branch (0x157080 / 0x157370) is the
  logger-sink setup ("stderr" or a file), not a feature dump.
- Bit-exact targets once the 209 columns are covered (97's rings are the same feed as 224's, so no ring copies are needed):
  1126 = alpha + seed_probe .jz + engine run (best); 1130 = alpha (+ 224 end-of-day dcp if pulled; engine via the lake if it has the day);
  1117-1120, 1123 = alpha only.
- 1130 sandbox replay of PM's runtime (2026-12-01, 97 rings still holding 11-30, seed = end of 1127, real barra 1130, all hstats):
  1,406,900 rows = 224 live, all joined on (sid, src_epoch). 96.95% bit-identical, 98.14% within 1e-6, 99.95% within 1e-4; corr 0.99988,
  max 2.3e-3. Mismatch share s1 15.8% / s2 5.0% / s3 2.4% / s4 1.2%, starting at 09:30 on all sids and fading: a decaying state
  difference (likely live receive-time stamping of the time-decayed averages), not an input difference. So a replay done before
  the rings flip is a valid truth source for a day's alpha. PM's cfg has dumpCpFile "" (empty), so the replay writes no end state.
- dumpCpFile (init 0x1528aa..0x152aeb) is the policy-level checkpoint path; init only creates its parent directory. Per-term
  "dumpCp" / "loadCp" flags are the checkpoint pair, and the checkpoint is the .jz we already parse. Nothing new for bit-exactness
  (the slot-12 write body was not traced).

## Spec coverage (2026-11-30)
Spec files in this folder, by the relay's grading (complete = every output formula and binding read; partial = open items listed
in the spec):
- complete: ZZQF, ZZWA, ZZYJ, ZZHI, ZZZL, ZZOP, ZZMH, ZZAL, ZZRO, ZZQO, ZZAG, ZZXT, ZZPP, ZZPE, ZZIE, ZZXC, ZZLK, ZZAV, ZZKP,
  ZZMO, ZZLF, ZZHT, ZZFE, ZZEU, ZZAA, ZZAB, ZZVM.
- partial: ZZWJ, ZZSA, ZZJX, ZZUC, ZZRI, ZZYG, ZZSO, ZZRB, ZZDW, ZZHX, ZZEF, ZZBS, ZZOR, ZZHO, ZZBO, ZZFQ, ZZSF, ZZXU, ZZGH, ZZBT.
- in progress: ZZPZ (slot 7, 1382 rows).
- no spec file here yet (model-column classes; some decoded in docs/reports_97 or in the engine): ZZJB, ZZHJ, ZZEG, ZZFB, ZZEL,
  ZZPK, ZZUP, ZZVX, ZZXO, ZZBA, ZZCB, ZZTS, ZZKO, ZZJA, ZZHK, ZZZS, ZZWF, ZZRG, ZZOW, ZZOE.
Coded in the engine: ZZQF (outputs), plus the state of the "exact" rows in the table below. Engine infrastructure still needed for the
matrix: full-depth price book and order-queue book (with arrival times), prior-day table readers (ZZDS / ZZMS / ZZWA / ZZUG / ZZVC /
ZZQI / ZZAL / ZZXC samplerS, CED SOD), lgbpred against out_r1. Done 2026-12-01: PM's alpha grid + the matrix writer
(`run_cpp.py --matrix <featFile>` -> matrix_<D>.parquet keyed (sid, src_epoch), one row per snapshot with exchange time
09:30:00 .. 14:56:59, featFile order, NaN for a column the engine has no key of that exact name; coverage_<D>.tsv per column).
Coverage by exact name on 1126 (97, gain_share over the 12 tk5m/202611 files): 34 of 209 columns, 11.79% of gain.
Start-of-day constants (2026-12-01): `research/engine/sod.py` reads PM's own prod layout with {D} = the trading day (sod naming)
-- CEDxr4d/sod/barra/{D}_stats.nc, hstats/sod/HS300/{ZZSQ,ZZDS}/{D}/samplerS.nc -- into sod.bin; engine `--sod` (run_cpp
`--sod-prod <prod root>`) adds one column per key, 0 while the trading clock is <= 0 (slot 8), NaN for a stock not in the file.
Keys: zzpe.a..e (spec), zzel.a = ZZDS msr / zzel.b = barra SRisk (guessed: pm_factors/decoded.py has them swapped), zzop.h/i/j =
ZZSQ ab / a / b (guessed: the I index is open), zzzl.beta = PBeta (ZZZL input). Not covered by this loader: ZZZL's refs (stsfile
daily dict + ret_adj chain) and its live index feed (399300.SZ, not in the lake's events), ZZOP a..g (order ids / ages, step 3),
ZZRO (per-level book, step 3, not a start-of-day input).
Order-level book (2026-12-01): `research/engine/cpp/hob.hpp`, one per stock in `tape::book`, rebuilt from the lake's tick
streams (lake.py now exports order numbers: trade f2/f3 = buy/sell order, order f2 = own number, f3 1 add / 2 delete, f4 SZ
ordType 1 market / 2 limit / 3 best-own; SZ cancel f2). Full depth, FIFO queue per level, each order's arrival (trading clock
of local receipt + exchange second). Entry / matching rules ported from tickaudit FastBook (SH A/D/T; SZ limit, floating
market, best-own; price-cage hold in continuous trading). A fill or delete that sorts before its own order (same receive
stamp, the event sort puts kind before sequence) is kept as a debt and applied when the order arrives. Not modelled: SH
instrument status ticks (all stocks taken as trading). Open for the families: which clock PM's order time o+0x10 is (ZZYJ).
Built on it: ZZRO (families/zzro.hpp; terms from <name>.hl / <name>.lvlId; guessed: level f0 = qty, f1 = price). Next on the
book: ZZYJ (needs ZZUG samplerS), ZZAG, ZZIE, ZZLK, ZZXT, ZZAL, ZZWA, ZZHI, ZZAA.
Slot-7 outputs on existing engine state (2026-12-02, main.cpp): zzba = mean(zzba.r) / mean(zzba.p) with ZZBA.md's fallbacks;
zzeg = channel mid / mean(zzeg.c.rEma|c0), the mid when the mean is 0 / NaN / unweighted (NaN when a stock has no
previous-days channel: PM may hold 0 there, unchecked); zzcb = mean of the decoded zzcb.r; zzup = mean(zzup.pf) /
mean(zzup.ps) (guessed orientation, from the earlier fit). Not added, member mapping / constants open: ZZVX, ZZPK, ZZHJ
(acc1 vs acc2), ZZJB (thresholds, 17ca20), ZZFB (17b8f8, index input), ZZAB (reference R / R2), zzeg2 (second term).
Book families (2026-12-02, families/zzag.hpp): ZZAG (terms from <name>.lvlId; outputs a..f) and ZZAA (zzaa.a / zzaa.b from
the book's cancel totals, hob::cancel). Ages in exchange seconds (now = the stock's latest event, order time = its record).
Guessed, per the specs' open items: side A = bids; a / b / c = young / mid / old; ZZAG's weighted set = qty-weighted moments
of side A; ZZAA = all-day sums, buy minus sell, cancels counted at any time of day.
1202 on 97 (2026-12-02, engine_1202m, no SOD): every PM row (1,382,113) is in ours, none PM-only; ours had 72,368 more:
43,840 stamped in the lunch break (now excluded: no row for exchange seconds [11:30:00, 13:00:00)) and ~28.5k in-session
snapshots PM does not score (cause open). 40 / 209 built, gain share 0.178 on tk5m/202612.
ZZPE: PM's rodata names STREVRS (7 chars: next string 8 bytes on), but 224's barra _exp.nc has STREVRSL / LTREVRSL, so PM's
lookup misses and zzpe.a keeps its initial 0; sod.py reproduces that (any missing ZZPE name -> 0). PM's not-found branch
(136230) is unread: a short asm lookup. freeshare (ZZWA FS) comes from CEDxr4d/daily/{D}_SOD.nc, which holds day D itself.
Prior-day time tables (2026-12-02): sod.py load_tables / write_tables -> tab.bin (hstats samplerS cubes ZZWA, ZZMS, ZZAL,
ZZQI, ZZUG, ZZVC, ZZDS; I labels local 'HH:MM:SS' -> seconds of day), engine --tab (run_cpp --sod-prod writes and passes it),
cpp/daytab.hpp: the last row with label <= now (a repeated label -> its later copy), row 0 before the first label, NaN for a
stock not in the file. "now" = the stock's latest exchange second (guessed; 0x136170's time argument is unread).
ZZAL (families/zzal.hpp, key zzal.hl): outputs a..h from slot 5's full-depth book sums and the ZZAL / ZZDS tables; guessed:
side 1 = bids, slot 5 gated like ZZRO (in session, clock > 0).
ZZHI / ZZPP (families/zzhi.hpp, terms from <name>.lvlId): ZZHI a..l = book order-size means / int medians (asks, bids,
both) over ZZVC's same-bin fields, the dispersions being yesterday's whole-day means of cd / c / d, clipped to [-10, 10].
ZZPP a..f = order counts in the first lvlId levels vs ZZQI. Guessed: order size = remaining qty in 100-share lots; ZZPP's
per-level int = order count, side A = bids, F0..F5 = ZZQI ab, a, b, cd, c, d (ZZPP.md open 1).
Still waiting on cfg / asm: ZZYJ (its spec names ZZUG fields m / s, but 224's ZZUG has ab a b cd c d; ZZQI has s / m: which
ptdata?), ZZIE / ZZLK (field bindings), ZZXT (mode), ZZXC (field bindings; ZZXC cube not yet listed), ZZQO (record lists),
ZZWA (rolling buffer, bindings).
ZZXU as decoded (families/zzxu_pm.hpp, outputs zzxu.a / zzxu.b; cfg zzxu.hl / zzxu.tm, defaults 300 / 3): SuperTrend on (H+L)/2,
seeded from yesterday's slot-12 save via seed.bin (run_cpp writes it from --prev: keys zzxu.p.{sum,wgt,t}, zzxu.a.{sum,wgt,t},
zzxu.high / low / lower / upper / last / dir -- the .jz key names are assumed, to confirm on 97). Checked in WSL against an
independent Python port of the spec: 5096 values, seeded and unseeded, exact. Index snapshots (399300) now reach the engine
as event kind 4 (lake merged szse_index), for ZZZL.
ZZYJ / ZZLK (families/zzyj.hpp): cfg ptdata of zzyj* / zzxt* / zzlk* = hstats ZZUG/<D>/samplerSS.nc (a daily cube, V ab cd s m
a c b d; table ZZUGSS). ZZYJ a..d = per-side resting-age sums (all / below s / inside / above m) over the first lvlId levels,
ask - bid imbalance; ZZLK = order counts inside [s, m], bid - ask. Guessed: ages in exchange seconds; ZZLK's fields taken
as ZZYJ's s / m. Without the table (or a stock missing from it) both output 0; ZZYJ's EMA-band fallback is not built.
ZZXC's cube (V q, n; 5-min) is loaded but ZZXC is not built: its per-interval sums reset after every output call.
ZZJX / ZZSF (families/zzjx.hpp; keys zzjx*.blen / .qbt, zzsf.hl), from the relay's closed specs (661ee5a): ZZJX's history
append (faba0, in PM's output call) runs on every snapshot of the scored-row window, which equals PM only if PM scores
exactly those snapshots (the open ~28.5k extra rows); bins = ceil(14400 / blen). ZZSF c / d = EMA means of the cancelled
order's distance from the best ask / bid, the best read after the order left the book (hob::cancel -> on_cancel_hit).
Checked in WSL: ZZJX vs an independent Python port (3972 values) exact; ZZSF on a hand-worked book exact.
97 confirmed (2026-12-02): the 1130 .jz zzxu keys are exactly the names seed.bin uses; 399300 is in the lake on 1202
(merged szse_index, 4562 rows, 08:55:33-15:39:33).
ZZGH slot 7 (families/zzgh.hpp: zzgh.a / .b, zzgh2.a / .b), from the relay's spec bd316b8: m completed bins, A / B = mean
buy / sell trade amount over the last m bins, a = x, b = 25m + 5c + T[m]; T and the offset seeded from yesterday's
zzgh*.c.0..c.nb (seed.bin, PM .jz keys). Guessed: 0x133ca0's window = the m bins ending at the latest bin with a trade,
empty bins counting 0. B1 / B2 = the engine's existing per-bin buy / sell amounts (their day-end codes ~97% / 93% of PM's).
Checked in WSL vs a Python port (11104 values, seeded and unseeded) exact.
Update (relay asm read, 3cd49ad): 0x133ca0 copies bins [start, end) by index; ZZGH uses [0, m) -- the engine now does. The
sampler 0x133d50 keeps the LAST value pushed per bin and forward-fills skipped bins; the engine's ZZGH bins stay per-bin
trade-amount sums with 0 for a no-trade bin (open point if zzgh.b disagrees on 97).
ZZDW (families/zzdw.hpp, keys zzdw.hl / .blen; ZZHL cube 'n'): once per bin, EMA of (resting bid order count - n), cbrt.
ZZXO (families/zzxo.hpp, output zzxo): -(sum i x_i) / (sum x_i) over the last n 10-s snapshot-price bins, -0.0 on a zero
sum, window completed with yesterday's zzxo.r.* tail (seed.bin). Guessed: w = 10 s, n = cfg zzxo.blen (default 30), the
sentinel flag from cfg zzxo.dump. Both checked in WSL (ZZDW hand-worked, ZZXO vs a Python port, 2009 values) exact.
Relay asm (2026-12-02): ZZPP's ZZQI fields are ab, a, b, cd, c, d (the guess, now confirmed). ZZXO: n = 30 hard-coded, cfg blen
= the bin width w (the engine now reads it), the sentinel flag is never set. ZZXC F1 / F2 = q / n; ZZQO f = q; ZZIE Hi = m, Lo = s
(both confirmed); ZZLK (ctor fbc40): lo = [0x108] = day mean of 'm', hi = [0x110] = day mean of 's' of yesterday's ZZUG
samplerSS ([0x148] = mean of 'ab', its NaN test = absent stock) -- the engine's earlier s / m guess was the wrong way round, fixed.
ZZIE (families/zzie.hpp: zzie*.a..c, ptb = qty weights) and ZZXC (zzxc.a..f; interval reset on each scored-window snapshot,
as ZZJX; e = (Ab - As) / F1 guessed). Checked in WSL on hand-worked books / trades: exact.
Standard (user, 2026-12-02): a column is good only if bit-exact vs PM's own values, or close with a sound stated reason;
everything else is explored to the end. WSL ports / hand cases only prove code == reading. Column truth: research/pm_capture
(LD_PRELOAD shim on LightGBM's public single-row predict API in the sandboxed PM replay; grade.py -> grade_<D>.tsv).
ACCEPTANCE (user, 2026-12-03, "按照这个做"), both must pass before calling the reproduction right:
 (1) final per-column verdict: PM's LightGBM-input capture on 97 graded row by row against our matrix (pm_capture/grade.py,
     same day, same inputs: the engine reads the same shm rings via run_cpp --rings and the same prod mirror / seed);
 (2) overall acceptance: with all 209 columns built, our alpha vs PM's on the same replayed day reaches the PM-replay
     baseline (1130: PM's own replay matched live 96.95 % bit-identical, the residual early in the session and decaying).
Statistics for "how sure": 0 mismatches over n rows bounds a column's error rate at confidence c by (1-p)^n >= 1-c (one day =
1.38M rows -> < 6.7e-6 at 99.99 %); coverage needs several capture days chosen for variety (limit / halt / ex-div days).
First capture grade, 1202 (engine on the same rings, run_cpp --rings; 121 / 209 built): no column exact yet. Findings:
 - The capture's values are float32: PM calls LightGBM's PredictForMat with a FLOAT32 matrix (data_type 0 in every capture
   record; the shim widens to f64). The loader and all state stay double (only NcVar::getVar(double*); no float path in the
   per-record state). So the per-column verdict is float32(engine double) == PM, and the start-of-day constants are already
   exact under it. A float32 rounding of the cubes (b338b93) was wrong and is reverted; the final alpha must cast the
   209-column row to float32 before predicting, as PM does.
 - PM's field lookup is EXACT (0x136230 -> 0x8cb60: unordered_map<string, int>::find; a miss is an error). zzpe.a ==
   float32(STREVRSL) on every sample, so ZZPE's name is STREVRSL; "STREVRS" was a misread of the rodata spacing. A short-lived
   prefix rule (b338b93) was reverted in the next commit.
 - Under that verdict: zzfe .997, zzzs.a .948, zzcb .919, zzeg .70, zzro* .6-.88, zzqf* .5-.62, zzmh .33 agree; the rest of
   each is a real logic or input difference.
 - The engine emits 0 on some 09:30:00 rows where PM has a value (zzxc.a, zzqf.*): the output clock at the open is open.
 - The ring feed fixed zzxc.a (.15 -> .998) and moved the zzro columns markedly: feed identity matters.
Grade rings3 (cb60e92: doubles, exact lookup, ring feed, HS300 filter; verdict float32(engine) == PM), 1202: the 9 start-of-
day constants zzpe.a-e (zzpe.a = STREVRSL), zzel.a / b, zzop.i / j are EXACT on every matched row (0.999819 = 1 - 250 /
1382113; 250 PM rows have no engine row). 11 columns >= .999 (also zzvm2 .9997, zzxc.a .9984, zzfe .997); 88 not built.
Open: a shared zero at the open (zzmh / zzxc.a at 09:30:00, zzqf at 09:30:03: engine 0, PM a value -- the output clock),
the 250 missing rows, and every other column's remainder.
ZZOR (families/zzor.hpp, zzor*.a..c), from the relay's closed spec (c34cff6): running mean / sd of today's order prices, zone
counts per side, (asks - bids) / (asks + bids), a = above mean + sd. Open checks for the capture: whether PM's slot 2 sees
SH delete records (the engine's order hook does), and the var <= 0 fallback -- both answered by the relay: sd = sign(var) sqrt|var| (var < 0 inverts the band; var NaN, e.g.
no order yet, puts every order INSIDE via x86 unordered compares, coded !(p > hi)); slot 2 has no record-type filter and SH
deletes most likely go to slot 4 (dispatcher not read), so ZZOR now skips them (tape::order_del). Other families' order
hooks (rules.hpp on_order, ZZAV, ZZKP, ZZXT / ZZYJ slot 2 ...) still see SH deletes: one dispatcher read decides them all.
ZZRG / ZZZS (families/zzrg.hpp; zzrg, zzzs.a / .b; cfg zzrg.hl / zzzs.hl), from the closed specs (ce55a56c): ZZRG = ssqrt of
the EMA of (mid - EMA(mid))^2 in price units; ZZZS R = EMA(p - open) / EMA(H - L) on the RAW snapshot high / low / open
(tape::raw_hi / raw_lo / raw_op; a stored 0 is replaced by the next value). zzzs has cfg loadCp, but the
1130 dcp .jz holds NO zzzs keys (7498 keys per stock, none zzzs): nothing is carried, the engine starts it empty (slot 12
not paged; the .jz is the ground truth here). Checked in WSL vs Python ports: 5844 values exact. Checked in
WSL on a hand-worked book: exact. Relay cfg facts (2026-12-02): zzri / zzow dir = 's' / 'ns' (strings matched by 0x1441d0);
zzpz and zzwj have no cfg keys (hard-coded windows); ZZSO [0x198] = ZZDS 'vr'.
Decision logic: LOGIC_CONFIG.md (the order logic is PM's runS plugin, decode under way).

Notes column updated 2026-12-04 with exact shares from the capture grades.
Legend: **exact** = matches PM to feed precision; **spec** = decoded from the asm, spec in this folder; **partial** = state or skeleton decoded, members open; **open** = not decoded yet.

| term / type | state | output (model columns) | notes |
|---|---|---|---|
| ZZJB / zzjb, zzjb2 | exact (948 / 1422 slots) | coded: zzjb.b / zzjb2.b = out[1] = last / pre_close - 1 (6855f3a) | 12-04: exact .898 (1202) / .914 (1203), not yet bit-exact |
| ZZHJ / zzhj | exact (zzhj.c, zzhj.p) | coded from slot 7; v[k] = yesterday's .jz zzhj.c.* (d9dce11) | 12-04: exact .454 (1202), shape right / numbers off |
| ZZGH / zzgh, zzgh2 | ~97% / 93% slot codes (trade set) | partial: zzgh.b = 25k + 5b + code, x = imbalance - [+0xf8] | 12-04: slot 7 out order read, no swap; zzgh.b exact ~.10 on all three days; miss in m / c / the T index |
| ZZMH / zzmh | exact (hm, zzmh.r hl 10) | coded: sqrt(mean((s dd)^2) / m), m = private const zzmh.m (3), s = 2 | ZZMH.md; 12-04: exact .334 (1202) / .366 (1203) |
| ZZOP / zzop | built a..g (75aca68) + i / j constants | spec: 10 outputs; i / j = ZZSQ priors a / b (h unused by the model) | 12-04: zzop.i / j exact; zzop.a .235, zzop2.b .155 (lookup after the fill) |
| ZZEL / zzel | constants | spec: zzel.a = ZZDS msr, zzel.b = barra SRisk (T-1) | 12-04: zzel.a / b exact on every matched row |
| ZZZL / zzzl, zzzl2 | built (fe8802c) | spec: 9 outputs; model uses zzzl2.c, zzzl2.g, zzzl.f | 12-04: zzzl2.* .9994, zzzl.d / f .9999 (1202) |
| ZZEG, ZZBA, ZZEB, ZZTX, ZZUI, ZZFB, ZZHJ.p | exact or 1e-6 (feed clock) | various; dz_eg / dz_ba from slot 7 | averages at 1e-6 = PM host clock stamp |
| ZZXO, ZZVM | state in engine | coded | 12-04: zzxo .9999, zzvm2 .9999, zzvm .0002 (1202) |
| ZZAG (zzag2.a/c/e/f), ZZBT, ZZAL, ZZSF, ZZWA, ZZSA, ZZPP, ZZUC, ZZJX, ... | in engine | coded, graded | 12-04: per-column grades in SCOREBOARD.md |

Shared start-up inputs (hub loader 146e10): ret_adj from CEDxr4d/daily/<D>_SOD.nc and p1..p3; PBeta from CEDxr4d/sod/barra/<D>_stats.nc; index 399300.SZ for HS300; samplerS (ZZSQ, ZZDS, ...) from hstats/sod; samplerR init_load (ZZAC os, ZZCR ts).
