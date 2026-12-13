# SCOREBOARD -- every model column against PM

The current grade of the engine against PM's own LightGBM inputs, the open causes, and how the grade is made. History is
in git; this file holds the current state only.

## How the grade is made
- Caveat: PM's binary has no start-of-day reset (docs/specs/INPUTS.md), so a replay seeded with a .jz carries the seed's
  day-level keys into today (docs/PM_DAILY_PIPELINE.md S10). The engine carries them the same way; 224's own .jz does not
  show the carry, so its upstream job starts those keys differently. This touches zzvm, zzvx, zzeg, zzeg2, zzxu, zzmh, zzpk.
- Truth: PM's 209 model inputs per scored snapshot, recorded by the LightGBM capture shim on a PM replay of the day on 97
  (research/pm_capture, docs/PM_RUNTIME_RUN.md). Rows are matched to PM's alpha bit for bit (grade.py).
- The truth replay runs WITHOUT dumpCp: a dumpCp run zeroes zzhj, floors zzxo and shifts zzfb.b (research/pm_daily/dc_day.sh).
- The engine runs on the same rings, the same prod mirror and the same seed .jz (run_cpp --lake --sod-prod --prev), with
  97's research/engine tree md5-equal to the commit graded (docs/PM_DAILY_PIPELINE.md section 3). Every knob at its default.
- Per column (grade.py and `engine --grade` write the same grade_<D>.tsv, checked byte for byte by grade_parity.py):
  exact = float32(engine) == PM (the capture is float32); close = |d| <= 1e-9 max(1, |PM|); max / median |d|;
  pearson / spearman (average-rank ties) over the rows where both are finite.
