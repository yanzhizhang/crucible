# PM alpha reproduction: status per family

One row per family that feeds PM's 209 model columns. State of 2026-12-12, seven graded days (1201 1202 1203 1204 1207
1208 1209): every model column of every family is >= .99 exact on every day (exact = share of rows with
float32(engine) == PM's captured model input). The goal is now every column exact on EVERY shared row: "near-miss"
covers any column with a missed row on some day. Numbers, how the grade is made and the open causes: SCOREBOARD.md.
Formulas: the family's spec file in this folder. Inputs: INPUTS.md. Config keys: PARAMS.md.

Status:
- **solved**: no column of the family is in SCOREBOARD's open causes.
- **near-miss**: at least one column is between .99 and .999 on some day; the note says which rows miss.

Engine files are under research/engine/cpp/families/ unless noted. Families listed in `held_families`
(research/engine/cpp/runner.hpp) output NaN unless the run sets CRUCIBLE_UNHOLD=1 (every grade sets it); columns in
`exact_columns` are never held.

| family | status | engine file | note |
|---|---|---|---|
| ZZAA | near-miss | zzag.hpp | all-day cancel counts off by 1-3 from one event: 300122 1208 (book queue-ahead drop, probe CRUCIBLE_BOOK_AHEAD=nobo), 002384 1207 (open) |
| ZZAB | solved | zzab_pm.hpp | |
| ZZAG | near-miss | zzag.hpp | zzag.c / .a fixed at the 09:30:00 row (af031df: 0-4 rows a day left); zzag2: the 11:30 lunch boundary |
| ZZAL | near-miss | zzal.hpp | SH bar-end rows (601916 1209 09:34:59, 601698 1207 09:39:59, 601225 1208 09:59:59): PM's book at row X holds L3 records with exch < X+1 that arrive after the snapshot; probe CRUCIBLE_SNAP_HOLD (02c8c40 / 61d8c7c) in grading |
| ZZAV | solved | outs.hpp | |
| ZZBA | solved | zzba.hpp | |
| ZZBO | solved | zzbo.hpp | |
| ZZBS | solved | zzbs.hpp | |
| ZZBT | solved | zzbt.hpp | zzbt2.h exact on the rows both sides have (802f48e) |
| ZZCB | solved | zzcb.hpp, decoded.hpp | |
| ZZDW | solved | zzdw.hpp | |
| ZZEF | solved | zzef.hpp | |
| ZZEG | near-miss | zzeg_pm.hpp | zzeg ~1e-5 from 09:30 on ex-rights stock-days (601816 1203, 300999 1208, 300124 / 300832 1209) and the day after (601816 1204); the full rescale (EX_RIGHTS.md) is best of the variants tried |
| ZZEL | solved | research/engine/sod.py | |
| ZZEU | near-miss | outs.hpp | the 13:00 afternoon open |
| ZZFB | solved | zzfb_out.hpp | day-end state differs from PM's dump (SCOREBOARD, State grade) |
| ZZFE | near-miss | outs.hpp | the 13:00 afternoon open |
| ZZFQ | solved | zzfq.hpp | |
| ZZGH | solved | zzgh.hpp | |
| ZZHI | solved | zzhi.hpp | |
| ZZHJ | solved | zzhj.hpp, decoded.hpp | |
| ZZHK | solved | zzhk.hpp | |
| ZZHO | near-miss | zzho.hpp | the 13:00 afternoon open |
| ZZHT | solved | outs.hpp | |
| ZZHX | solved | zzuc.hpp | day-end state differs from PM's dump (SCOREBOARD, State grade) |
| ZZIE | solved | zzie.hpp | |
| ZZJA | solved | zzja.hpp | |
| ZZJB | solved | zzjb.hpp | |
| ZZJX | solved | zzjx.hpp | the first row after 11:30 fixed (ae3ca6a: the morning freeze runs through exchange 11:30:01) |
| ZZKO | solved | zzko.hpp | |
| ZZKP | solved | outs.hpp | |
| ZZLF | solved | zzlf.hpp | |
| ZZLK | solved | zzyj.hpp | |
| ZZMH | solved | zzxu_pm.hpp (state: zzmh.hpp) | |
| ZZMO | solved | zzmo.hpp | |
| ZZOE | solved | zzoe.hpp | .9999+ since 923b83d |
| ZZOP | solved | zzop.hpp (+ sod.py for i / j) | |
| ZZOR | near-miss | zzor.hpp | only the 09:30:00 row (ours 0, PM a band; 16-33 stocks a day): which orders PM's stats hold there is open |
| ZZOW | solved | zzko.hpp | |
| ZZPE | solved | research/engine/sod.py | |
| ZZPK | solved | zzpk_pm.hpp | |
| ZZPP | solved | zzhi.hpp | |
| ZZPZ | near-miss | zzpz.hpp | zzpz.b / d on a few STAR / high-price stocks (688506, 600519, 688072 ...) from mid-morning |
| ZZQF | solved | zzqf.hpp | |
| ZZQO | near-miss | zzyg.hpp | zzqo.a / b / e / f off by one order on STAR stocks (688506, 688082); zzqo.c 300122 1208: off by one rested order in 11:12:00-03 (input equals raw; probe CRUCIBLE_ZZQO_TRACE, 9337558) |
| ZZRB | solved | zzrb.hpp | |
| ZZRG | solved | zzrg.hpp | |
| ZZRI | solved | zzri.hpp | |
| ZZRO | solved | zzro.hpp | |
| ZZSA | solved | zzsa_pm.hpp | |
| ZZSF | solved | zzjx.hpp | |
| ZZSO | solved | zzso.hpp | |
| ZZTS | solved | zzts.hpp | |
| ZZUC | near-miss | zzuc.hpp | stock 002384 on 1201 / 1207 |
| ZZUP | solved | zzup.hpp | |
| ZZVM | solved | outs.hpp (state: zzvm.hpp) | |
| ZZVX | solved | zzvx_pm.hpp | |
| ZZWA | near-miss | zzwa.hpp | as ZZAL (SH bar-end rows, CRUCIBLE_SNAP_HOLD in grading) |
| ZZWF | solved | zzwf.hpp | |
| ZZWJ | near-miss | zzwj.hpp | the 13:00 ring cluster; zzwj.a-c on the same STAR stocks as ZZPZ |
| ZZXC | near-miss | zzie.hpp | as ZZAL (SH bar-end rows, CRUCIBLE_SNAP_HOLD in grading) |
| ZZXO | solved | zzxo.hpp | |
| ZZXT | solved | zzxt.hpp | |
| ZZXU | solved | zzxu_pm.hpp | |
| ZZYG | near-miss | zzyg.hpp | the 13:00 afternoon open |
| ZZYJ | near-miss | zzyj.hpp | the 11:30 lunch boundary; zzyj*.a / .c through ZZUG's tables |
| ZZZL | solved | zzzl.hpp | |
| ZZZS | solved | zzrg.hpp | |

State-only families (no model column; checked against PM's day-end .jz, docs/PM_DATA.md section 6): ZZBD (zzbd.hpp),
ZZEB (zzeb.hpp), ZZQJ (zzqj.hpp), ZZTX (zztx.hpp), ZZUI (zzui.hpp), CDC (cdc.hpp).

Open across families, from the miss inventory (2026-12-12; /work/crucible_data/miss_inventory on 97, 120 columns
with a missed row on some day):
- PM-only rows, 26-65 a day: all are price-only snapshots (amount, volume, a1q, b1q unchanged; a1 or b1 moved). PM
  scores ~3 % of such snapshots, and no field of the snapshot separates them (rule #21 holds; CRUCIBLE_ROW_L1PX refuted).
  2026-12-12: every PM-only row (227 on 1204-1209) is one of our skipped snapshots (fingerprint exact on 60 golden columns);
  scoring on any bid1 / ask1 price move catches all of them but adds 1.5-2k rows a day; no snapshot field (raw ring fields
  included), L3 count, book-vs-snapshot or arrival-phase feature separates PM-scored from PM-skipped. The choice is
  DETERMINISTIC: 224's live run and 97's replay score the identical row set on 1207 and 1208, PM-only rows included.
  PARKED (alpha gate, 1208): with the R2 superset rule PM's 64 extra rows have |alpha - PM| <= 3.3e-5, and the STAR stocks'
  alpha error is unchanged (p99 1.6e-4 either way), so the rule does not matter for the alpha.
  2026-12-13 (97): ~40 % of PM's extra rows change NO lake field against the previous lake snapshot, so PM's "previous"
  is not the lake's previous snapshot. Still parked (alpha gate). CORRECTION (same day): the "83 % of the small misses /
  ~14k cells" figure was a bg.py error (absent rows x columns). grade.py left-joins PM rows to the engine on
  (sid, round(src_epoch x 1e5)) and counts only matched cells, so PM-only rows are outside the missed-cell count:
  all 52,217 base1212q misses are value differences on matched rows (lg.py ledger: A = 0, B = 52,217).
  ledgerB2 (each side vs its own previous row of the sid): diff 47,900, both_flat 2,060, stale_pm 1,788, stale_ours 469,
  first row 388. Largest diff families: zzpz 14.5k, zzwa 9.1k, zzyg 8.8k, zzwj 5.8k, zzeg 4.2k. Mechanisms by size:
  (1) the 13:00-13:05 ring cluster (zzwj / zzyg, ~12k diff cells in those minutes); (2) 600519 and STAR stocks
  (zzpz / zzwa / zzwj, mid-morning); (3) zzeg on ex-dates, where PM holds or carries and we move (stale_pm 1,202,
  both_flat 1,743); zzbs / zzqf are mostly stale_pm too.
  UNPARKED 2026-12-13: mechanism (2) is this row rule. Each of 600519 1209's 9 PM-only rows is followed 3 s later by the
  first bad row of zzpz / zzwj / zzqo / zzxc / zzwa (a scored row runs every family's outputs(), which push state).
  ROW_FORCE oracle (t39, the PM-only rows forced, 40-65 a day): 7 days 39,364 -> 10,412 missed cells (-74 %).
  ROW_L1PX=1 / ROW_REF=scored,px graded 775,607 / 775,543 (20x worse: their extra rows push state).
  The class (7 days): 11,226 price-only snapshots (amt / b1q / a1q unchanged, bid1 or ask1 price moved); PM scores 341
  (~3 %), we score none; 63 of 1209's 65 PM-only rows are in it. Refuted as separators (picks vs skips): the four lake
  capture sources (datayes / ksq / remd / xtp agree field for field, no snapshot between); every one of 85 lake fields vs
  N-1 (best gap ~.2); N vs N-2 (82 % / 77 %); PM also skipped N-1 (same share); PM's last scored row (equal on the rule
  fields for all picks); arrival gaps (3 s, no slot collisions, either clock); our L3 book's L1 / top-5 qty vs N-1 or the
  last scored row (22 % / 16 %, 92 % / 85 %). No PM .mp feed exists for 1201-1209 (2.23 has 0430, 1111, 1112, 1118, 1119).
  Remaining routes: PM's own feed on 1119 with its live row set, or reading the decision in PM's replay.
- The 13:00 ring cluster (zzeu, zzfe, zzyg, zzwj, zzht): misses for one ring length after 13:00. The gate cuts are
  right (the morning end, the ring-only morning end and the afternoon start were all refuted, L2-L4); what the morning
  snapshots in the ring hold is open.
- SH snapshot timing (2026-12-12): at an SSE row stamped X, PM's book-derived columns hold every L3 record with exch < X+1,
  also those arriving up to ~180 ms after the snapshot (601916 1209, 601698 1207). Probe CRUCIBLE_SNAP_HOLD in grading.
- 600183 1209: the 65.80 bid left at the open is order 280216 (A 128700 at 09:30:00.010, raw fully filled by 09:30:03);
  its level shrinks by another path than fill(no). TRACE_PX trace running.
- One-day stock events: 300122 1208 (a best-own order filled at the back of its level; the queue-ahead drop removed 15
  live orders), 002384 1207 (one cancel counted differently), 601698 1207, 601916, 600183.
- STAR / high-price stocks across days (688506, 688082, 688072, 600519): one order counted differently per event.
- Table-fed columns: SCOREBOARD "Alpha on our rebuilt hstats tables" and STATIC_INPUTS.md.
