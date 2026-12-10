# SCOREBOARD -- every model column against PM

The current grade of the engine against PM's own LightGBM inputs, the open causes, and how the grade is made. History is
in git; this file holds the current state only.

## How the grade is made
- Caveat: PM's binary has no start-of-day reset (docs/specs/INPUTS.md), so a replay seeded with a .jz carries the seed's
  day-level keys into today (docs/PM_DAILY_PIPELINE.md S10). The engine carries them the same way; 224's own .jz does not
  show the carry, so its upstream job starts those keys differently. This touches zzvm, zzvx, zzeg, zzeg2, zzxu, zzmh, zzpk.
- Truth: PM's 209 model inputs per scored snapshot, recorded by the LightGBM capture shim on a PM replay of the day on 97
  (research/pm_capture, docs/PM_RUNTIME_RUN.md). Rows are matched to PM's alpha bit for bit (grade.py).
- The engine runs on the same rings, the same prod mirror and the same seed .jz (run_cpp --lake --sod-prod --prev), with
  97's research/engine tree md5-equal to the commit graded (docs/PM_DAILY_PIPELINE.md section 3).
- Per column (grade.py and `engine --grade` write the same grade_<D>.tsv, checked byte for byte by grade_parity.py):
  exact = float32(engine) == PM (the capture is float32); close = |d| <= 1e-9 max(1, |PM|); max / median |d|;
  pearson / spearman (average-rank ties) over the rows where both are finite.