- Session map (from PM's rows): s1 to 09:40:00, s2 to 10:00:00, s3 to 14:30:00, s4 to the close, a row exactly on a cut in
  the earlier session (1208 / 1209: all cut rows within 1e-9 that way); alpha = mean of 3 fits
  of the session's model (research/pm_capture/alpha_cmp.py).
- Golden freeze (research/pm_daily/golden_check.py): the columns exact on every row both sides have are frozen per day; a
  new grade that drops one fails. PM rows with no engine row are counted separately.

## Seven days (2026-12-10)
Count of the 209 model columns per trading day. "source" = the rings both sides read: verbatim = the day's rings cut from
97's shm; lake = rings rebuilt from the tick lake (no snapshot / tick stamp ties). 1201-1208 graded at 4ac037b.

| day | source | exact >= .99 | exact >= .999 | mean exact |
|---|---|---|---|---|
| 1201 | lake | 209 | 193 | .9998 |
| 1202 | lake | 209 | 206 | .9999 |
| 1203 | lake | 209 | 205 | .9999 |
| 1204 | verbatim | 209 | 202 | .9998 |
| 1207 | lake | 209 | 204 | .9999 |
| 1208 | verbatim | 209 | 191 | .9998 |
| 1209 | - | 209 | 199 | .9998 |

No column is below .99 on any day. Since that grade: zzbt2.h is exact on the rows both sides have (802f48e, h = log(q / P)
divided as PM does); zzoe and zzeg2 are at .9999+ (923b83d, 4ac037b).

Golden freeze -- columns exact on EVERY row both sides have (golden5, base1212e at e5f1269, 2026-12-12), missed cells
over all 209 columns, and PM rows the engine has no row for:

| day | columns exact on every shared row | missed cells | PM rows with no engine row |
|---|---|---|---|
| 1201 | 145 | 44780 | 40 |
| 1202 | 151 | 13614 | 26 |
| 1203 | 151 | 16981 | 56 |
| 1204 | 149 | 22479 | 45 |
| 1207 | 151 | 9223 | 53 |
| 1208 | 111 | 42654 | 64 |
| 1209 | 132 | 33938 | 65 |

Alpha vs PM's no-dumpCp replay, route fixed (a row on a session cut belongs to the earlier session), 1201-1208: PM's captured inputs
reproduce it on every day (max ~1e-12, 0 rows > 1e-4); ours p99 1.2-1.5e-13, rows > 1e-4 per day 88 / 1 / 33 / 30 / 3 / 3
(1201: 000002 14:51-14:56, zzuc + zzho; 1203 / 1204 / 1208: the ex-rights zzba / zzeg / zzab2 rows; the 13:00 zzyg / zzwj rows;
a few zzwa.f-h / zzxc.a-d rows).
Alpha (1208, base1212h, PM's tk5m models through research/train predict, vs PM's no-dumpCp replay alpha): p99 |d| 1.2e-13;
PM's own captured inputs give the same; all our feature misses together add 3 rows > 1e-4. PM's 224 LIVE alpha (qd_alpha) differs
from that replay on the same row set: 42726 rows > 1e-4, large at 09:30 and decaying through 10:00, persistent all day on a
few stocks, small bumps at 13:00 and 14:50 (an open / carried-state difference between PM's live and replay runs; cause open,
needs live-side state from 224).

Speed: the bit-identical speedups 50d0bb7 (one walk per side per row) and de37cfc (incremental flat book) are verified;
numbers in docs/PERF.md.

## Rules behind the current grade (all in the code, defaults)
- One-sided book of a stock locked at its limit: PM_QUIRKS 28. A cancel that does not find its order: PM_QUIRKS 29.
  ZZEG2's channel on an ex-rights / dividend day: PM_QUIRKS 27, 30.
- A snapshot and a tick record with one receive stamp: the tick first (ring_export.cpp; CRUCIBLE_TIE=snap is the old order).
- Prior-day table seeks: zzwa, zzal, zzxc, zzqo, zzts on the row's EXCHANGE second; zzdw, zzhi, zzfq, zzuc on the local one
  (daytab.hpp tab_seek; e5f1269: 40 golden columns added, none lost). An SH snapshot stamped xx:x4:59 arrives after the
  5-minute edge in local time.
- Order ages (zzyj, zzag, zzie): an order that arrived during the lunch break is aged from its true local arrival, not from
  the trading clock's 11:30:00 clamp (hob.hpp ord_wall; 7 days: 174060 -> 118384 missed cells, zzag2 and zzyj nearly closed).
- The zzht / zzeu / zzfe snapshot rings admit snapshots by the exchange second (PM_QUIRKS 32).
- Empty running stats (zzor; zzyj's live-band terms): before the first observation PM's band is 0 -+ 0, so every resting order is
  "above" (601788 1204 09:30:00: float32(-20/37), the order-count imbalance); fixes every 09:30:00 cell of zzor.a, zzor2.a,
  zzyj.c, zzyj2.c.
- SH L3 records of one stock and one exchange time in biz_index order; PM forgets an order the queue-ahead drop removed
  (a3a8d53).
- Book vs exchange (arrival-cross census, CRUCIBLE_TRACE_XC, base1212q, 7 days): 1.2-1.5 % of SZ arrival crosses take a
  different maker set than the exchange's trade records name (stream order vs exchange time, the market over-sweep, FIFO at a
  price), but at most 0.5 % of those mismatches sit near a missed cell: PM's book departs from the exchange the same way ours
  does. Not a target. 002384 1204 zzop.a (334) is parked: its extra near-zero pushes come out of that shared cascade, and
  neither the queue-ahead drop nor the purge is involved.
- ZZSO's book mid skips a level at the market price (bid 1e6 / ask 1 tick: a market order's remainder, which PM's book holds
  there too, as zzqo.e's amounts show); base1212q (3674ce9): 7 days 52,217 missed cells, golden17 (1,178 pairs) frozen.
- 2026-12-13: our CED store wired in (only zzwa moves, one stock a day on a later Wind freeshare revision); the zzyg / zzwj /
  zzpz morning ring bound is inclusive at 41550 (PM_QUIRKS 36; 52,217 -> 40,971); zzeg2 widened by the eg-open bar the day
  after an ex-date (CRUCIBLE_EG_OPEN2=1; 601816 1204 1,726 -> 119). base1213a + f48eb53: 7 days 39,364 missed cells
  (=2 graded 40,740, broke 1201), 164 / 209 columns exact on all 7 days. Largest left: zzpz.b / d, zzeg, zzwa.f-k, zzwj.
- An SZ order whose own fill (or cancel) reached us before its order record crosses / rests only the rest (CRUCIBLE_H3 net,
  SZ only; 300394 1209: a fill 954 ns ahead of its order, the only one in 7 days; 55,901 -> 52,260, golden15 kept).
- zzbs / zzbs2: a trade-notional bin with no trade yet counts 0, and b is computed without the least-traded guard (60bb1e6;
  1209 zzbs2.b 1,631 -> 98). zzho: the cancel of a priced SZ market order pushes 0.9 (PM_QUIRKS 35; 7 days 59,559 -> 55,901,
  zzho / zzho2 only, golden14 kept).
- Queue-ahead drop off the order's price (PM_QUIRKS 34): a continuous-session trade that names an order at a price other than
  its resting price also clears the trade price's level (CRUCIBLE_BOOK_AHEAD default cont, 8309ce2; 7 days vs base1212l:
  1201 23,960 -> 6,818, 1208 24,271 -> 9,410, other days unchanged, no column worse, no golden12 cell lost, 54 newly exact).
  Market orders: PM sweeps at arrival exactly as we do; the exchange rests ~1.1k counterparty-best remainders a day that both
  books sweep away (defer / touch / phantom / lazy all refuted).
