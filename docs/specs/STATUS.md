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
| ZZAL | near-miss | zzal.hpp | 601916 at 09:30 on 1209 |
| ZZAV | solved | outs.hpp | |
| ZZBA | solved | zzba.hpp | |
| ZZBO | solved | zzbo.hpp | |
| ZZBS | solved | zzbs.hpp | |
| ZZBT | solved | zzbt.hpp | zzbt2.h exact on the rows both sides have (802f48e) |
| ZZCB | solved | zzcb.hpp, decoded.hpp | |
| ZZDW | solved | zzdw.hpp | |
| ZZEF | solved | zzef.hpp | |
| ZZEG | near-miss | zzeg_pm.hpp | zzeg, zzeg2: the first ten minutes; .9999+ otherwise (4ac037b) |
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
| ZZQO | near-miss | zzyg.hpp | zzqo.a / b / e / f off by one order on STAR stocks (688506, 688082); zzqo.c 300122 1208 |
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
| ZZWA | near-miss | zzwa.hpp | 601916 at 09:30 on 1209 |
| ZZWF | solved | zzwf.hpp | |
| ZZWJ | near-miss | zzwj.hpp | the 13:00 ring cluster; zzwj.a-c on the same STAR stocks as ZZPZ |
| ZZXC | near-miss | zzie.hpp | 601916 at 09:30 on 1209 |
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
- The 13:00 ring cluster (zzeu, zzfe, zzyg, zzwj, zzht): misses for one ring length after 13:00. The gate cuts are
  right (the morning end, the ring-only morning end and the afternoon start were all refuted, L2-L4); what the morning
  snapshots in the ring hold is open.
- One-day stock events: 300122 1208 (a best-own order filled at the back of its level; the queue-ahead drop removed 15
  live orders), 002384 1207 (one cancel counted differently), 601698 1207, 601916, 600183.
- STAR / high-price stocks across days (688506, 688082, 688072, 600519): one order counted differently per event.
- Table-fed columns: SCOREBOARD "Alpha on our rebuilt hstats tables" and STATIC_INPUTS.md.
