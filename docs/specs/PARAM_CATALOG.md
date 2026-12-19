# PM parameter catalog

Every parameter of PM's strategy, layer by layer, in one table: PARAM_CATALOG.tsv (825 rows). It lists the config keys
PM exposes AND the numbers and choices PM hard-coded, so we can see what can be tuned, what should become a parameter,
and which design choices are worth testing as alternatives. Meanings of the cfg keys in depth: PARAMS.md.

Values: a number appears only when it is a code literal already printed in the specs / engine source, or a documented
fact. PM's config values stay private ("private"; values derived from them are "private (derived from cfg)").

## Columns

layer (factor / sampler / model / strategy), family_or_component, scope (term), name, kind (cfg = a config key;
table = a prior-day table field or its rule; literal = a hard-coded number; structural = a choice of form), meaning,
value_in_repo, where (spec section or hpp:line), tunable, note.

tunable:
- cfg: already a knob in PM's config.
- should-be-knob: hard-coded, but a modelling choice (window, clip, threshold, lag depth, bin width, exponent).
- fixed: a true constant (unit conversion, ln 2, division guards, exchange rules).
- structural: a choice of form worth testing as an alternative (sum vs mean, per-sample vs per-time weighting, which
  reference price, which clock, which read moment).

## Provenance

Column `provenance` (after `where`): read-binary 408, read-config 232, fitted 112, unknown 41, inferred 20, ours 12.
A read value is evidence; a fitted or inferred one is a hypothesis until tested: docs/specs/FITTED_CONSTANTS.md lists the
119 non-fixed fitted / inferred constants with a sharpness test, a discriminating case, where direct evidence could be,
and the purpose hypothesis. The 41 unknown rows (e.g. ZZUP's 300 / 600 s) first need their provenance settled by reading
the binary.

## Counts

| layer | cfg | should-be-knob | structural | fixed | table | rows |
|---|---|---|---|---|---|---|
| factor (73 families + shared machinery) | 165 | 82 | 281 | 68 | 9 | 605 |
| sampler | 3 | 27 | 34 | 10 | - | 74 |
| model | 30 | 6 | 20 | 8 | - | 64 |
| strategy (run_s) | 18 | 23 | 19 | 22 | - | 82 |

## The levers that matter most (first candidates to test)

Shared, every factor:
- Ema weight per push (per sample) vs per unit time: every Ema mean depends on how often the feed delivers events. The
  biggest single lever against vendor dependence.
- The 20-half-life cut (state silently reset on quiet stocks) and the fixed 14220 s carry rebase (wrong ages on half
  days); PM_QUIRKS 11, 12.
- Accumulators reset at every scored row (ZZQO ZZXC ZZTS) vs fixed time windows; PM_QUIRKS 9, 21.
- Cube-root compression (ZZKP ZZBO ZZPP ZZUC ZZDW): exponent 1/3 as a knob.
- Clips [-5, 5] (ZZOE ZZSO ZZWF ZZRB), [-10, 10] (ZZFQ), [-25, 25] (ZZWA i).

Factors, hard-coded horizons and thresholds:
- ZZWA lag windows 10 / 300 / 60 s and ramps 0.75 / 1.75, 0.7 / 1.8; ZZUP 300 / 600 and ZZBA 300 / 300 half-lives with
  no cfg key; ZZXO window 30 bins; ZZPZ growth threshold 2.0 and ring 10; ZZWJ 60-call normaliser and 4 lookbacks;
  ZZYG 50-snapshot ring split in thirds; ZZHO depth weight 1 - 0.1 per level, cap 9; ZZGH band edges +-0.2 / +-0.6;
  ZZXU 60 s band gate; ZZQF swing depth 5; mean +- 1 sd bands (ZZAG ZZOR ZZXT ZZYJ).
- Structural: ZZJX returns all against the pre-close (its three terms correlate .999); ZZWF ignores a large taker
  order filled by a single trade (PM_QUIRKS 19); ZZXC d divides by n x n.

Samplers:
- Receive cut 22 ms (producer timing, not design), over-days windows (22-day median, 3-day mean) and which table uses
  which, samplerR sampling (~40 / ~100 orders, seeded by day) vs all orders, HS300-only universe, ZZGW half-life 300 s.

Model:
- Session cuts 09:40 / 10:00 / 14:30 / close, 3 fits averaged, trees kept 2000 of 3000 (rule unknown), training window
  (63 / 75 days), rows per session; the label (price, horizon, clock, normalisation) is structural and unknown.

Strategy (run_s):
- GTp cost divisor 1.5, risk-variance divisor 3, position cap 5 x mb, participation share and its 300 s half-life,
  ttHold 6.0 s (a built-in default in neither config file), end-of-day 60 s / 30 s windows, Check EPS 1e-5 s and the
  alpha-to-book pairing rule, the 0.25 clamp and the per-order quantity / notional caps.

## How to use it

Filter PARAM_CATALOG.tsv by tunable = should-be-knob or structural for a family or layer, then test each change by IC
and by the model's out-of-sample performance (docs/design/README.md "Principle"), not by the match to PM. Private
values for a sweep are joined on host 22, never in this repo.