- ZZOE: c is the level the order came to REST on (a best-own order rests at its side's best, a market order nowhere).
- ZZBT: the level at the price counts on both sides of the lookup; h = log(q / P).
- ZZBS: the window is [s, k - 1) whatever the samplers have filled.
- ZZLF: the mid is the book's, not the snapshot quote's.
- ZZXT: the two Emas start with the prior as one push at session time 0; the running mean is PM's recurrence.
- ZZGH: a skipped sampler bin is filled with the side's last trade amount. zzhx / zzzs honour loadCp.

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

## Alpha on our rebuilt hstats tables (2026-12-11)
Replay 1204 with PM's model; the engine reads OUR rebuilt tables (data to 1203, rules in STATIC_INPUTS.md) in place of
PM's sod-1204 files, one family at a time and all at once. A swapped file is PM's file with only the rebuilt fields
overwritten. Not rebuilt (PM's kept): ZZWA, ZZAL, samplerR, ZZMS bs bm bl, ZZQI s. 278,569 rows.

| run | vs R0: \|d\| <= 1e-9 | pearson vs R0 | model columns that lost their exact match |
| --- | --- | --- | --- |
| R0 PM's tables | (vs PM .9972) | (vs PM .9998) | -- |
| ZZXC + ZZTS | .9891 | .999998 | zzts, zzxc.b / d (-.03 to -.04) |
| ZZQO (80 ms) | .9797 | 1.000000 | zzqo.d |
| ZZMS | .2927 | .999909 | zzwa.k |
| ZZUG | .0955 | .999707 | zzuc.c / d / f, zzxt3, zzyj3-5, zzlk* |
| ZZGW | .1514 | .999338 | zzfq.b / e |
| ZZHL | .3997 | .999315 | zzdw |
| ZZQI | .0801 | .999161 | zzpp a / b / e, zzpp2 d / e |
| ZZVC | .0047 | .998528 | zzhi / zzhi2 b, c, h, i (e / f / l partly) |
| ZZSQ | .0539 | .997514 | zzop i / j, zzop2.b |
| all at once | .0001 | .992905 | 37 columns |

Improved since: ZZSQ and ZZGW as 3-day means: damage .0025 -> .00012 and .00066 -> .00011.
All families with the best rules at once (SQ / GW / QI / UG 3-day means, VC 22-day median; RA2): pearson vs PM .9974, vs R0 .9976 (damage .0071 -> .0024); the rest is mostly HL, VC, QI.
RA3 (+ ZZQI a / b / c as 3-day means of zzie.a / b / c, ZZHL n as a 3-day mean): pearson vs PM .9978, per-mark spearman .9972.
Damage (1 - pearson) adds up: the singles sum to ~.0066, all at once .0071. Order of damage: ZZSQ > ZZVC > ZZQI >
ZZHL ~ ZZGW > ZZUG > ZZMS > ZZXC / ZZTS ~ ZZQO ~ 0. All at once, per 30 minutes vs PM: .975 at 09:30 and .973 at 11:30
(the worst), .994-.998 elsewhere.

## State grade (engine day-end state vs PM's end-of-D .jz)
Engine seeded with sod/<D>.jz, same rings; its day-end state against the end dump of a PM replay of D started from the
production files (research/engine/eng_vs_jz.py). 1204: 46 terms, 7830 keys (11 PM only, 298 engine only), 27 terms
bit-exact on >= .999 of keys x stocks. The answer file matters: the end dump of the capture run itself is a different
state and must not be used.

Three terms are low on every graded day (1208, 1209 checked key by key) and are parked as how PM's end dump is written,
not a matrix rule; their matrix columns grade exact:
- zzhx: every Ema .t is 180 s of trading clock earlier in PM's dump, and PM writes 7 keys we do not (lp, pEma.*, rdEma.*).
- zzui: er / k / r.wgt small differences, r.t off on a few stocks.
- zzfb: the market-wide c5 table in PM's end-of-D dump is the engine's end-of-(D-1) table rounded to 100, i.e. PM dumps
  it one day behind.

## Open causes (current)
Rows:
- PM scores a snapshot when its cumulative amount, bid1 size or ask1 size changed. Exact one way: 0 changed-but-unscored
  snapshots on 1204.
- PM also scores 26-65 quote-only snapshots a day that this test skips. Their rule is open: a per-stock item posted
  upstream of PM's worker. Counting an L1 price move (CRUCIBLE_ROW_L1PX=1) is refuted: it fixes 44 of the 45 on 1204 but
  adds 1,461 rows PM does not score.

Columns between .99 and .999, by what the missed rows share:
- stock 002384 on 1201 / 1207: zzaa, zzuc, zzqo.c.
- the 11:30 lunch boundary: the zzyj family, zzag2.
- the 13:00 afternoon open: zzho, zzyg, zzfe, zzeu.
- the first ten minutes: zzeg, zzeg2.
- 601916 at 09:30 on 1209: zzal, zzwa, zzxc.
