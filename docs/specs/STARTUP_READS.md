# Static reads -- what each term reads from the daily files, the engine next to PM

ZZSO and ZZLF had every intraday rule right and one constant wrong: the value read once at construction (which file,
which field, which row, which transform). A column can sit at pearson .95 with such an error. This file lists every
static read the engine does, so that each can be checked against PM's own read (a start-up probe of the table open /
field lookup 0x136230 / value read 0x1362c0 with the caller and the next arithmetic). "PM" is filled only where the
read was traced or confirmed bit for bit; an empty PM cell is unverified, whatever the column's grade.

Two files exist per table family: `hstats/HS300/<FAM>/<data day>/sampler.nc` (the day's own statistics, coarser time
rows) and `hstats/sod/HS300/<FAM>/<D>/samplerS.nc` (the pre-open table most terms read). A term may read either.
"row at t" = the table's seek at the record's local time (TABLES.md; end-labelled tables take the first label >= t).

## 1. Read once per stock (constants)

| term | engine: file / field / row | engine: transform | PM | status |
|---|---|---|---|---|
| ZZSO band scale | ZZDS sampler.nc of the latest data day before D, `vr`, first row | sqrt(v / 240) | the same (ctor read + divsd 240 + sqrtsd; exact on 2 stocks x 2 days) | confirmed |
| ZZLF ladder scale | the same value as ZZSO's | sqrt(v / 240), no scale when <= 0 | the same (ctor's field label is `vr`) | confirmed |
| ZZQF threshold (terms with an int jumpval) | ZZDS samplerS, `h`, row 0 | 0.01 / h | ctor reads key `h`; 1203 / 1204 columns at 1.000 / .997-.999 | confirmed (which dated folder: unverified, two folders differ on 205 of 300 stocks) |
| ZZWF thresholds | ZZCR samplerR of the latest folder before D, `ab.<q>` buy / `as.<q>` sell, the stock's one row | none | the same (PM's push bracket holds only that column) | confirmed |
| ZZOP priors | ZZSQ samplerS, `ab` / `a` / `b`, its one row | none (pushed at clock 0) | the same, bit for bit (start-up trace) | confirmed |
| ZZEL a | ZZDS samplerS, `msr`, row 0 | none | -- | unverified (field marked guessed) |
| ZZEL b, ZZZL beta | barra `_stats.nc`, `SRisk` / `PBeta` | none | -- | unverified |
| ZZPE a..e | barra `_exp.nc`, five style exposures | none (0 for a stock not in the file) | zzpe.a equals float32(STREVRSL) on sampled stocks | partly confirmed |
| ZZWA free float | CEDxr4d daily `_SOD.nc`, `freeshare` | none | fs equal on every traced row | confirmed |
| ZZXT mode 0 | ZZUG samplerSS, `cd`, row 0 | none | the ctor reads `cd` AND `ab` at row 0 (every instance, values equal the cube's); the engine does not read `ab` | `cd` confirmed; `ab`'s place in the formula open |
| ZZYJ bounds | ZZUG samplerSS, `m` / `s`, row 0 | none | the ctor reads `ab`, `s` and `m` at row 0; the engine does not read `ab` | `m` / `s` confirmed; `ab`'s place open |
| ZZUC scale | ZZUG samplerS, day mean over all rows of `cd` / `c` / `d` | none | the same, bit for bit (start-up trace) | confirmed |
| ZZFQ scale | ZZGW samplerS, day mean over all rows of `qab` / `nab` | none | the same, bit for bit (start-up trace) | confirmed |
| ZZHI aggregates | ZZVC samplerS, day mean of `ab a b cd c d` (two instances) | none | the same, bit for bit (start-up trace); ZZVC only | confirmed |
| ZZJA | ZZJAH (ours, from 1min_src p1..pN) `h<N>` and the sod key `zzja.s<N>` | cum amount / h x s, signed sqrt | 1203 capture | confirmed |
| ZZZL references | CEDxr4d daily SOD / EOD p1..p3, 1min_src p1..p3, index files | chain of ret_adj factors | spec | unverified bit for bit |

A "day mean" is PM's aggregate read 0x1367b0: the plain forward sum of the cube's rows as doubles divided by the row
count (bit-exact on all 300 stocks; a reversed or pairwise sum, a multiply by 1 / n or a float32 sum does not reproduce
it). The engine computes it the same way (zzhi::day_mean, zzfq::divisors).

## 2. Read at the current time (per row or per record)

| term | engine: file / field | engine: row | PM | status |
|---|---|---|---|---|
| ZZSO, ZZOE, ZZLF size bound | ZZAC samplerR, `bs.<q>` buy / `as.<q>` sell | the row of the label after the cursor (the current 5-minute bin's), 0 when that label has no row | the same (per-order decisions equal, 0 residual on 4 stock-days) | confirmed |
| ZZFQ baseline | ZZGW samplerS, `qab qa qb nab na nb` | row at t (end-labelled) | row 0 at 09:30:00 confirmed; later rows by the grade (.998) | confirmed |
| ZZAL | ZZAL samplerS `an bn da db`; ZZDS samplerS `mb` | row at t | all eight outputs at 1.0000 | confirmed by the columns |
| ZZWA | ZZWA samplerS `aq bq bn an`; ZZMS samplerS `n` | row at t | the five values equal on every traced call | confirmed |
| ZZUC baseline | ZZUG samplerS `ab a b` | row at t | columns at 1.0000 | confirmed by the columns |
| ZZTS | ZZTS samplerS `q` | row at t | column solved | confirmed by the column |
| ZZDW | ZZHL samplerS `n` | row at t | -- | unverified |
| ZZHI | ZZVC samplerS fields | row at t | -- | unverified |
| ZZIE / ZZXC | ZZXC samplerS `q` / `n`; ZZQI samplerS `s` / `m` | row at t | -- | suspect: zzxc.d is wrong from the first row |
| ZZYG (ZZQO d) | ZZQO samplerS `q` | row at t | -- | unverified |
| ZZZL minute references | ZZZLM (ours, from 1min_src) `s<k>` / `i<k>` | the minute row | spec | unverified bit for bit |

## 3. What the probe has to settle

1. Every row above marked unverified or suspect: PM's file, field, row and the first arithmetic applied.
2. Reads the engine does NOT do: a table or field PM opens that appears nowhere above.
3. Config keys: every key the binary asks for, whether it was present or a built-in default was used, and the keys
   present that nothing reads (names only).
4. Start-up conditions that change a read: the construction time (a table read "at the cursor" depends on when the
   term is built -- a run started mid-day reads another row than one started before the open), the `date` key against
   the system date, the account / data-source mode.
