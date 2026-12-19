# Fitted and inferred constants: what we attribute to PM without having read it

Rule (user): every constant we attribute to PM must be UNDERSTOOD. A constant read from PM's binary or config is
evidence; a constant we FITTED (searched candidates and kept the best) or INFERRED (guessed from names, structure or
one example) is a hypothesis until it is tested. This file lists every row of PARAM_CATALOG.tsv whose `provenance` is
`fitted` or `inferred` and whose `tunable` is not `fixed` (119 rows), says what supports it today, and how to test it.

No config values appear here (cfg values stay "private"). Numbers are code literals or fit results already printed in
the cited specs.

## How the provenance column was filled

Decided from the spec the row's `where` cites; when the spec does not say how a value was obtained, the row is
`unknown`, never promoted.

- read-binary: the family specs (docs/specs/ZZ*.md "Source" / slot sections with addresses and K constants),
  PM_QUIRKS.md (entries require an asm read or a landed grade; a row is read-binary only where the entry or the family
  spec gives the listing), BOOK.md, TABLES.md (LABEL -> TIME), RUN_S_ALG.md ("read function by function from the
  unstripped 2026-12-04 build"), RUN_S_PLUGINS.md (anchors in later builds).
- read-config: a cfg key (kind `cfg`); also facts read directly off PM's production artefacts with no fitting: the
  boosters' parameter block, tree and leaf counts (TRAIN.md "Not known", STATUS.md 4), the hstats file tree and label
  axes (STATIC_INPUTS.md 0, PM_DATA.md 3-5), and engine literals that param_check.hpp verifies equal to the cfg value.
- fitted: the spec says fitted / matched to PM's output / fixed by the grade / chosen by PM's values, or the value is
  the winner of a candidate scan: STATIC_INPUTS.md ("the over-days step is fitted from the files"; "Not found in the
  binary"), RECV_CUT.md, SAMPLERS.md, EX_RIGHTS.md ("Status: fitted from PM's replay output"), TRAIN.md retrain arbiter,
  STATUS.md 4 window, family "Open" items that say "fitted to PM's output", "fixed by the grade", "matched to PM's
  output", "chosen by PM's output".
- inferred: the spec says guessed / assumed / inferred / "most likely", or the value copies a neighbour by analogy.
- ours: engine or builder constants that the spec marks as our own (engine fallbacks, our proxies, our tolerances).
- unknown: engine-only rc keys whose PM key is unread (bts, lhl, decoded.hpp half / step / count, PARAMS.md
  "Engine-only names"), state-only rules marked open, and rows whose spec gives the value without saying how it was
  obtained (the model's scoring window). The engine's private runtime constants equal PM's cfg.json term
  keys one for one (cfg numeric keys all equal); term ctors read their cfg keys through one getter with a built-in default
  (research/pm_daily/scs_loop/termctors.py lists key, default and destination per term).

Note on two rows the user named as examples that are NOT here: the session-gate tails 41550 / 54150 (11:32:30 /
15:02:30) are rodata constants (K 17a9a0 / K 17a9b0, outs.hpp:280), so they are read-binary; PM_QUIRKS 13 / 36
discuss their effect, not their origin.

"Who": local = can be done from this repo alone; 22 = needs data or PM's exec on host 22; 23 / 224 = needs access to
those hosts (through the user / relay). Priority is by impact on the model columns (and, for strategy rows, on
orders): high = feeds many columns, every row, or the label; medium = one family's model column(s) or a whole class
of days; low = state-only keys, seeded-from-PM state, values that already match exactly, or rare cases.

## Summary

| # | row (layer / family / name) | value / form | provenance | priority |
|---|---|---|---|---|
| E1 | sampler / all / over_days_median_N | 22 | fitted | high |
| E2 | sampler / all / recv_cut_offset | 22 ms | fitted | high |
| E3 | factor / COMMON / table.lookback_days | 22 | fitted | high |
| E4 | factor / SHARED / ptdata median window | 22 | fitted | high |
| E5 | factor / COMMON / table.recv_cut | 0.022 s | fitted | high |
| E6 | sampler / all / recv_cut_clock | XTP local receive | fitted | high |
| E7 | sampler / all / over_days_mean_N | 3 | fitted | high |
| E8 | sampler / all / over_days_rule_choice | median vs mean3 per table | fitted | high |
| E9 | factor / COMMON / table.aggregator | median vs mean of 3 | fitted | high |
| E10 | factor / COMMON / scoring.rule | score on amount / bid1 size / ask1 size change | fitted | high |
| E11 | factor / SHARED / scoring rule | same rule | fitted | high |
| E12 | model / features / row_scoring_rule | same rule | fitted | high |
| E13 | sampler / ZZGW / ema_half_life | 300 s | fitted | high |
| E14 | factor / ZZFQ / ZZGW fields | producer hl 300 s | fitted | high |
| E15 | sampler / samplerR / sample_size_ZZAC | about 40 | fitted | high |
| E16 | sampler / samplerR / sample_size_ZZCR | about 100 | fitted | high |
| E17 | model / label / price | VWAP (retrain) | fitted | high |
| E18 | model / label / horizon_clock | volume clock (retrain) | fitted | high |
| E19 | model / label / horizon_size | s1 / s2 ~10 s or 10-50k yuan; s3 / s4 0.5-1M yuan | fitted | high |
| E20 | model / label / normalization | raw | fitted | high |
| E21 | model / training / window_length | 63 / 75 days | fitted | high |
| E22 | model / training / universe | 9-index union | fitted | high |
| E23 | strategy / daily / daily_stats_source | ZZDS samplerS of D-1 (med22) | fitted | high |
| E24 | sampler / all / read_moment | cut vs snapshot read | fitted | high |
| E25 | sampler / all / label_side_seek | START vs END labels | fitted | medium |
| E26 | sampler / all / suspended_day_rule | median skips, mean3 counts 0 | fitted | medium |
| E27 | sampler / all / missing_stock_rule | skip | fitted | medium |
| E28 | sampler / all / label_0930 | auction / 0 / day mean | fitted | medium |
| E29 | sampler / all / lunch_late_trade_window | 60 s | fitted | medium |
| E30 | sampler / all / call_period_records | dropped / kept per family | fitted | medium |
| E31 | sampler / all / flow_source | trade stream | fitted | medium |
| E32 | sampler / ZZTS / bins_and_window | 5 min; 14:57; 14:55 | fitted | medium |
| E33 | sampler / ZZTS / aggressor_side | buyer | fitted | medium |
| E34 | sampler / ZZQO / rested_qty_def | add qty / qty less own fills | fitted | medium |
| E35 | sampler / ZZAL / book_sum_def | whole-book amount | fitted | medium |
| E36 | sampler / ZZHL / running_mean | a = 1/k from 09:26 | fitted | medium |
| E37 | sampler / ZZHL / count_scope | whole bid side | fitted | medium |
| E38 | sampler / ZZWA / cross_section_mean | HS300 equal weight | fitted | medium |
| E39 | sampler / ZZWA / free_float_source | CED freeshare | fitted | medium |
| E40 | sampler / ZZGW / blen | 60 | fitted | medium |
| E41 | sampler / ZZUG / count_gate | all day | fitted | medium |
| E42 | sampler / ZZUG / size_counted | full size | fitted | medium |
| E43 | sampler / ZZUG / ss_quantiles | p90 / p50 | fitted | medium |
| E44 | sampler / ZZVC / sd_scope | ddof 0, whole side | fitted | medium |
| E45 | sampler / ZZQI / age_quantiles | p90 / p10 | fitted | medium |
| E46 | sampler / ZZSQ / age_def | per fill | fitted | medium |
| E47 | sampler / ZZDS / over_days_row | 15:00 row | fitted | medium |
| E48 | sampler / ZZDS / hl_cut | 14:57:00 | fitted | medium |
| E49 | sampler / ZZDS / c_def | last price strictly before L | fitted | medium |
| E50 | sampler / ZZDS / spread_window_start | 09:30:00 | fitted | medium |
| E51 | sampler / ZZDS / vr_start | 09:25:00 | fitted | medium |
| E52 | sampler / samplerR / quantile_method | midpoint | fitted | medium |
| E53 | sampler / samplerR / population | all submitted / each order once | fitted | medium |
| E54 | factor / ZZSO / clip | [-5, 5] | fitted | medium |
| E55 | factor / ZZWF / zzcr.thresholds | buy = ab | fitted | medium |
| E56 | factor / ZZHO / depth_form | own-side rank | fitted | medium |
| E57 | factor / ZZSF / reference | opposite best | fitted | medium |
| E58 | factor / ZZSF / floor | 0 | fitted | medium |
| E59 | factor / ZZAA / raw_day_sums | all-day sums, other side = buy | inferred | medium |
| E60 | factor / ZZQO / zzqo.q | med22 of rested qty | fitted | medium |
| E61 | factor / ZZXC / zzxc.q_n | med22 of volume / amount | fitted | medium |
| E62 | factor / ZZXC / output_forms | b / c / d mapping | fitted | medium |
| E63 | factor / ZZTS / zzts.q | med22 of buy amount | fitted | medium |
| E64 | factor / ZZOP / zzsq.prior | mean of 3 days | fitted | medium |
| E65 | factor / ZZEU / sign | (ask - bid) / (ask + bid) | fitted | medium |
| E66 | factor / ZZRO / microprice_form | field mapping from ZZAL | inferred | medium |
| E67 | factor / ZZLF / vr | ZZDS 30-min vr, first row | fitted | medium |
| E68 | factor / ZZIE / zzqi.s_m | mean of 3 days | fitted | medium |
| E69 | factor / ZZLK / zzug.m | p90 | fitted | medium |
| E70 | factor / ZZLK / strict_remaining | remaining > m, strict | fitted | medium |
| E71 | factor / ZZOR / zones | imbalance sign | fitted | medium |
| E72 | factor / ZZXT / band_width | 1 sd, "above m + s" | fitted | medium |
| E73 | factor / ZZYJ / zzug.m_s | p90 / p50 | fitted | medium |
| E74 | factor / ZZDW / zzhl.n | day-so-far mean, mean3 | fitted | medium |
| E75 | factor / SHARED / rescale ratio | pre_close / carried close | fitted | medium |
| E76 | factor / SHARED / detection key | zzxu.last | fitted | medium |
| E77 | factor / SHARED / rescaled key list | key list | fitted | medium |
| E78 | factor / SHARED / channel rescale | chan.bin x r | fitted | medium |
| E79 | factor / SHARED / day-after open channel | double adjustment | fitted | medium |
| E80 | factor / SHARED / prior-bar factor lag | factor of the day before | fitted | medium |
| E81 | factor / ZZSA / high / low source | snapshot day high / low | fitted | medium |
| E82 | factor / ZZSA / output form | (H - r) / r, (L - r) / r | fitted | medium |
| E83 | factor / ZZBA / price Ema half-life | 300 | fitted | medium |
| E84 | factor / ZZBA / range Ema half-life | 300 | fitted | medium |
| E85 | factor / ZZXU / ratchet rule | off-side rewrite | fitted | medium |
| E86 | factor / ZZVX / range series O | output order | fitted | medium |
| E87 | factor / ZZUP / output form | fast over slow | read-binary | settled |
| E88 | factor / ZZRG / deviation scaling | (P - m)^2 / m | fitted | medium |
| E89 | factor / ZZQF / swing list length | 6 entries, 5 outputs | fitted | medium |
| E90 | factor / ZZQF / one-sided quote | present side as mid | fitted | medium |
| E91 | factor / ZZQF / c_k skip | neighbour skipped | fitted | medium |
| E92 | factor / ZZQF / first direction | sign of the second point | inferred | medium |
| E93 | factor / ZZBS / output cadence | first row of a new bin, else 0 | fitted | medium |
| E94 | factor / ZZBS / window bounds | m = k, >= 3 bins | fitted | medium |
| E95 | factor / ZZBT / side inclusion | inclusive | fitted | medium |
| E96 | factor / ZZBT / no-level fallback | lowest price in map | fitted | medium |
| E97 | factor / ZZEG / Ema half-life | 300 | inferred | medium |
| E98 | factor / ZZFQ / touch rule | which records touch a bucket | fitted | medium |
| E99 | factor / SHARED / pre-open byte flags | off | inferred | medium |
| E100 | factor / ZZMH / m | binding | inferred | low |
| E101 | factor / ZZMH / s | binding | inferred | low |
| E102 | sampler / ZZSQ / min_age_cut | 0.1 s candidate | fitted | low |
| E103 | sampler / ZZDS / vr_scale | 240 | fitted | low |
| E104 | sampler / 1min_src / edge_rules | -- | fitted | low |
| E105 | model / label / units | fraction, near zero mean | inferred | low |
| E106 | strategy / trader / fac[i].alpha_dur | key-to-dur mapping | inferred | low |
| E107 | factor / ZZVX / engine fallback hl | 30 | fitted | low |
| E108 | factor / ZZUP / carry | rescaled on ex days | fitted | low |
| E109 | factor / ZZXO / carried tail | 30 marks to 14:57:00 | inferred | low |
| E110 | factor / ZZHJ / reference sample grid | 900; 870; 14190; 16; 474 | fitted | low |
| E111 | factor / ZZFB / denominator indices | 399300; 399905 | fitted | low |
| E112 | factor / ZZGH / trade gate | 34200; 53820 | fitted | low |
| E113 | factor / ZZPE / file | <D>_exp.nc | fitted | low |
| E114 | factor / ZZEL / a source | ZZDS msr | inferred | low |
| E115 | factor / ZZEL / b source | Barra SRisk T-1 | inferred | low |
| E116 | factor / ZZBD / trade hook end | 14550 | inferred | low |
| E117 | factor / ZZTX / input | sell VWAP - buy VWAP | inferred | low |
| E118 | factor / ZZUI / zzui.window / fast / slow | Kaufman | inferred | low |
| E119 | factor / ZZUI / dump grid | 10; 10; 53820 | inferred | low |


---

## High priority

### E1. The 22-day median of the samplerS tables (worked example)
row: sampler / all / over_days_median_N

- Constant: samplerS[D] = median over the 22 TRADING days D-21 .. D (day D included) of a per-(stock, bar) daily value;
  an even count gives the mean of the two middle values; a stock missing from a day is skipped (median of the days
  present). Used by ZZDS, ZZXC, ZZTS, ZZQO, ZZAL, ZZMS (and, under refit, ZZAC / ZZCR / ZZVC); the strategy's
  vr / msr / mb come through ZZDS (E23).
- Current evidence (STATIC_INPUTS.md "The over-days rule", section 1; STATUS.md 3):
  - ZZDS, solved file against file on 64 days of PM's daily sampler.nc and samplerS.nc: bit-exact on every cell of all
    eight fields (ms msr mb vr o h l c). This is the anchor.
  - Rejected for ZZDS: a lagged window D-22 .. D-1, N = 20, any mean, any exponential average. N = 21 and N = 23 are
    NOT reported as tested for ZZDS.
  - Fingerprint without daily values (median type): share of cells unchanged from D-1 .28-.42 and of changed cells
    whose value recurs .07-.28; recount on 66 days (0429..1208) .33-.40, against .0014 for continuous-rule fields.
  - One common jump: 0901-0904, every cell of the median tables moves on four days ("a window restart after the summer
    gap").
  - Other tables: ZZQO q med22 exact .26-.27, spearman .997-.998 (mean, trimmed means, other percentiles, shifted
    windows worse); ZZXC exact .97 over 22 days; ZZVC e: med21 / 22 / 23 give the same exact ~.44, "N is not pinned
    past about 22".
  - The over-days step is not in PM's runtime: libCtePolicyBTE.so has only netCDF read calls, no "hstats" /
    "samplerS" / "median" strings (STATIC_INPUTS.md 0).
- (a) Sharpness test. On ZZDS (where the rule is bit-exact) scan N = 15 .. 30 and the window end (D-1, D, D+1), and
  report the share of bit-equal cells per N. Sharp = 1.000 at N = 22 only, with N = 21 and N = 23 clearly below (an
  odd / even change also flips the mean-of-two-middle rule, so 21 and 23 should fail on many cells). Repeat on ZZXC q
  and ZZTS q from our builder: the curve should peak at 22 there too, though lower. Also scan the statistic at N = 22
  (median, lower median, upper median, mean of middle 2 / 4, trimmed means): only the numpy median should be exact.
- (b) Discriminating cases.
  - Trading days vs calendar days vs "days with a file": the 2026 National Day holiday (Oct 1-8). A calendar window of
    ~31 days and a 22-trading-day window cover different days for every table from 10-09 to early November; a window
    over "days the producer wrote a file" differs again wherever the producer missed a day (the summer gap). Score
    each definition on 1009 .. 1110.
  - The 0901-0904 restart: under a strict 22-trading-day window over market days, a gap in the producer's history
    would not reset anything; a restart that moves every cell for four days points to a window over the producer's
    own stored days (or a cold start). Reconstruct which days fed the 0901 .. 0904 tables.
  - Ex-rights / split day (the open "to verify" item): a stock with a large bonus share issue inside the window. An
    unadjusted median of h / l / c / o stays on the old price base for ~11 days, then jumps when the post-split days
    become the majority; an adjusted median is smooth. One such stock settles it.
  - A newly listed stock (fewer than 22 days present): the median of the days present vs NaN until 22 days.
  - Suspended stocks: the suspension fingerprint (E26) already says median tables skip suspended days; check that the
    skip rule also holds for ZZDS.
- (c) Direct evidence. The producer is another program (STATIC_INPUTS.md 0: "likely on 2.23 / 224"). Look on host 23
  (and 224) for the job that rolls daily files into samplerS: a script or config with "median", "22", "samplerS",
  "nanmedian", "window"; its cron entry and logs (the list of input days it read for one output day would settle (b)
  directly). The SCS dailies on 23 (/work/pm_ref/23/scs_hstats_r) are the per-day input; the roll step is separate
  (SAMPLERS.md).
- (d) Purpose hypothesis: 22 trading days is about one calendar month, a common "monthly" window in China equity
  research; the median makes the profile robust to one-off days (index rebalancing, block trades, limit days). Test:
  (1) if "a month" was meant, some table would use 21 or 23 or a calendar month in months with holidays: check the
  window length in October against September; (2) on our own data compute the IC of the columns that divide by these
  tables (ZZXC b / d, ZZTS, ZZQO d, ZZAL) for N in {5, 10, 22, 44, 66} and median vs mean: a broad plateau around 22
  means a convention, not a tuned value, and our version may pick any N on the plateau.
- Who: (a) and (b) on 22 (PM's 64 days of ZZDS sampler.nc / samplerS.nc and our builder outputs); (c) via the user on
  23 / 224; (d) on 22.

### E2. The 22 ms receive cut of PM's sampler (worked example)
row: sampler / all / recv_cut_offset

- Constant: a bin labelled L holds the events whose XTP local receive time is before L + 22 ms (RECV_CUT.md
  Definition). Producer timing, per the catalog note; it decides which events land in each bin of every median table.
- Current evidence (RECV_CUT.md "Evidence", tests 1-8; "Why 22 ms"):
  - ZZXC q, our daily values vs 224's samplerS, d on a 1 ms grid, 22 days: peak at +22 ms on BOTH exchanges (SH .9950,
    SZ .9714). ZZTS q on a 5 ms grid: +20 ms on both.
  - Best d fitted per day over 22 days: .018-.026 s, mostly exactly .022; per-day gain over the fixed .022 <= .0009 SH /
    .0026 SZ: one constant, no drift.
  - SCS src_epoch (the event the producer took): peak +22 ms on both (SZ .979, SH .984, 1207).
  - CUT2 (per-bin feasible interval): every one of 49 ZZXC and 241 ZZMS bins has a non-empty common interval, median
    [+21.2, +25.0) ms; constant +23 ms .9958, +22 ms .9954. So ZZXC cannot tell 22 from 23: the data pin an interval,
    not a point.
  - Exchange time + constant: best .6407 SH; seal rules (last trade, coverage) lose (.888 / .716, <= .50).
  - DataYes lake: +25 / +31 ms per exchange, lower peaks, 15 of 49 bins with no common interval: a proxy only.
  - Exceptions: some bins seal later for all stocks at once (09:30 +65 ms, 09:35 +30 ms, 10:30 +32 ms); 11:30 needs
    60-80 ms (ZZXC) to 30-500 ms (ZZMS); 15:00 ZZMS needs the closing-auction snapshot.
- (a) Sharpness test. Rescan d at 0.1 ms with microsecond receive stamps, separately for ZZXC, ZZTS, ZZMS, ZZQO and
  ZZHL, on many days; report the score curve and the width of the plateau. Sharp would be a single 1 ms-wide maximum
  common to all families; the CUT2 result predicts instead a flat top over about [21, 25) ms, in which case the
  catalog should carry "21-25 ms" and 22 is just the conventional point. Also report the curve per hour of day.
- (b) Discriminating cases.
  - Fixed delay after the label (a timer at L + d) vs load-dependent delay (a queue): correlate each bin's common
    interval lower edge with the number of events received in [L, L + 50 ms]. A queue predicts a positive correlation
    and explains the late 09:30 / 09:35 / 10:30 bins; a timer predicts none (test 8 gives corr -.21 with time of day,
    not yet with load).
  - Producer-side vs exchange-side: the SSE system switch of 2026-09-21. A producer delay does not move at the switch;
    an exchange-stamp effect would. Run the per-day d fit (test 5) across 0915 .. 0930.
  - Host / version changes: if PM's producer moved hosts or versions on a known day, a fixed literal survives, an
    incidental latency moves.
  - Quiet bins (lunch 11:30, very illiquid stocks): a timer seals on time with no events; an event-triggered seal
    would wait (CUT3 already favours the timer).
- (c) Direct evidence. The producer is not in libCtePolicyBTE.so; SCS's book stamps OurEpoch = floor(XTP local_xtp to
  ms), so it runs on the XTP recorder's clock (RECV_CUT.md "Why 22 ms"). On host 23: the SCS producer's config (a
  sleep / timer / flush period, "22", "0.022", "22000", "22000000", a "delay" or "grace" key) and its logs (the wall
  time at which each bin was written vs its label would show the cut directly). In the producer binary, strings or
  literals near the bin-close code.
- (d) Purpose hypothesis. Two readings: (A) a deliberate grace period so that events stamped just before L but
  delivered a few ms late still count; (B) no design at all: timer wake-up plus processing. Test: (A) predicts a
  literal in the producer config / binary and a delay that does not depend on load; (B) predicts load dependence and
  shifts when the host changes. For our own design the question does not matter (we seal on our own clock, design/
  samplers.md); it matters only for reproducing PM's tables.
- Who: (a) and (b) on 22 (XTP / DataYes lakes and the SCS dailies); (c) via the user on 23; (d) 22 + 23.

### E3. table.lookback_days = 22
row: factor / COMMON / table.lookback_days

- Constant: the same 22-trading-day median as E1, as seen from the factor side (PARAMS.md conventions, TABLES.md).
- Evidence: E1.
- (a) / (b) / (c) / (d): as E1. Factor-side addition for (d): for each consuming column (ZZXC b / d, ZZTS, ZZQO d,
  ZZAL d..h, ZZWA k) measure how much the column's IC changes when its table is rebuilt with N = 5 / 10 / 44.
- Who: 22.

### E4. ptdata median window = 22
row: factor / SHARED / ptdata median window

- Constant: as E1 (PARAMS.md Conventions; STATIC_INPUTS.md "The over-days rule"); the row's note already says several
  other tables fit a continuous rule instead (E7, E8).
- Evidence, tests, purpose: E1. Discriminating case specific to this row: which `ptdata` tables are median-type is
  itself fitted (E8); a table misfiled as median would show up in the unchanged / recurring fingerprint.
- Who: 22.

### E5. table.recv_cut = 0.022 s
row: factor / COMMON / table.recv_cut

- Constant: the receive cut of E2, as the factor side sees it (the tables' bins are cut by XTP receive time + d).
- Evidence and tests: E2. Factor-side addition: run the consuming columns (ZZXC, ZZTS, ZZQO, ZZAL, ZZWA) with tables
  built at d = 0, 22 and 50 ms and measure the column difference and IC change; if the factors are insensitive to d,
  the cut matters for parity only.
- Who: 22.

### E6. The sampler bins on XTP local receive time
row: sampler / all / recv_cut_clock

- Constant: PM's sampler bins events by the XTP recorder's local receive time, not exchange time.
- Evidence: RECV_CUT.md tests 4 and 7: exchange time + constant best .6407 SH; CUT2 rule (e) exchange time <= L .886
  (SH .826, SZ .987); on XTP receive time every bin has a common cut. SCS OurEpoch = floor(local_xtp).
- (a) Sharpness: score the exchange-time rule with every offset 0 .. 1000 ms and the receive-time rule on each lake
  (XTP, DataYes, feitu): the XTP-receive rule should win by a margin that does not close with any offset.
- (b) Discriminating case: SH ticks are ~180 ms behind exchange time for both vendors (RECV_CUT.md vendor context), so
  SH bins near a label separate the clocks most; SZ separates less (.987 on exchange time).
- (c) Direct evidence: the SCS producer's input stage on host 23 (which timestamp field it bins on).
- (d) Purpose: a live producer only knows when it received an event; binning on receive time is what a real-time
  sampler does by default. Test: if PM's live factor code also gates on local receive time (PM_QUIRKS 13 / 31 say it
  often does), the producer shares that convention.
- Who: 22; (c) 23.

### E7. Mean of 3 days for the continuous tables
row: sampler / all / over_days_mean_N

- Constant: samplerS[D] = mean of the daily values of D-2 .. D (ZZQI, ZZUG, ZZUGSS, ZZGW, ZZSQ, ZZHL), a suspended day
  counted as 0.
- Evidence (STATIC_INPUTS.md section 1; STATUS.md 3): mean3 ending at D wins on every field of ZZQI (spearman
  .998-.999, ratio p50 1.000), ZZUG / ZZUGSS (.992-.998), ZZGW (~.99); an EMA over days with hl 1 day is close behind
  for ZZGW. Suspension fingerprint (601238 from 0914, 601059 from 0915): every field of ZZVC, ZZQI, ZZUG, ZZGW, ZZHL,
  ZZSQ goes full -> 2/3 -> 1/3 -> 0 over three suspended days and climbs back the same way; ZZVC table values sit on
  thirds (333.3, 666.7). Conflict to resolve: an earlier pass (STATIC_INPUTS.md section 0, U1-U3, 66 days) found NO
  over-days step for ZZUG.
- (a) Sharpness: scan mean-N for N = 1 .. 7 and EMA weights 0.1 .. 0.9 on each table; sharp = N = 3 alone reproduces
  the thirds on suspension days and the best spearman.
- (b) Discriminating cases: the suspension sequence is already decisive between "mean3 with zeros" (thirds) and an EMA
  (geometric steps) or a median (persists); use it on every table, including ZZUG to settle the U1-U3 conflict. A
  holiday tests trading-day vs calendar days as in E1.
- (c) Direct evidence: the roll job on host 23 / 224 (as E1); its config would list per-table rules.
- (d) Purpose: a short memory for fast-changing book-shape statistics, versus a month of memory for flow volumes.
  Test: compute the day-to-day autocorrelation of each table's daily value; if the designer matched memory to
  persistence, the mean3 tables should show lower day-to-day autocorrelation than the median tables.
- Who: 22; (c) 23 / 224.

### E8. Which table uses which over-days rule
row: sampler / all / over_days_rule_choice

- Constant: median22 for ZZDS ZZXC ZZTS ZZQO ZZAL ZZMS ZZWA ZZAC ZZCR; mean3 for ZZQI ZZUG ZZGW ZZSQ ZZHL; ZZVC disputed.
- Evidence: STATUS.md 3 table; STATIC_INPUTS.md fingerprint table (unchanged / recurring shares) and the suspension
  fingerprint (median tables persist and drift, mean3 tables go to thirds). ZZVC: STATUS lists med22, the suspension
  fingerprint says mean3 (thirds in its table).
- (a) Sharpness: for every field, score med22 and mean3 side by side; a clean split has one rule winning by a wide
  margin on every field of a table.
- (b) Discriminating case: suspensions (persist vs thirds) and the 0901-0904 restart (median tables move, mean3 tables
  do not); ZZVC on 601238 0914-0928.
- (c) Direct evidence: the roll job's config on 23 / 224.
- (d) Purpose: see E7 (d); also, median tables are flow volumes (integer-like, heavy-tailed), mean3 tables are book
  statistics. Test whether that split explains every table.
- Who: 22; (c) 23 / 224.

### E9. table.aggregator
row: factor / COMMON / table.aggregator

- Constant: the over-days aggregate per table (median vs mean of 3), as seen by the factors.
- Evidence and tests: E7, E8.
- Who: 22.

### E10. Which snapshots are scored
row: factor / COMMON / scoring.rule

- Constant: a snapshot is scored only when its cumulative amount, bid1 size or ask1 size changed vs the stock's
  previous snapshot (PM_QUIRKS 21).
- Evidence: PM_QUIRKS 21 "exact one way: every snapshot with one of the three changed is scored"; design/model.md 1
  "exact on 1208". PM also scores 26-65 unchanged quote-only snapshots a day by a rule that is open; forcing them
  (oracle) removes 74 % of the missed cells (STATUS.md 1). The docs show an output match, not an asm read; if a read
  exists it is not cited, so the row stays fitted.
- (a) Sharpness: test every subset of {amount, volume, bid1 px, ask1 px, bid1 size, ask1 size, deeper levels, exchange
  time} as the change test; sharp = the stated triple scores all PM rows except the 26-65 extras, and no superset or
  subset does better.
- (b) Discriminating cases: the 26-65 extra rows: check whether they are snapshots where only a price at level 1
  changed (size equal), or only deeper levels, or where the exchange time stepped across a second / bin boundary.
- (c) Direct evidence: the scoring test in libCtePolicyBTE.so's snapshot dispatch (compare of rec fields before the
  output loop); search for the three field offsets in one compare chain.
- (d) Purpose: avoid scoring a row when nothing the model reads at the touch has changed (saves CPU, avoids duplicate
  rows). Test: if that is the purpose, the extras should be rows where something the model reads did change; compute
  which columns change on the extra rows.
- Who: 22 (PM rows and the binary copy used by the exec).

### E11. scoring rule (shared machinery)
row: factor / SHARED / scoring rule

- Constant: same as E10 (PM_QUIRKS 21), listed again under shared machinery because per-output state (ZZBS, ZZJX lag
  rings, interval accumulators) inherits this rate.
- Evidence and tests: E10. Addition: measure how much ZZQO / ZZXC / ZZTS / ZZWJ / ZZPZ / ZZWA change when every
  snapshot is scored (switch score_all).
- Who: 22.

### E12. row_scoring_rule (model rows)
row: model / features / row_scoring_rule

- Constant: one model row per scored snapshot (E10), 09:30:00 - 14:56:59.
- Evidence and tests: E10. Model-side addition: whether PM's TRAINING rows follow the same rule (design/model.md 4
  open): compare the row counts per session implied by the boosters' leaf counts (TRAIN.md) with scored-row counts
  from the rule over the fitted window.
- Who: 22.

### E13. ZZGW producer half-life 300 s
row: sampler / ZZGW / ema_half_life

- Constant: ZZGW's producer decays the per-bucket traded quantities with a 300 s half-life (STATIC_INPUTS.md 1).
- Evidence: hl 180 / 240 / 270 / 300 / 360 give r50 .92 / .97 / .99 / 1.005 / 1.05; at 300 SZ is 1.000 and the time
  profile is flat to +-0.7 % after 09:51; SH keeps +1.6-1.9 % (parked). Final grade (mean3 of the hl-300 dump,
  0915-0930): SZ r50 1.0002-1.0004, spearman .9996-.9997.
- (a) Sharpness: scan 280 .. 320 s in 5 s steps on SZ (r50 moves ~1 % per 30 s near 300, so 290 / 310 should be
  visibly off); sharp = r50 crosses 1.000 at 300 +- 5 on every day and field.
- (b) Discriminating cases: a half-life is identified best right after a burst (the open, 13:00): the 09:31 cell is
  +3.5 % (little decay history); compare the time profile under 300 vs a time-window rule (sum over the last 300 s)
  across the open and the lunch restart: an Ema and a box window differ most there.
- (c) Direct evidence: the producer's config on host 23 (an hl key); the note says it equals zzfq.hl, so also check
  whether PM's cfg holds a zzfq term with that hl (private value; compare only equal / not equal).
- (d) Purpose: the producer probably runs the same ZZFQ code with a fixed term config; then 300 is just that term's
  hl. Test: if (c) shows the producer instantiates term ZZFQ, the purpose question moves to ZZFQ's own hl.
- Who: 22; (c) 23 and the private cfg on 22.

### E14. ZZFQ's ZZGW fields (producer hl 300)
row: factor / ZZFQ / ZZGW fields

- Constant: qab qa qb nab na nb are yesterday's same-time bucket sums; the producer decays with 300 s (E13); the
  over-days step is a continuous rule (mean3), not med22.
- Evidence: E13; STATIC_INPUTS.md ZZGW row (mean3 spearman .984 / .971; qa / na 2x off, field mapping open).
- (a) / (b) / (c) / (d): as E13; plus the qa / na field mapping (2x level): test swapping buy / sell and plain /
  price-weighted fields.
- Who: 22.

### E15. samplerR ZZAC sample size about 40
row: sampler / samplerR / sample_size_ZZAC

- Constant: each ZZAC cell (per stock, side, 5-minute bin) is a quantile of a random sample of about 40 submitted
  orders.
- Evidence: PM_DATA.md 4 states "about 40" without the method; STATIC_INPUTS.md 2: ZZAC cells are whole numbers, lot-100
  multiples ~.26, ~19 % equal to the previous day's; the sampler (mt19937_64 seeded by the day string) is probed
  (STATIC_INPUTS.md 0). How "about 40" was obtained is not documented: treat it as an estimate.
- (a) Sharpness: for a sample size n, the midpoint quantiles of q5 .. q98 select specific order-statistic pairs; the
  frequency of ties between adjacent quantile columns (e.g. q95 == q98) and the share of .5 values depend on n. Simulate
  from the lake's order sizes per bin for n = 20 .. 80 and match those frequencies to PM's file; sharp = one n (or a
  narrow range) fits all bins.
- (b) Discriminating cases: a fixed n vs a fixed sampling RATIO (cfg sampler.ratios is a vector of ratios): with a
  ratio, busy bins (09:30-09:35) get many more orders than quiet ones (13:00-13:05) and the tie frequency changes
  with the bin's order count; with a fixed n it does not. Compare the 09:35 and 13:05 rows.
- (c) Direct evidence: the producer's cfg on 23 (sampler.ratios or a sample count; production runtime cfg has none);
  a dump run of PM's own sampler with ratios set (STATIC_INPUTS.md 0) reproduces the sample exactly if the seed is the
  day.
- (d) Purpose: a cheap, noisy size threshold ("large order" = above the bin's q90 of a small sample). Test: compare
  ZZSO / ZZOE / ZZLF IC with thresholds from the full population vs a 40-order sample; if the sample costs IC, it was a
  compute shortcut, not a design.
- Who: 22 (simulation, PM's files, exec dump run); (c) 23.

### E16. samplerR ZZCR sample size about 100
row: sampler / samplerR / sample_size_ZZCR

- Constant: each ZZCR cell (per stock, no time axis) is a quantile of a random sample of about 100 orders.
- Evidence: PM_DATA.md 4 ("about 100", method not documented); STATIC_INPUTS.md 2: every q50 / q90 / q95 / q98 cell
  ends in .0 or .5, so the rule is numpy midpoint of one sample; cells change almost entirely day to day (.02 equal).
- (a) Sharpness: as E15 with n = 50 .. 200; the four quantiles map to order-statistic pairs that depend on n, and the
  frequency of q95 == q98 and of .5 endings pins n.
- (b) Discriminating cases: liquid vs illiquid stocks (fixed n vs ratio); single-fill orders in or out (population,
  E53).
- (c) Direct evidence: as E15.
- (d) Purpose: as E15 for ZZWF's taker threshold.
- Who: 22; (c) 23.

### E17. Label price: VWAP
row: model / label / price

- Constant: the training label's price is a forward VWAP (not mid or last).
- Evidence: STATUS.md 4 and TRAIN.md: on 224's production alpha (1208 / 1215 / 1216) a forward VWAP beats mid in every
  session (corr s1 .20-.21, s2 .25-.28, s3 .30-.35, s4 .32-.39). PM's training config is not available (STATUS.md 4
  "source of truth").
- (a) Sharpness: retrain (PM's params, PM's inputs) on VWAP, mid, last, microprice labels at the same horizon; sharp =
  VWAP's retrain correlates with PM's alpha better than the others by more than seed noise (|dP| <= .007).
- (b) Discriminating case: rows where mid and VWAP returns disagree in sign (wide spreads, one-sided books, limit
  days); a VWAP-trained model and a mid-trained model differ most there.
- (c) Direct evidence: PM's training config / script (not available); the booster's label_column is empty; any
  training log on 23.
- (d) Purpose: a VWAP forward return is what an execution strategy can actually capture. Test: compare which label
  best predicts run_s's realised fill prices on 224.
- Who: 22.

### E18. Label horizon clock: volume
row: model / label / horizon_clock

- Constant: the horizon is measured in traded value (volume clock), not seconds.
- Evidence: TRAIN.md RETRAIN ARBITER: volume-clock labels beat fixed-time ones decisively (s1 .36 vs .24 / .10 for 60 /
  120 s; s2 .53 vs .41 / .31); the leaf-count-weighted implied std is nearly flat across sessions (1.10 : .84 : .81 :
  1) while raw time returns differ 2-4x.
- (a) Sharpness: a grid of time and volume horizons with the same retrain protocol; sharp = the best volume horizon
  beats the best time horizon in every session and split.
- (b) Discriminating case: illiquid stocks and quiet periods (lunch edges, late morning): a volume clock stretches the
  horizon there, a time clock does not.
- (c) Direct evidence: as E17.
- (d) Purpose: equalise information per label across stocks and sessions. Test: per-stock label variance under each
  clock; the volume clock should flatten it.
- Who: 22.

### E19. Label horizon size
row: model / label / horizon_size

- Constant: not pinned: s1 / s2 best at the shortest horizons (~10 s / 10-50k yuan), s3 / s4 at 0.5-1M yuan.
- Evidence: TRAIN.md (finer bracket: s1 peaks ~10 s / 10k yuan, s2 keeps rising, s3 / s4 prefer long horizons);
  STATUS.md 4 (~100k s1 / s2, 250k s3, 1M s4 on production alpha).
- (a) Sharpness: the full bracket per session with 3 splits and 2 seeds; sharp = a single maximum per session that
  survives the splits. Today s2 is not bracketed (keeps rising with shorter N).
- (b) Discriminating case: one label for all sessions vs one per session model: train s3 with the s1-best label and
  compare with PM's s3 alpha.
- (c) Direct evidence: as E17; "tk5m" in the model path may name the horizon.
- (d) Purpose: if "tk5m" means a 5-minute or 5M-turnover horizon, the designer used one horizon and the session
  dependence comes from the alpha's decay. Test: retrain with exactly 5 min and 5M yuan and compare.
- Who: 22.

### E20. Label normalisation: raw
row: model / label / normalization

- Constant: raw forward return (no per-timestamp z-score or vol normalisation).
- Evidence: STATUS.md 4 calibration test: raw labels are the most uniform across sessions (log-sd .12-.31); z-score
  (.37-.53) and vol-normalised (.58-1.12) worse.
- (a) Sharpness: retrain on raw, winsorised (MAD k = 3, 5, 10), z-scored and vol-normalised labels; compare with PM's
  alpha per session.
- (b) Discriminating case: high-volatility days and stocks (limit days): normalised labels shrink them, raw ones do not.
- (c) Direct evidence: as E17.
- (d) Purpose: raw returns keep the alpha in return units for the strategy (GTp uses fa directly). Test: whether
  run_s's GTp only makes sense if fa is a return fraction (RUN_S_ALG.md 3).
- Who: 22.

### E21. Training window 63 / 75 days
row: model / training / window_length

- Constant: a rolling window of 63 trading days (08-02 and 09-04 fits) and 75 days (10-22 fit).
- Evidence: STATUS.md 4: s1 row counts fit the 9-index union (~3,950 names) x 200 slots x 63 days (error .3 / .6 %) and
  75 days (.5 %); no single length fits all three fits; feature_infos cannot pin the dates.
- (a) Sharpness: compute the implied row count for every window length 55 .. 85 and every universe candidate; sharp =
  one length per fit with error well below the neighbours (63 vs 62 / 64 is ~1.6 %).
- (b) Discriminating case: a window that ends on a holiday or spans the summer gap: count trading days vs calendar
  months; "3 months" = 63 trading days in summer would differ from a quarter with holidays.
- (c) Direct evidence: the training config / date list (not available); model file mtimes and month folder names
  (202509-202604 etc.).
- (d) Purpose: ~3 months of data is a common retrain window; 75 may be "3 months plus" or a calendar quarter. Test:
  map 63 and 75 onto calendar dates ending at each fit date and see whether both are calendar quarters.
- Who: 22 (row counts are in the repo's notes; calendar check is local once the fit dates are known).

### E22. Training universe: the 9-index union
row: model / training / universe

- Constant: ~3,950-3,962 names, the union of nine indices, mostly feitu v3 data.
- Evidence: STATUS.md 4 (row counts fit the union x 200 slots); TRAIN.md training universe.
- (a) Sharpness: implied row counts for HS300, CSI 800, 1000, 1800, all A, and the union; sharp = only the union fits
  all three fits with E21's windows.
- (b) Discriminating case: index rebalancing dates inside the window (June / December): a fixed member list vs a
  point-in-time list changes the count.
- (c) Direct evidence: the training config; the samples per session.
- (d) Purpose: train on a wide universe so the model generalises beyond HS300 (the live universe). Test: per-feature
  ranges in feature_infos vs HS300-only ranges.
- Who: 22.

### E23. Strategy daily stats = ZZDS samplerS of D-1
row: strategy / daily / daily_stats_source

- Constant: run_s's per-stock vr / msr / mb are ZZDS samplerS vr / msr / mb of the table dated D-1 (22-day median).
- Evidence: STATIC_INPUTS.md "ZZDS feeds the strategy"; RUN_S_ALG.md 10: vr bit-equal on 11 stocks; msr solved from 20
  afternoon rows as 0.998 x (0.5 x ZZDS msr) within the log's time jitter; poscst on 300 of 300 stocks.
- (a) Sharpness: compare the logged vr with the table of D-2, D-1, D and with N = 21 / 22 / 23; sharp = D-1 and 22 only.
- (b) Discriminating case: stocks PM logs that are outside the HS300 table (where do their stats come from?); a day
  after a suspension.
- (c) Direct evidence: run_s's stats/sod reader (dataPath) in the 12-04 build: the file name pattern it opens.
- (d) Purpose: reuse the factor side's daily table so both layers see the same spread / size / variance. Test: none
  needed beyond (a); for our design decide whether the strategy should use a shorter window.
- Who: 22 (224 logs on 22); (c) local reading of the existing decode notes, else 22.

### E24. Read moments: at the cut vs at the snapshot
row: sampler / all / read_moment

- Constant: ZZHL reads the book at the cut (L + 22 ms); ZZAL reads it in the snapshot handler (the last snapshot
  received before L + 22 ms).
- Evidence: SAMPLERS.md Read moments: ZZHL count equals ours at the cut on .996 SH / .932 SZ (fewer than half within
  500 ms either side); ZZAL equals ours at the snapshot read on .984 SH / .977 SZ against .27-.39 at any fixed cut.
- (a) Sharpness: scan the read point from -3000 ms to +500 ms around both moments per family; sharp = a single peak at
  the stated moment.
- (b) Discriminating case: stocks whose last snapshot arrives long before L (slow snapshot cadence): the two moments
  are far apart there.
- (c) Direct evidence: the SCS producer's handlers on 23.
- (d) Purpose: none apparent (artefact of which handler computes what). Test: whether the producer computes book
  sums only in the snapshot handler for all book families.
- Who: 22; (c) 23.

---

## Medium priority

### E25. START vs END labelled tables
row: sampler / all / label_side_seek
- Constant: START-labelled tables (ZZAL ZZTS ZZWA ZZXC ZZMS) take the last label <= t; END-labelled (ZZQI ZZVC ZZHL ZZGW
  ZZUG ZZAC) take the first label >= t.
- Evidence: TABLES.md: mode 0 (forward, last label <= t) read in asm; the END rule "settled by grade"; the mode != 0
  branch at 0x1361f0 not read.
- (a) Shift each table by one row either way and grade the consuming columns; sharp = only the stated side is exact.
- (b) Rows at exactly a label time and in the first bin after 09:30 / 13:00.
- (c) Read the mode != 0 branch (0x1361f0) and the callers that set the mode byte.
- (d) END labels mean "the bin that is in progress", i.e. no look-ahead within the day. Test via (c).
- Who: (a) 22; (c) 22 (binary).

### E26. Suspended days: median skips, mean3 counts 0
row: sampler / all / suspended_day_rule
- Constant: median tables skip a suspended day; mean3 tables count it as 0.
- Evidence: STATIC_INPUTS.md suspension fingerprint (601238, 601059): thirds in mean3 tables; median tables persist;
  ZZQO 601059 ratio p50 1.002 after skipping.
- (a) Score skip / zero / carry-previous for each table on every suspended stock-day.
- (b) Partial-day halts (suspended in the afternoon only): is a half day a day?
- (c) Roll job config on 23.
- (d) Likely no design: zero-filled arrays in a mean, NaN-skipping in a median. Test: whether missing days are NaN in
  the daily files (they would be skipped by nanmedian and zero-filled by a plain sum / 3).
- Who: 22; (c) 23.

### E27. A stock missing from a day: skipped
row: sampler / all / missing_stock_rule
- Constant: the median of the days present; a stock in samplerS but not in that day's file mostly keeps the previous
  value.
- Evidence: STATIC_INPUTS.md "The over-days rule" (ZZDS bit-exact with skip).
- (a) Compare skip vs NaN-propagation vs zero on every missing stock-day of the 64 days.
- (b) New listings and index additions mid-window.
- (c) Roll job config on 23.
- (d) As E26.
- Who: 22.

### E28. The 09:30 label
row: sampler / all / label_0930
- Constant: ZZXC 09:30 = opening-auction trades; ZZTS, ZZQO 09:30 = 0; ZZMS 09:30 = the day mean of the cumulative
  curve.
- Evidence: SAMPLERS.md Families; STATIC_INPUTS.md ZZMS row (q ratio .970 / 1.002 / 1.039, n .965 / 1.000 / 1.040).
- (a) Alternatives per family (auction included / excluded, snapshot at 09:30:00, first continuous minute).
- (b) Days with a very large auction (index rebalancing): auction-in vs auction-out differ most.
- (c) Producer code on 23.
- (d) The 09:30 row is never read in continuous trading for some consumers (PM_QUIRKS 17); test which consumers read
  it at all before deciding it matters.
- Who: 22.

### E29. Lunch late-trade window 60 s
row: sampler / all / lunch_late_trade_window
- Constant: morning trades received up to 60 s after 11:30 go to the 11:30 bar.
- Evidence: STATIC_INPUTS.md ZZXC row: the 11:30 cell .87-.93 -> .98-1.00 with the rule; SAMPLERS.md: no 11:30 row
  matches L + 22 ms (0 / 300).
- (a) Scan 0 .. 300 s; sharp = a plateau start near the last morning trade, i.e. any value past the last trade works
  (the window may really be "until the afternoon opens").
- (b) Days with late morning prints (SH closing batch reaches the feed several seconds late).
- (c) Producer's lunch handling on 23.
- (d) The producer probably seals 11:30 when the next session starts; test 13:00 as the cut.
- Who: 22.

### E30. Call-period records per family
row: sampler / all / call_period_records
- Constant: dropped in ZZQO; kept in ZZXC 09:30, ZZWA tq, ZZMS.
- Evidence: SAMPLERS.md ZZQO / ZZWA; PM_DATA.md 5; STATIC_INPUTS.md (call period changes nothing measurable in ZZQO).
- (a) Include / exclude per family and grade the first bins.
- (b) Days with large auction volume.
- (c) Producer code.
- (d) Likely follows each family's live code (auction trades have no aggressor). Test against the live families' gates.
- Who: 22.

### E31. Flows from the trade stream
row: sampler / all / flow_source
- Constant: flow tables are built from trade records, not snapshot cumulative fields.
- Evidence: PM_DATA.md 5 general rule; STATIC_INPUTS.md ZZMS row (trade-stream sums 1.1 % short; ZZMS itself uses the
  snapshot fields).
- (a) Grade each flow table on trades vs snapshot deltas.
- (b) Stocks with off-book / after-hours trades in the snapshot totals.
- (c) Producer code.
- (d) Trades give per-side flow; snapshots do not. Test: the buy-side tables (ZZTS) cannot be built from snapshots.
- Who: 22.

### E32. ZZTS bars and the 14:57 cut
row: sampler / ZZTS / bins_and_window
- Constant: 5-minute bars (prev, L] on receive time, right-closed at second resolution; only trades received
  09:30:00-11:30:00 and 13:00:00-14:57:00; last bar (14:50, 14:55].
- Evidence: STATIC_INPUTS.md "ZZTS q, fitted from raw trades": .951 / .962 bit-equal at -22 ms; exchange time, sells,
  all trades, engine rows, next-snapshot bars all worse.
- (a) Scan the end cut 14:55 .. 15:00 and closed / open bar ends.
- (b) The closing call (14:57-15:00): excluded here, included in ZZDS mb (E48): one rule per producer or per family?
- (c) Producer code.
- (d) 14:57 = start of the closing call auction (an exchange fact). Test: whether other tables share the 14:57 cut.
- Who: 22.

### E33. ZZTS counts buyer-initiated trades
row: sampler / ZZTS / aggressor_side
- Constant: the amount of trades whose aggressor is the buyer (BS flag).
- Evidence: SAMPLERS.md ZZTS exact .997 SH / .983 SZ; STATIC_INPUTS.md (sells, all trades worse).
- (a) Buy / sell / both / net.
- (b) SZ trades where the BS flag and the "later order id" rule disagree.
- (c) Producer code.
- (d) A buy-notional baseline for ZZTS's buy pressure. Test: ZZTS's live code reads the buy side only.
- Who: 22.

### E34. ZZQO rested quantity
row: sampler / ZZQO / rested_qty_def
- Constant: SH = the add record's qty; SZ = orderQty less the order's own aggressor fills; binned by receive - 22 ms.
- Evidence: SAMPLERS.md ZZQO exact .949 SH / .862 SZ; STATIC_INPUTS.md (SH +1 % residual parked; engine dump exact vs
  ours).
- (a) Variants of "rested" (after own fills within w ms, market orders in / out).
- (b) Busy small-ticket SH names (spearman -.7 vs mean add size).
- (c) Producer code.
- (d) Mirrors ZZQO's live definition. Test against the live term's dump (already exact).
- Who: 22.

### E35. ZZAL whole-book resting amount
row: sampler / ZZAL / book_sum_def
- Constant: an / bn = sum over all ask / bid levels > 0 of price x qty, no band, summed from the best outward; da / db
  unknown.
- Evidence: SAMPLERS.md ZZAL: 1e-6 .985 SH, .893 / .888 SZ; exact .947 / .970 SH.
- (a) Level bounds (10 levels, band, all) and summation order.
- (b) SZ stocks with deep far-from-touch orders.
- (c) Producer code.
- (d) A depth baseline per time of day. Test: ZZAL's live code uses full depth.
- Who: 22.

### E36. ZZHL running mean from 09:26
row: sampler / ZZHL / running_mean
- Constant: n_k = (1 - 1/k) n_(k-1) + x_k / k, rows from the 09:26 label.
- Evidence: SAMPLERS.md ZZHL: bit-exact rebuilt from SCS's own x_k on every row of 1207, 1208, 1218.
- (a) Start label 09:25 / 09:26 / 09:30; arithmetic forms.
- (b) Days with a late first snapshot.
- (c) Producer code.
- (d) A day-so-far average; the 09:26 start includes the auction minutes. Test: whether other day-so-far tables start
  at 09:26.
- Who: 22.

### E37. ZZHL counts the whole bid side
row: sampler / ZZHL / count_scope
- Constant: total resting bid order count over the whole bid side.
- Evidence: STATIC_INPUTS.md ZZHL rows: mean3 r50 1.017 (p05 / p95 1.002 / 1.085), spearman .999; the as-of count is
  1.18 high; a top-10 cap does not fit.
- (a) Level caps 5 / 10 / 20 / all.
- (b) Stocks with many far orders.
- (c) Producer code.
- (d) Mirrors ZZDW's live count. Test: ZZDW live term reads the same scope.
- Who: 22.

### E38. ZZWA table: equal-weight HS300 mean
row: sampler / ZZWA / cross_section_mean
- Constant: one value per label for all stocks: the equal-weight mean over the HS300 of the per-stock ratio.
- Evidence: STATIC_INPUTS.md ZZWA row: wins every field on 0915 / 0930, per-label pearson .98-.9997; level +-2-7 %.
- (a) Mean vs median, trimming, zero handling, order of mean and over-days step.
- (b) Index reconstitution days (the member list changes).
- (c) Producer code / config on 23.
- (d) A market-wide normaliser. Test: whether ZZWA's columns improve with a per-stock baseline.
- Who: 22.

### E39. ZZWA free float from CED freeshare
row: sampler / ZZWA / free_float_source
- Constant: CED daily SOD `freeshare` of the day, constant over the day.
- Evidence: SAMPLERS.md ZZWA ds exact .987.
- (a) Day D vs D-1 file; float vs integer shares.
- (b) Days when free float changes (unlock dates).
- (c) Producer code.
- (d) Standard free-float normalisation. No test needed beyond (b).
- Who: 22.

### E40. ZZGW blen 60
row: sampler / ZZGW / blen
- Constant: price-bucket / bin width 60 for the producer's ZZFQ-like build.
- Evidence: STATIC_INPUTS.md section 1 ("blen is 60 (120 gives 1.67)").
- (a) Scan 30 / 45 / 60 / 90 / 120.
- (b) Fast-moving stocks (many buckets touched).
- (c) Producer config.
- (d) As E13 (d).
- Who: 22.

### E41. ZZUG counts all day
row: sampler / ZZUG / count_gate
- Constant: resting sizes counted all day (no session gate).
- Evidence: STATIC_INPUTS.md: SH r50 1.0000 on every field, spearman .999 (the local session gate gave .975-.994).
- (a) Gates: all day / session / continuous only.
- (b) Lunch-break and auction orders.
- (c) Producer code.
- (d) Likely the producer never applies the live gate. Test via (c).
- Who: 22.

### E42. ZZUG counts full order size
row: sampler / ZZUG / size_counted
- Constant: every order's full size, fully crossed orders included.
- Evidence: STATIC_INPUTS.md: SZ r50 1.0000 on all six fields; rem .95-.98, qty without crossed orders 1.04-1.06.
- (a) Full / remainder / filled.
- (b) SZ large crossing orders.
- (c) Producer code.
- (d) Simpler bookkeeping. Test via (c).
- Who: 22.

### E43. ZZUG samplerSS quantiles p90 / p50
row: sampler / ZZUG / ss_quantiles
- Constant: m = p90 of rested size; s = p50 of full size.
- Evidence: STATIC_INPUTS.md ZZUG row: m spearman .994 ratio 1.00; s .981 ratio 1.00.
- (a) p80 .. p95 for m, p40 .. p60 for s, and quantile interpolation methods.
- (b) Stocks with lot-size-dominated sizes (ties at 100 / 1000 separate methods).
- (c) Producer code.
- (d) Hi / lo size bands for ZZYJ / ZZLK. Test the bands' IC with other quantiles.
- Who: 22.

### E44. ZZVC dispersion: ddof 0 over the whole side
row: sampler / ZZVC / sd_scope
- Constant: sd (ddof 0) of remaining size over ALL resting orders of the side; numerator and denominator on different
  sets.
- Evidence: STATIC_INPUTS.md ZZVC rows: r50 1.003 / .979 / 1.031, spearman .971 / .967 / .959; rejected: lvlId-level,
  qty-weighted, ddof 1, sd over labels, IQR.
- (a) ddof 0 / 1, level caps.
- (b) Thin books (few orders) separate ddof most.
- (c) Producer code.
- (d) None apparent. Test via (c).
- Who: 22.

### E45. ZZQI age quantiles p90 / p10
row: sampler / ZZQI / age_quantiles
- Constant: m = p90, s = p10 of resting-order ages, local clock, mean3 over days.
- Evidence: STATIC_INPUTS.md ZZQI (2026-12-12): m ratio .9999; s ratio 1.0004, spearman .9985.
- (a) p85 .. p95 / p5 .. p15 and interpolation.
- (b) Exchange vs local clock (exchange ages are 3.3 % high).
- (c) Producer code.
- (d) Age thresholds for ZZIE. Test the IC with other quantiles.
- Who: 22.

### E46. ZZSQ age per fill
row: sampler / ZZSQ / age_def
- Constant: mean passive-order age at each fill, exchange clock, lunch included, mean3.
- Evidence: STATIC_INPUTS.md ZZSQ rows: ratio .977-.979, spearman .995-.997 (ours ~2 % low); refuted: lunch excluded,
  local clock, qty-weighted, one value per order.
- (a) Clock and weighting variants (already scanned); add the min-age cut (E102).
- (b) Fills right after the lunch break (lunch included vs excluded).
- (c) Producer code.
- (d) Priors for ZZOP. Test ZZOP's IC with each variant.
- Who: 22.

### E47. ZZDS over-days row: 15:00
row: sampler / ZZDS / over_days_row
- Constant: the median uses only the daily file's 15:00 row.
- Evidence: STATIC_INPUTS.md "The over-days rule": bit-exact.
- (a) Earlier row vs 15:00 row.
- (b) Days whose daily file carries an earlier row.
- (c) Roll job.
- (d) End-of-day statistics. No further test.
- Who: 22.

### E48. ZZDS h / l cut 14:57:00
row: sampler / ZZDS / hl_cut
- Constant: h / l = the high / low fields of the last snapshot with time <= 14:57:00 on the 15:00 row.
- Evidence: STATIC_INPUTS.md "ZZDS built from ticks": exact 100 % / 99.8 %.
- (a) Cuts 14:55 .. 15:00.
- (b) Stocks whose high / low is set in the closing call.
- (c) Producer code.
- (d) Excludes the closing call. Test: (b).
- Who: 22.

### E49. ZZDS c: last price strictly before L
row: sampler / ZZDS / c_def
- Constant: last-price field of the last snapshot with time strictly < L (15:00 row: closing call included).
- Evidence: STATIC_INPUTS.md: exact.
- (a) < vs <=.
- (b) A snapshot stamped exactly L.
- (c) Producer code.
- (d) None.
- Who: 22.

### E50. ZZDS spread window from 09:30:00
row: sampler / ZZDS / spread_window_start
- Constant: ms / msr / mb averaged over two-sided snapshots from 09:30:00 to the row, unweighted, lunch included.
- Evidence: STATIC_INPUTS.md: ms exact to 1e-9 on 5 of 6 rows; the 11:30 row's set is a guess; mb 15:00 row approximate.
- (a) Start 09:25 / 09:30; weighted vs unweighted.
- (b) The 11:30 row (lunch snapshots in or out).
- (c) Producer code.
- (d) A daily average spread. Test: (b).
- Who: 22.

### E51. ZZDS vr from 09:25:00
row: sampler / ZZDS / vr_start
- Constant: vr sums squared log changes of the snapshot-step VWAP from 09:25:00 (the auction step included).
- Evidence: STATIC_INPUTS.md: approximate, ratio 1.000 +- 0.1-0.5 %, not bit-exact; PM-side spikes not reproducible.
- (a) Start 09:25 / 09:30; step definitions.
- (b) The opening-auction step on high-gap days.
- (c) Producer code.
- (d) A daily realised variance. Test: (b).
- Who: 22.

### E52. samplerR quantile method: midpoint
row: sampler / samplerR / quantile_method
- Constant: numpy "midpoint" of one sample per cell.
- Evidence: STATIC_INPUTS.md 2: every ZZCR cell ends in .0 or .5; a linear quantile cannot put all four on a .5 grid.
- (a) All numpy methods on simulated samples; only midpoint gives the .5 grid.
- (b) Cells where n is odd vs even.
- (c) Producer code.
- (d) None apparent.
- Who: 22.

### E53. samplerR population
row: sampler / samplerR / population
- Constant: ZZAC = all submitted orders; ZZCR = each order once, single fills in; ZZCR own qty vs cumulative fill open.
- Evidence: STATUS.md 3 (samplerR rows).
- (a) Populations x sizes x quantile methods (samplerr_fit.py).
- (b) Orders filled by one trade (in ZZCR's population but never in ZZWF's test, PM_QUIRKS 19).
- (c) Producer code.
- (d) ZZWF compares cumulative fills to ZZCR: a cumulative-fill population would be consistent. Test the two.
- Who: 22.

### E54. ZZSO clip [-5, 5]
row: factor / ZZSO / clip
- Constant: the decayed sum is clipped to [-5, 5].
- Evidence: ZZSO.md Open 2: "the clip is taken from PM's output, not from the listing". ZZRB / ZZWF / ZZOE read the
  same K constants (K 17bd68 = 5.0, K 17cee0 = -5.0).
- (a) Count rows at exactly +-5 in PM's output; scan clip 4 .. 6.
- (b) Busy stocks at the open, where the sum saturates.
- (c) ZZSO slot 7 listing: look for the K 17bd68 / 17cee0 loads.
- (d) Bound a decayed count. Test the column's IC with and without the clip.
- Who: (a) 22; (c) 22 (binary).

### E55. ZZWF: buy group = ab
row: factor / ZZWF / zzcr.thresholds
- Constant: the buy threshold is ZZCR ab (active buy), sell as.
- Evidence: ZZWF.md:46: the listing stores +0x48 pb, i.e. BUY = ps; the engine's BUY = ab is chosen by PM's output.
- (a) Grade all four groups as the buy threshold.
- (b) Stocks where ab and ps differ most.
- (c) Re-read the stores at 0x80ed4 / 0x81402.
- (d) A taker threshold should use active sizes. Test via (c).
- Who: 22.

### E56. ZZHO counts its own side
row: factor / ZZHO / depth_form
- Constant: weight linear in OWN-side depth rank.
- Evidence: ZZHO.md Open 1: the first reading had the opposite side; the own-side count is what PM's pushes show.
- (a) Own vs opposite side; linear vs exponential.
- (b) One-sided books.
- (c) Re-read the helper pairing in slot 4.
- (d) Aggressiveness of a new order relative to its own queue. Test via (c).
- Who: 22.

### E57. ZZSF measures from the opposite best
row: factor / ZZSF / reference
- Constant: cancel distance from the opposite side's best, relative.
- Evidence: ZZSF.md Open 1 (fixed by PM's output); zzjx.hpp comment: 1204 pearson 1.0000 (mid .996, own touch .985).
- (a) Opposite / mid / own touch / ticks.
- (b) Wide-spread stocks.
- (c) Which best 0x89a50 / 0x89970 return.
- (d) How far from crossing the cancelled order was. Test the IC of each reference.
- Who: 22.

### E58. ZZSF floor at 0
row: factor / ZZSF / floor
- Constant: distance floored at 0.
- Evidence: ZZSF.md Open 1 (fixed by PM's output).
- (a) With / without floor.
- (b) Cancels of orders priced through the market.
- (c) As E57.
- (d) Guard. Test via (a).
- Who: 22.

### E59. ZZAA all-day sums, other side = buy
row: factor / ZZAA / raw_day_sums
- Constant: a = all-day age sum buy - sell, b = all-day cancel count buy - sell, the "other" side read as buy.
- Evidence: ZZAA.md Open 1: marked guessed in the code; Open 2: what is added to [0x170..0x188] not read.
- (a) Side mapping variants; grade a / b.
- (b) Stocks with many side-less records.
- (c) Read [0x170..0x188] adds.
- (d) Raw day sums grow with time; test normalised variants by IC.
- Who: 22.

### E60. ZZQO table (factor side)
row: factor / ZZQO / zzqo.q
- Constant: med22 of rested qty per END-labelled 5-minute bar.
- Evidence and tests: E1, E34.
- Who: 22.

### E61. ZZXC table (factor side)
row: factor / ZZXC / zzxc.q_n
- Constant: med22 of continuous-session trade volume / amount per START-labelled bar.
- Evidence: STATIC_INPUTS.md ZZXC row (q .969, n .970 exact over 22 days); tests: E1, E2, E29.
- Who: 22.

### E62. ZZXC output mapping b / c / d
row: factor / ZZXC / output_forms
- Constant: a = count diff, b = qty diff / q, c = amount imbalance, d = amount diff / (n x n).
- Evidence: ZZXC.md Open 3: b / c / d fixed by PM's values; the listing's mapping to be re-read; Open 4: binding of
  [0x1a0] / [0x1a4] to q / n not read.
- (a) Permutations of the quotients against PM's columns.
- (b) Rows where q and n scale differently (price moves).
- (c) Re-read slot 7 and the ctor bindings.
- (d) Normalised flow. Test via (c).
- Who: 22.

### E63. ZZTS table (factor side)
row: factor / ZZTS / zzts.q
- Constant: med22 of buy-aggressor amount per bar.
- Evidence and tests: E1, E32, E33.
- Who: 22.

### E64. ZZOP prior: mean of 3 days
row: factor / ZZOP / zzsq.prior
- Constant: ZZSQ ab / a / b = mean3 of per-fill mean passive age.
- Evidence: E46; ZZOP.md start-up.
- Tests: E7, E46.
- Who: 22.

### E65. ZZEU sign
row: factor / ZZEU / sign
- Constant: out = (ask - bid) / (ask + bid).
- Evidence: ZZEU.md: sides fixed by the grade (bid first grades pearson -1.0000).
- (a) Already binary (+1 / -1).
- (b) None needed.
- (c) Read which ring is the ask side in slot 7.
- (d) Convention. No test beyond (c).
- Who: 22.

### E66. ZZRO microprice field mapping
row: factor / ZZRO / microprice_form
- Constant: D = (SA MB + SB MA) / (SA + SB) with ZZAL's reading of the level fields.
- Evidence: ZZRO.md Open 1: which level field is price and which qty in 0x1127b0 is not read; taken from ZZAL.
- (a) Swap the two fields; grade.
- (b) Levels where qty and price differ by orders of magnitude make the swap obvious.
- (c) Read 0x1127b0.
- (d) Standard microprice. Test via (c).
- Who: 22.

### E67. ZZLF vr input
row: factor / ZZLF / vr
- Constant: s = sqrt(vr / 240) from the ZZDS 30-minute sampler's first row of the latest day before D.
- Evidence: ZZLF.md Open 2: who fills [0x170] is not read; the sources in "Inputs" are fitted to PM's runtime values.
- (a) Other rows / days of the ZZDS file.
- (b) Days with a vr spike in PM's file (STATIC_INPUTS.md ZZDS vr row).
- (c) Find the writer of [0x170].
- (d) Ladder scale from daily volatility. Test via (c).
- Who: 22.

### E68. ZZIE thresholds from ZZQI, mean3
row: factor / ZZIE / zzqi.s_m
- Constant: ZZQI s / m per bin, mean of 3 days of PM's own zzie dumps.
- Evidence and tests: E7, E45.
- Who: 22.

### E69. ZZLK threshold p90
row: factor / ZZLK / zzug.m
- Constant: m = p90 of the size of orders that came to rest (prior day).
- Evidence and tests: E43.
- Who: 22.

### E70. ZZLK strict compare
row: factor / ZZLK / strict_remaining
- Constant: count remaining > m strictly.
- Evidence: ZZLK.md Open 1: the compare is matched to PM's output, not re-read.
- (a) > vs >=; remaining vs original size.
- (b) Orders exactly at m (lot-size ties).
- (c) Re-read slot 7.
- (d) None.
- Who: 22.

### E71. ZZOR zone sign
row: factor / ZZOR / zones
- Constant: a = above, b = inside, c = below as count imbalances, with the sign as graded.
- Evidence: ZZOR.md Open 1: the sign is fixed by the grade, not read.
- (a) Binary.
- (b) None needed.
- (c) Read which of book+0x10 / +0x28 is the bid side.
- (d) Convention.
- Who: 22.

### E72. ZZXT band compare
row: factor / ZZXT / band_width
- Constant: threshold = Ema(mean) + 1 x Ema(sd), "above m + s".
- Evidence: ZZXT.md Open 1: the compare is fixed by PM's output, not read.
- (a) k = 0.5 .. 2 and > vs >=.
- (b) Stocks with low size dispersion.
- (c) Read slot 7's band-count path.
- (d) A "large order" band. Test IC by k.
- Who: 22.

### E73. ZZYJ bands p90 / p50
row: factor / ZZYJ / zzug.m_s
- Constant: ZZUG m (p90) and s (p50) of rested size.
- Evidence and tests: E43.
- Who: 22.

### E74. ZZDW table
row: factor / ZZDW / zzhl.n
- Constant: day-so-far mean of the whole-bid-side count, then mean3.
- Evidence and tests: E7, E36, E37.
- Who: 22.

### E75. Ex-rights rescale ratio
row: factor / SHARED / rescale ratio
- Constant: carried price-like keys x r, r = first snapshot pre_close / carried close (double).
- Evidence: EX_RIGHTS.md: fitted from one stock-day (601816 on 1203, ratio 65/66), not read in the binary; zzab2 on four
  more stock-days; a 9-digit decimal of r costs rows.
- (a) r from pre_close vs from the CED adj factor vs from the exchange ratio.
- (b) Every ex-rights stock-day in the replay range (cash dividends, bonus shares, rights issues separately).
- (c) The state loader in libCtePolicyBTE.so (where carried keys are read); search for a pre_close read in the
  loader.
- (d) Keep carried averages comparable across a price-base change. Test (b).
- Who: 22.

### E76. Ex-rights detection key
row: factor / SHARED / detection key
- Constant: carried close = seed key zzxu.last.
- Evidence: EX_RIGHTS.md Detection: equals pre_close on 299 of 299 normal stocks; PM's own test unread.
- (a) / (b) / (c) / (d): as E75.
- Who: 22.

### E77. Ex-rights key list
row: factor / SHARED / rescaled key list
- Constant: zzxu, zzpk, zzvx, zzmh.hm, zzeg.c.low, zzup, zzhj.c, zzxo, zzab, zzba rescaled; zzeg.c.high,
  zzeg.c.rEma.sum, zzvm.c.re.sum not.
- Evidence: EX_RIGHTS.md Keys, each confirmed by the columns it closes on the ex-rights stock.
- (a) Toggle each key on every ex-rights stock-day.
- (b) Bonus-share days (large r) separate keys best.
- (c) The loader's key list (strings) in the binary.
- (d) A list kept by hand is likely; a list missing zzeg.c.high looks like an omission. Test via (c).
- Who: 22.

### E78. Channel rescale
row: factor / SHARED / channel rescale
- Constant: chan.bin rescaled with the carried state.
- Evidence: EX_RIGHTS.md Status. Tests: E75, E79.
- Who: 22.

### E79. Day-after open channel
row: factor / SHARED / day-after open channel
- Constant: zzeg / zzeg2 open channel widened by yesterday's exchange high / low x r.
- Evidence: EX_RIGHTS.md Keys (601816 1204 exact; zzeg2 1,726 -> 119 rows).
- (a) With / without the widening.
- (b) More ex-dates.
- (c) zzeg ctor / loader.
- (d) Likely an artefact of double adjustment.
- Who: 22.

### E80. Prior-bar factor lag
row: factor / SHARED / prior-bar factor lag
- Constant: each previous day's bar put on today's base with the adj factor of the day before it.
- Evidence: PM_QUIRKS 30 ("reproduced in lake.py chan_factors"; 000333 1203, 002532 / 002001 1201).
- (a) Own-day factor vs previous-day factor.
- (b) Dividend inside the 3-day window.
- (c) ZZEG2's channel builder.
- (d) An off-by-one in the producer. Test (b).
- Who: 22.

### E81. ZZSA high / low source
row: factor / ZZSA / high / low source
- Constant: H / L = the snapshot's own day high / low fields.
- Evidence: ZZSA.md "Rule (as the engine implements it; fitted to PM's output)"; Open: inputs come from PM's output.
- (a) Snapshot fields vs trade-widened extremes (as ZZBA / ZZEG).
- (b) Stocks whose high prints between snapshots.
- (c) Read slot 5 / slot 7 inputs.
- (d) Room to the day's extremes. Test via (c).
- Who: 22.

### E82. ZZSA output form
row: factor / ZZSA / output form
- Constant: a = (H - r) / r, b = (L - r) / r.
- Evidence: ZZSA.md Rule (fitted to PM's output).
- (a) Divisor r vs q, binned vs current H.
- (b) Early-day rows with few bins.
- (c) Slot 7 listing.
- (d) As E81.
- Who: 22.

### E83. ZZBA price Ema half-life 300
row: factor / ZZBA / price Ema half-life
- Constant: zzba.p half-life 300 s, code constant, no cfg key.
- Evidence: ZZBA.md Open 1: "the range input and the half-life are fitted to PM's state dumps, not read".
- (a) Scan 240 .. 360 against .jz Ema sums / weights.
- (b) Long quiet spells (decay differences grow).
- (c) Find the half-life literal near ZZBA's push (ctor or slot 3 / 5).
- (d) 300 s recurs as a default (ZZMH ctor default 300). Test whether ZZBA's ctor loads the same K.
- Who: 22.

### E84. ZZBA range Ema half-life 300
row: factor / ZZBA / range Ema half-life
- Constant and tests: as E83 (one fitted half-life per ZZBA.md).
- Who: 22.

### E85. ZZXU off-side band rewrite
row: factor / ZZXU / ratchet rule
- Constant: dir-side band ratchets; off-side band rewritten from the basic band each update.
- Evidence: ZZXU.md Open 2: fixed by PM's state, not re-read; Open 1: day-end state does not agree with PM's .jz.
- (a) Variants of the rewrite on rows inside the band.
- (b) Trend reversals.
- (c) Re-read step 5.
- (d) SuperTrend convention. Test via (c).
- Who: 22.

### E86. ZZVX output order
row: factor / ZZVX / range series O
- Constant: chain O on the carried running range feeds model column zzvx.a.
- Evidence: ZZVX.md Open 1: the output order is fixed by PM's values.
- (a) Swap out[0] / out[1].
- (b) Rows where the range does not move (zzvx.a exactly 1).
- (c) Read slot 7 order.
- (d) Convention.
- Who: 22.

### E87. ZZUP orientation
row: factor / ZZUP / output form
- Constant: mean(fast) / mean(slow).
- Evidence: ZZUP.md Open 1: which member is fast is not mapped; orientation fitted to PM's output.
- (a) Both orientations.
- (b) Trending days.
- (c) Map [0x108] / [0x138] to their half-lives.
- (d) Trend ratio. Test via (c).
- Who: 22.
- Result: settled from the binary (c). TermZZUP's constructor (libCtePolicyBTE.so 0x11aec0) reads cfg term keys hls
  into the Ema at [0x100] and hlf into the Ema at [0x130], each with a built-in default equal to the cfg value; slot 7
  divides [0x130]'s mean by [0x100]'s. So out = mean(hlf Ema) / mean(hls Ema), fast over slow, as the engine has it.
  The half-lives are config, not code constants (PARAM_CATALOG provenance read-config).

### E88. ZZRG deviation scaling
row: factor / ZZRG / deviation scaling
- Constant: push (P - m)^2 / m.
- Evidence: ZZRG.md Open 1: the push matches PM's output; the second divsd not read.
- (a) / m vs / m^2 vs none.
- (b) High- vs low-priced stocks (scale 1 / sqrt(price)).
- (c) Read slot 5's second divsd.
- (d) Possibly unintended. Test IC of the scale-free form.
- Who: 22.

### E89. ZZQF swing list length
row: factor / ZZQF / swing list length
- Constant: output list truncated to 6 entries (pending extreme + 5 swings); 5 c / d outputs.
- Evidence: ZZQF.md Open 1: output lists fitted to PM's output, not read from slot 7.
- (a) Lengths 4 .. 8.
- (b) Choppy days with many swings.
- (c) Read slot 7.
- (d) Fixed output width. Test via (c).
- Who: 22.

### E90. ZZQF one-sided quote
row: factor / ZZQF / one-sided quote
- Constant: the side that quotes is the mid.
- Evidence: ZZQF.md Open 3.
- (a) Skip vs side-as-mid.
- (b) Limit-locked stocks.
- (c) Read the one-sided branch.
- (d) Artefact (PM_QUIRKS 28 pattern).
- Who: 22.

### E91. ZZQF c_k skip
row: factor / ZZQF / c_k skip
- Constant: c_k = v(head) - v(LA[k+1]); the head's neighbour skipped.
- Evidence: ZZQF.md Open 1 (fitted).
- (a) Skip / no skip.
- (b) Short swing lists.
- (c) Slot 7.
- (d) None apparent.
- Who: 22.

### E92. ZZQF first direction
row: factor / ZZQF / first direction
- Constant: the second distinct estimate sets the first direction by sign.
- Evidence: ZZQF.md Open 2: 0x106f60 not read; the engine takes the sign of the move.
- (a) Alternatives (threshold crossing first).
- (b) Days opening flat.
- (c) Read 0x106f60.
- (d) None.
- Who: 22.

### E93. ZZBS output cadence
row: factor / ZZBS / output cadence
- Constant: the pair output only on the first row of a new bin, 0 otherwise.
- Evidence: ZZBS.md Open 3: the listing was read as a cached pair returned between bins; the engine's 0 between bins is
  what PM's output shows; to reconcile.
- (a) 0 vs held value between bins.
- (b) Rows right after a bin change.
- (c) Re-read [0x180] / [0x188].
- (d) Likely an artefact (PM_QUIRKS 10).
- Who: 22.

### E94. ZZBS window bounds
row: factor / ZZBS / window bounds
- Constant: window = B[s, k - 1), requires >= 3 bins, m = k.
- Evidence: ZZBS.md Open 3: listing read as m = min(k, last1, last2); the engine's m = k is what output and window
  probes show.
- (a) m = k vs min(...).
- (b) Bins with no trades.
- (c) Re-read the cmovle.
- (d) Growing window from the open. Test a rolling window by IC.
- Who: 22.

### E95. ZZBT side inclusion
row: factor / ZZBT / side inclusion
- Constant: the level at P counts on both sides (inclusive).
- Evidence: ZZBT.md Open 1: the asm was read as strict predicates; the engine's inclusive sides are fitted.
- (a) Strict vs inclusive.
- (b) Trades exactly at P.
- (c) Re-read 0x135110.
- (d) None.
- Who: 22.

### E96. ZZBT no-level fallback
row: factor / ZZBT / no-level fallback
- Constant: lowest price in the whole map when no level has positive weight.
- Evidence: ZZBT.md Open 1 (fitted; listing suggests a pointer starting at the highest node); PM_QUIRKS 2.
- (a) Lowest / highest / none.
- (b) Thin books at the open.
- (c) Re-read 0x135110.
- (d) Artefact.
- Who: 22.

### E97. ZZEG Ema half-life 300 (zzeg2)
row: factor / ZZEG / Ema half-life
- Constant: zzeg2 has no hl key; 300 s assumed as the ctor default.
- Evidence: ZZEG.md: "its half-life is the ctor default" (value not given); zzeg_pm.hpp: graded .71 at hl 300, .41-.73
  over hl 30 .. inf, "under grade". The 300 is borrowed from other ctor defaults (ZZMH.md: ctor default 300).
- (a) Scan hl 60 .. 1200; sharp = one hl clearly best.
- (b) Days with a wide channel.
- (c) Read ZZEG's ctor default K.
- (d) Shared default. Test via (c).
- Who: 22.

### E98. ZZFQ touch rule
row: factor / ZZFQ / touch rule
- Constant: limit orders, cancels found in the book and trades touch a bucket; market / best-own orders do not.
- Evidence: ZZFQ.md Open 1: touched-bucket rule, limit-order test, first-bin skip and slot 4's price fitted to PM's
  output and traces, not read.
- (a) Variants per record kind.
- (b) Stocks with many best-own orders (SZ).
- (c) Read slot 2 / slot 4.
- (d) None apparent.
- Who: 22.

### E99. Pre-open byte flags assumed off
row: factor / SHARED / pre-open byte flags
- Constant: per-family BYTE flags that would let pre-open snapshots push are taken as off.
- Evidence: ZZAB.md Open 2 ("assumed off"), ZZPK.md Open 1, ZZFB.md Open 2.
- (a) Probe CRUCIBLE_ZZPK_PRE and the same per family.
- (b) Days with auction price moves.
- (c) Find the writer of each flag (ctor).
- (d) None.
- Who: 22.

---

## Low priority

### E100. ZZMH m binding
row: factor / ZZMH / m
- Constant: +0x100 <- "m" (output divisor).
- Evidence: ZZMH.md: key strings at f8d9b / f8df5 not read byte-exact, binding inferred.
- (a) Swap m / s.
- (b) None (pure scale).
- (c) Read the strings byte-exact.
- (d) Scale only; irrelevant to a tree model of our own.
- Who: 22.

### E101. ZZMH s binding
row: factor / ZZMH / s
- Constant: +0x108 <- "s" (drawdown scale), the other half of E100's binding.
- Evidence: ZZMH.md (binding inferred; key strings at f8d9b / f8df5 not read byte-exact).
- (a) Swap m / s; only the pair assignment is in question.
- (b) None (both are pure scales).
- (c) Read the key strings byte-exact.
- (d) Scale only.
- Who: 22.

### E102. ZZSQ minimum age cut 0.1 s
row: sampler / ZZSQ / min_age_cut
- Constant: candidate: drop makers younger than 0.1 s.
- Evidence: STATIC_INPUTS.md ZZSQ (2026-12-12): ratio crosses 1.000 near 0.08 s; near-exact share peaks at 0.1 s (rel
  1e-3 .10-.13 vs .01); spearman falls; exact stays 0. Not confirmed.
- (a) Scan 0 .. 0.3 s in 10 ms steps.
- (b) Fleeting-order-heavy stocks.
- (c) Producer code.
- (d) Filter flash orders. Test by IC.
- Who: 22.

### E103. ZZDS vr scale 240
row: sampler / ZZDS / vr_scale
- Constant: vr = 240 x the sum (producer side); the consumer reads sqrt(vr / 240) (read in ZZSO / ZZLF).
- Evidence: STATIC_INPUTS.md (approximate).
- (a) Factor ratio PM / ours across stocks (should be exactly 1 if 240 is right).
- (b) None.
- (c) Producer code.
- (d) 240 = minutes in the session: a per-minute variance scale. Test via (a).
- Who: 22.

### E104. 1min_src edge rules
row: sampler / 1min_src / edge_rules
- Constant: the bar edge rules of PM_DATA.md 3.
- Evidence: PM_DATA.md 3 / STATIC_INPUTS.md 3: exact on every field.
- (a) Already exact; scan only if a new day fails.
- (b) Half-open edges at 11:30 / 15:00.
- (c) Producer code.
- (d) Standard minute bars.
- Who: 22.

### E105. Label units: fraction, near zero mean
row: model / label / units
- Constant: the label is a return fraction with near-zero mean.
- Evidence: TRAIN.md "Not known": tree-0 leaf means s1 -1.21e-4 .. s4 -2.60e-5; leaf spread consistent with fractions.
- (a) Compare leaf scales with bp and fraction labels in a retrain.
- (b) None.
- (c) Training config.
- (d) Demeaned or hedged returns. Test hedged vs unhedged retrains.
- Who: 22.

### E106. alpha_dur key mapping
row: strategy / trader / fac[i].alpha_dur
- Constant: the key-to-dur mapping is ASSUMED; absent in PM's files.
- Evidence: PARAM_AUDIT_STRATEGY.md table 1; RUN_S_PLUGINS.md 4 (read without a default, absent from both files).
- (a) Infer dur from 224 logs (alpha age at Check).
- (b) Alphas arriving late relative to the book.
- (c) qAlpEngine ctor: where the value comes from when the file lacks the key.
- (d) Window in which an alpha belongs to a book.
- Who: 22 (224 logs).

### E107. ZZVX engine fallback half-life 30
row: factor / ZZVX / engine fallback hl
- Constant: 30 when the private file lacks zzvx.hl.
- Evidence: catalog note "fitted to PM's day-end file"; ZZVX.md Open 2 (which cfg key sets the half-life unread).
- (a) Scan 10 .. 120 against .jz.
- (b) None.
- (c) ZZVX ctor.
- (d) None.
- Who: 22.

### E108. ZZUP carry rescale
row: factor / ZZUP / carry
- Constant: zzup.pf / ps carried and rescaled on ex-rights days.
- Evidence and tests: E75, E77.
- Who: 22.

### E109. ZZXO carried tail
row: factor / ZZXO / carried tail
- Constant: tail = last price at the last 30 ten-second marks up to 14:57:00 local.
- Evidence: ZZXO.md Open 1: "is a guess".
- (a) Other end times / grids against PM's .jz zzxo.r.*.
- (b) Stocks with no trades near the close.
- (c) The evening job's dump of zzxo.r.
- (d) Continuity across days.
- Who: 22.

### E110. ZZHJ reference sample grid
row: factor / ZZHJ / reference sample grid
- Constant: 16 sample times 30 s before each quarter-hour end (last 14:56:30), 474 slots.
- Evidence: ZZHJ.md Day-end key (from PM's .jz contents).
- (a) Other offsets (0 / 15 / 30 / 60 s).
- (b) Days with a gap at a sample time.
- (c) The evening job.
- (d) Quarter-hour reference prices.
- Who: 22.

### E111. ZZFB denominator indices
row: factor / ZZFB / denominator indices
- Constant: A = 399300.SZ, B = 399905.SZ.
- Evidence: ZZFB.md Open 1: names not read; fixed by the output and by .jz bins c3 / c5.
- (a) Other index pairs.
- (b) None.
- (c) Read registry 1b7e10.
- (d) Market-turnover normaliser.
- Who: 22.

### E112. ZZGH trade gate
row: factor / ZZGH / trade gate
- Constant: exchange second in [09:30:00, 14:57:00).
- Evidence: ZZGH.md Open 2 (fitted; day-end state only).
- (a) Scan the end 14:55 .. 15:00.
- (b) Closing-call trades.
- (c) Slot 3 gate.
- (d) Excludes the closing call.
- Who: 22.

### E113. ZZPE file
row: factor / ZZPE / file
- Constant: values match <D>_exp.nc although the ctor names <D>_stats.nc.
- Evidence: ZZPE.md Open 1 (which file the runtime opens is not read).
- (a) Compare with both files.
- (b) None.
- (c) Trace the open call.
- (d) None.
- Who: 22.

### E114. ZZEL a source
row: factor / ZZEL / a source
- Constant: ZZDS samplerS msr.
- Evidence: ZZEL.md Open 1: marked guessed; values match.
- (a) Other ZZDS fields.
- (b) None.
- (c) ZZEL ctor bindings.
- (d) Spread prior.
- Who: 22.

### E115. ZZEL b source
row: factor / ZZEL / b source
- Constant: Barra SRisk of T-1.
- Evidence: ZZEL.md Open 1: guessed.
- (a) Other Barra fields / days.
- (b) None.
- (c) ZZEL ctor.
- (d) Risk prior.
- Who: 22.

### E116. ZZBD trade hook end 14550
row: factor / ZZBD / trade hook end
- Constant: trade pushes up to trading clock 14550 (15:02:30), by analogy with the snapshot gate's 54150.
- Evidence: zzbd.hpp comment only; no spec (design/factors/price.md ZZBD "no spec").
- (a) Scan the end against .jz.
- (b) Late trades.
- (c) ZZBD trade slot.
- (d) None (state only).
- Who: 22.

### E117. ZZTX input
row: factor / ZZTX / input
- Constant: engine reading: cumulative sell VWAP minus buy VWAP.
- Evidence: design/factors/price.md ZZTX ("rule not fitted"); STATUS.md 1 (F every day).
- (a) Candidate inputs against .jz.
- (b) None.
- (c) ZZTX slots.
- (d) State only.
- Who: 22.

### E118. ZZUI window / fast / slow
row: factor / ZZUI / zzui.window / fast / slow
- Constant: Kaufman adaptive average constants (guessed).
- Evidence: design/factors/price.md ZZUI ("guessed"; "whether it is Kaufman at all").
- (a) Fit Kaufman vs other adaptive averages against .jz.
- (b) None.
- (c) ZZUI slots.
- (d) State only.
- Who: 22.

### E119. ZZUI dump grid
row: factor / ZZUI / dump grid
- Constant: 10-slot 10-s grid ending 14:57:00 local (guess).
- Evidence: catalog note "guess"; zzui.hpp.
- Tests: as E118 and E109.
- Who: 22.
