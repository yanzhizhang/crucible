# CED `_R` files (`CEDxr4d/daily/<D>_EOD_R.nc`)

What the `_R` revision files in PM's CED tree are, when they appear, what they
change against the base `<D>_EOD.nc`, and who reads them. Scripts:
`rf.py`, `rv.py`, `rm.py`, `lo.py` (read-only, run on 22 against the 23 copy
of `CEDxr4d`, which keeps the original mtimes).

## Inventory

- Every trading day `D` has a `CEDxr4d/daily/<D>_EOD_R.nc` beside its
  `<D>_EOD.nc`. No other `_R` file exists in `CEDxr4d` (daily, sod, index).
- Days `20260916..20261030` were written in one back-fill batch.
- From November on, `D`'s `_R` is written on the evening of `D + 2` trading
  days, at about 20:00-21:00. A late batch shifts it (one `_R` appeared a day
  later than the rule, one came in a weekend batch).
- Size is about the size of the base file (750 KB); the base is written on
  the evening of `D` at about 18:36-19:30.

## Layout

Same as the base: one variable `x` with dims `S` (all A shares plus BJ,
about 5580), `D=1`, `I=1`, `V=13`. The `V` labels differ:

| base `V`     | `_R` `V`       |
| ------------ | -------------- |
| open         | openRw         |
| high         | highRw         |
| low          | lowRw          |
| close        | closeRw        |
| preclose     | precloseRw     |
| adj_factor   | adj_factorRw   |
| maxp_allowed | (same pattern) |
| minp_allowed | ...            |
| vol          | ...            |
| tot          | ...            |
| vwap         | ...            |
| ret_o_pc     | ...            |
| ret_c_o      | ...            |

`_R` adds 2-3 `S` codes against its base (recent listings) and removes none.

## What changes

- About 91% of cells change, on SH, SZ and BJ alike (no exchange is special).
- Price fields: median abs rel change 2e-2 to 7e-2; volume and turnover
  2e-1 to 3e-1; `adj_factor` changes in only about 2% of names.
- The base matches the exchange: base `open` / `preclose` / `high` / `low`
  equal the day's exchange snapshot values for every name checked. `_R` does
  not (e.g. a name opening at 12.24 has `openRw` 11.62 with the same
  `adj_factor`).
- `_R(D)` is not a copy of any base `EOD` within four trading days either
  side (exact share at most 0.02 per field, `adj_factor` excluded).
- So `_R` is a separate series with the base's layout, not a correction of
  the base and not a shifted day. Its producer is not identified.

## Who reads it

- No string in the 224 plugins names `_R`, `EOD_R` or the `EOD` daily path.
  The only `CEDxr4d` paths in the plugins are in `libCtePolicyBTE.so`:
  `daily/<D>_SOD.nc`, `daily/p1..p3/<D>_SOD.nc` and
  `index/daily_eod/p1/<D>.nc`.
- A replay of a day with all `_R` files removed is bit-identical to the same
  replay with them present. PM's alpha path does not read `_R`.
- Consequence for staging: a replay may hold `_R` files written after its day
  (look-ahead by mtime) without effect; no as-of filter is needed for them.