- Session map (from PM's rows): s1 09:30-09:40, s2 09:40-10:00, s3 10:00-14:30, s4 14:30-close; alpha = mean of 3 fits
  of the session's model (research/pm_capture/alpha_cmp.py).

## Six days at 4ac037b (2026-12-10)
The engine with every knob at its default against PM's replay, per trading day. "source" = the rings both sides read:
verbatim = the day's rings cut from 97's shm; lake = rings rebuilt from the tick lake (no snapshot / tick stamp ties).
Truth = a PM replay WITHOUT dumpCp (a dumpCp run zeroes zzhj, floors zzxo and shifts zzfb.b; research/pm_daily/dc_day.sh).
| day | source | exact >= .99 | exact >= .999 | mean exact |
|---|---|---|---|---|
| 1201 | lake | 209 | 193 | .9998 |
| 1202 | lake | 209 | 206 | .9999 |
| 1203 | lake | 209 | 205 | .9999 |
| 1204 | verbatim | 209 | 202 | .9998 |
| 1207 | lake | 209 | 204 | .9999 |
| 1208 | verbatim | 209 | 191 | .9998 |
No column is below .99 on any day. Between .99 and .999 on at least four of the six days, one: zzbt2.h .9976-.998.
What was found on 12-10 (each graded on all six days, no column down):
- ZZOE: c is the level the order came to REST on (a best-own order rests at its side's best, a market order nowhere),
  not a search of the record's price field: zzoe .997-.999 -> .99995+;
- ZZEG2: the 3-day channel moves to the new base on an ex-rights day (f4f7b21) and takes PM's one-day-late
  dividend factors (PM_QUIRKS 30): zzeg2 .9956-.9988 -> .99995+ (1204 .9987 and 1202 had no factor change).
- ZZGH: a skipped sampler bin is filled with the side's last trade amount (ed72100); zzhx / zzzs honour loadCp.
What was found on 12-09, in the order it moved the counts (each graded on at least three days, no column down):
- the one-sided book of a stock locked at its limit (PM_QUIRKS 28): about thirty columns per locked stock;
- a snapshot and a tick record with one receive stamp: the tick first (ring_export.cpp): zzow2, zzbo, zzba, zzcb, zzro.e, zzro2.c;
- truth from replays without dumpCp: zzhj, zzxo, zzfb.b on every new day;
- ZZBT: the level at the price counts on both sides of the lookup: zzbt2.h .98 -> .998;
- ZZHO: a cancel that does not find its order pushes 0.9 (PM_QUIRKS 29): zzho, zzho2 .92-.96 -> 1.000;
- ZZBS: the window is [s, k - 1) whatever the samplers have filled: zzbs.b, zzbs2.b .94-.99 -> 1.000;
- ZZLF: the mid is the book's, not the snapshot quote's: zzlf .974-.981 -> 1.0000;
- ZZXT: the two Emas start with the prior as one push at session time 0, and the running mean is PM's recurrence:
  zzxt3 .915-.918 -> 1.0000, the other four zzxt columns .9996-.9999 -> 1.0000.
The tables further down are older (1204, before these changes).

## Alpha from our features (D1, 2026-12-10)
PM's December model (tk5m/202612: four session sub-models x three fits, LightGBM text) scored on our 1204 features
(13f8c5f, float32 as PM feeds them) and compared with PM's alpha, research/pm_capture/alpha_cmp.py, every 10th 3 s mark
(139,625 rows). Python LightGBM differs from PM's own call by ~1e-14 even on PM's own rows, so "same" = |d| <= 1e-9.
Sessions by local time: s1 09:30-09:40, s2 09:40-10:00, s3 10:00-14:30, s4 14:30-14:56.

| | rows with \|d\| <= 1e-9 | \|d\| q99 | pearson | per-mark spearman | decile overlap |
| --- | --- | --- | --- | --- | --- |
| PM's own rows (ceiling) | 1.0000 | 1.4e-13 | 1.0000 | 1.0000 | 1.000 |
| ours, all | .9966 | 1.6e-13 | 1.0000 | 1.0000 | 1.000 |
| ours, s1 09:30-09:40 | .9770 | 5.4e-6 | .9997 | .9999 | .999 |
| ours, s2 / s3 / s4 | .9962 / .9973 / .9993 | ~1.5e-13 | 1.0000 | 1.0000 | 1.000 |

Columns at exact >= .999 carry .969 of the model's split gain; every family's lost gain (share x (1 - exact)) is 0 to
four decimals. The only visible gap is the first ten minutes (zzeg / zzeg2 at the open).

Same day, later fixes: zzbt2.h 1.0 on rows both have (802f48e: log(q / P) as PM divides). PM-only rows (45 on 1204, 26-65 a
day): PM scores snapshots that our "amount / L1 size moved" test skips, all with a one-side L1 price move; counting an L1
price move (CRUCIBLE_ROW_L1PX=1) fixes 44 of 45 but adds 1,461 rows PM does not score -- PM's rule is still open.

## Totals
Per day, count of the 209 model columns (PM capture vs engine feat/pm-repro e47f3ed, every knob
at its default):
| day | pearson >= .99 | < .99 | exact >= .999 | mean exact |
|---|---|---|---|---|
| 1203 | 209 | 0 | 201 | .9998 |
| 1204 | 209 | 0 | 199 | .9998 |
1203's ex-rights stock (601816, docs/specs/EX_RIGHTS.md) accounts for the step from 185: zzmh, zzxu.a, zzxu.b, zzpk, zzhj, zzup,
zzeg, zzvx.a. 1204 has no ex-rights stock and is unchanged.
The book's queue-ahead drop (docs/specs/BOOK.md) accounts for the step from 192 / 181: zzuc.c, zzuc.d, zzuc.f on both
days and zzqo.c on 1204, no column down.
Exact >= .99 (8ffd89d, tags a8c / a8d): 203 on 1203, 198 on 1204. Below .99 on 1203: zzxt3 .915, zzho2 .945, zzbs2.b .950,
zzho .963, zzlf .976, zzbt2.h .981. On 1204: zzxt3 .916, zzho2 .921, zzho .946, zzow2 .952, zzbs2.b .965, zzlf .974,
zzbt2.h .979, zzro.e .983, zzbo.c .984, zzro2.c .988, zzbo.a .990. These are the work list; a column between .99 and
.999 waits.
mean exact = the sum of the columns' exact shares / 209 (208.68 and 208.12). Exact >= .999 counts the unrounded share
(grade_loop); the per-column tables below print 3 decimals, so the list of exact columns below is the 170 at >= .9995 and
the 11 columns between .999 and .9995 show as 0.999 in the tables. The grades run on 1203 and 1204 only.
Alpha on 1204 (alpha_cmp, the engine's matrix through PM's tk5m 202612 models vs PM's captured alpha, 139625 rows):
pearson .9997, per-mark spearman .9998 over 475 marks, decile overlap .997; |d| <= 1e-9 on .8185 of the rows, |d| q50 /
q90 / q99 2.4e-14 / 9.4e-7 / 2.1e-5. By session: s1 .9996, s2 .9999, s3 .9997, s4 1.0000. By half hour .9997-1.0000,
except the 267 rows of 11:30 at .9979. Share of the models' gain in columns with exact >= .999: .814.
Gain lost to inexact columns (sum of gain share x (1 - exact)), by family: zzeg .0011, zzag .0008, zzxc .0007, zzho .0004,
zzro .0003, zzow .0002, zzxt .0002; zzbo zzbs zzgh zzuc zzba zzie zzbt .0001 each; the rest < .0001. By column: zzxc.d
.0007, zzeg .0006, zzag.a .0006, zzeg2 .0005, zzro2.c .0003; zzow2 zzxt3 zzho zzho2 zzag.c .0002 each.
1204 is the reference day below (engine = feat/pm-repro e47f3ed on 97 with every probe knob at its default, six-day run tag y1;
the three day columns the tool reads are 1202 / 1203 / 1204). Per-column tables: research/pm_daily/scoreboard.py (dump on 97, md here).
The tables print 3 decimals: a column shown as 1.000 is exact >= .9995 (192 on 1204); 199 are >= .999 unrounded.
Exact >= .9995 on 1204 (192): zzaa.a zzaa.b zzab zzab2 zzag.a zzag.c zzag2.a zzag2.c zzag2.e zzag2.f zzal.a zzal.b zzal.c zzal.d zzal.e zzal.f zzal.g zzal.h zzav zzav2 zzba zzbo.a zzbo.c zzbs.b zzbs2.b zzbt.a zzbt.b zzbt2.a zzcb zzdw zzef zzef2 zzel.a zzel.b zzeu zzeu2 zzfb.b zzfb2.a zzfe zzfe2 zzfq.b zzfq.e zzhi.b zzhi.h zzhi2.b zzhi2.c zzhi2.e zzhi2.f zzhi2.h zzhi2.i zzhi2.l zzhj zzhk.d zzho zzho2 zzht zzhx.d zzie.c zzie2.c zzie3.c zzie4.c zzie5.c zzja zzjb.b zzjb2.b zzjx.a zzjx2.a zzjx3.a zzjx3.b zzko zzkp zzlf zzlk zzlk2 zzlk3 zzmh zzmo zzop.i zzop.j zzop2.b zzor.a zzor2.a zzow2 zzpe.a zzpe.b zzpe.c zzpe.d zzpe.e zzpk zzpp.a zzpp.b zzpp.e zzpp2.d zzpp2.e zzpz.a zzpz.c zzqf.q.a zzqf.q.c1 zzqf.q.c2 zzqf.q.c3 zzqf10.c3 zzqf2.q.c1 zzqf3.q.c1 zzqf4.q.c1 zzqf4.q.c2 zzqf5.q.c1 zzqf5.q.c2 zzqf5.q.c4 zzqf6.q.a zzqf6.q.c1 zzqf7.q.b zzqf7.q.c1 zzqf7.q.c2 zzqf8.q.c1 zzqf8.q.c2 zzqf9.a zzqf9.c1 zzqo.a zzqo.b zzqo.c zzqo.d zzqo.e zzqo.f zzrb zzrg zzri.f zzri2.a zzri2.f zzro.a zzro.b zzro.e zzro2.a zzro2.b zzro2.c zzsa.a zzsa.b zzsa2.a zzsa2.b zzsf.c zzsf.d zzso zzts zzuc.c zzuc.d zzuc.f zzup zzvm zzvm2 zzvx.a zzwa.a zzwa.b zzwa.c zzwa.d zzwa.e zzwa.f zzwa.g zzwa.h zzwa.i zzwa.j zzwa.k zzwf zzwj.a zzwj.b zzwj.c zzwj.d zzxc.a zzxc.b zzxc.c zzxc.d zzxo zzxt zzxt2 zzxt3 zzxt5 zzxt6 zzxu.a zzxu.b zzyg.0.a zzyg.1.a zzyg2.0.b zzyj.d zzyj3.c zzzl.d zzzl.f zzzl2.b zzzl2.c zzzl2.d zzzl2.e zzzl2.f zzzl2.g zzzl2.i zzzs.a

## State grade (engine day-end state vs PM's end-of-D .jz)
Engine seeded with sod/<D>.jz, same rings; its day-end state against the end dump of a PM replay of D started from the
production files (research/engine/eng_vs_jz.py). 1204: 46 terms, 7830 keys (11 PM only, 298 engine only), 27 terms
bit-exact on >= .999 of keys x stocks, mean exact .527. 1203: 26 terms at >= .999.
1204 by term: zzqj zztx zzvm zzhj zzjb zzjb2 zzxo 1.000; zzbd .995, zzpk .995, zzxu .994, zzmh .992, zzvx .991, zzab2
zzcb zzeb zzup zzsa zzsa2 zzzs .990, zzgh .983, zzba .978, zzeg .974, zzgh2 .958, zzui .799, zzfb .667, zzhx .000.
The answer file matters: the end dump of the capture run itself is a different state (half of the shared keys differ and
34 key families are absent) and must not be used.
The three low terms are the same on every graded day (1208, 1209 checked key by key on 12-10) and are parked as how
PM's end dump is written, not a matrix rule: zzhx -- every Ema .t is 180 s of trading clock earlier in PM's dump
(14190 vs 14373, PM's last push near 14:56:30) and PM writes 7 keys we do not (lp, pEma.*, rdEma.*); zzui -- er / k /
r.wgt small differences, r.t off on a few stocks; zzfb -- the market-wide c5 table in PM's end-of-D dump is the
engine's end-of-(D-1) table rounded to 100 (c5.70: PM end-1209 67358194700 = ours end-1208 67358194690.7), i.e. PM
dumps it one day behind. zzfb's matrix columns grade exact, so the lag does not reach the outputs on these days.

## Open causes (current)
- zzuc.c / .d / .f (.997): the book difference behind the earlier misses is closed (the purge on a trade record); what
  is left is not located.
- zzho (.946), zzho2 (.920), zzow2 (.950), zzbo (.984-.990), zzqo.c (.997): one resting order or one record
  on a row (book detail: the cancel skip gate, the level clamp, the out-of-order deferral are not modelled).
- zzxt3 (.916): the formula and the prior are exact on the first call; the timing of the inputs is open.
- zzlf (.974), zzbt2.h (.979), zzro2.c (.987), zzro.e (.982), zzbs (.964-.994): open.
- zzqf on 1204: three columns at .999 and two with a few large misses (zzqf2.q.c1, zzqf5.q.c1); 1203 is exact.
- zzyj (.998-.999): the row at 11:30.
- State: zzhx (the last push's end bound), zzfb (the index-side bins), zzui (first push).

## Shape right, numbers off (pearson >= .9995): a formula / state detail -- 16 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzgh2.b | zzgh | 0.996 | 0.996 | 1.000 | 1.000 |
| zzoe | zzoe | 0.997 | 0.997 | 1.000 | 1.000 |
| zzbt2.h | zzbt | 0.998 | 1.000 | 1.000 | 1.000 |
| zzgh.b | zzgh | 0.998 | 0.998 | 1.000 | 1.000 |
| zzyj2.a | zzyj | 0.998 | 0.998 | 1.000 | 1.000 |
| zzyj5.a | zzyj | 0.998 | 0.998 | 1.000 | 1.000 |
| zzeg2 | zzeg | 0.999 | 0.999 | 1.000 | 0.999 |
| zzop.a | zzop | 0.999 | 0.999 | 1.000 | 1.000 |
| zzpz.b | zzpz | 0.999 | 0.999 | 1.000 | 1.000 |
| zzpz.d | zzpz | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj2.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj4.a | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj4.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj5.b | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj5.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |

## A few huge outliers (pearson < .9, spearman >= .9) -- 0 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|


## Partly right (pearson 0-.9995) -- 1 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzeg | zzeg | 0.999 | 0.999 | 0.999 | 0.998 |

## Inverted or unrelated (pearson < 0) -- 0 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|


## No usable output (pearson NaN: the engine's column is constant / empty) -- 0 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
