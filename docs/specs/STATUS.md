# PM alpha reproduction: status per family

One row per family that feeds PM's 209 model columns. State of 2026-12-10, seven graded days (1201 1202 1203 1204 1207
1208 1209): every model column of every family is >= .99 exact on every day (exact = share of rows with
float32(engine) == PM's captured model input). Numbers, how the grade is made and the open causes: SCOREBOARD.md.
Formulas: the family's spec file in this folder. Inputs: INPUTS.md. Config keys: PARAMS.md.

Status:
- **solved**: no column of the family is in SCOREBOARD's open causes.
- **near-miss**: at least one column is between .99 and .999 on some day; the note says which rows miss.

Engine files are under research/engine/cpp/families/ unless noted. Families listed in `held_families`
(research/engine/cpp/runner.hpp) output NaN unless the run sets CRUCIBLE_UNHOLD=1 (every grade sets it); columns in
`exact_columns` are never held.

| family | status | engine file | note |
|---|---|---|---|
| ZZAA | near-miss | zzag.hpp | stock 002384 on 1201 / 1207 |
| ZZAB | solved | zzab_pm.hpp | |
| ZZAG | near-miss | zzag.hpp | zzag2: the 11:30 lunch boundary |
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
| ZZJX | solved | zzjx.hpp | |
| ZZKO | solved | zzko.hpp | |
| ZZKP | solved | outs.hpp | |
| ZZLF | solved | zzlf.hpp | |
| ZZLK | solved | zzyj.hpp | |
| ZZMH | solved | zzxu_pm.hpp (state: zzmh.hpp) | |
| ZZMO | solved | zzmo.hpp | |
| ZZOE | solved | zzoe.hpp | .9999+ since 923b83d |
| ZZOP | solved | zzop.hpp (+ sod.py for i / j) | |
| ZZOR | solved | zzor.hpp | |
| ZZOW | solved | zzko.hpp | |
| ZZPE | solved | research/engine/sod.py | |
| ZZPK | solved | zzpk_pm.hpp | |
| ZZPP | solved | zzhi.hpp | |
| ZZPZ | solved | zzpz.hpp | |
| ZZQF | solved | zzqf.hpp | |
| ZZQO | near-miss | zzyg.hpp | zzqo.c: stock 002384 on 1201 / 1207 |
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
| ZZWJ | solved | zzwj.hpp | |
| ZZXC | near-miss | zzie.hpp | 601916 at 09:30 on 1209 |
| ZZXO | solved | zzxo.hpp | |
| ZZXT | solved | zzxt.hpp | |
| ZZXU | solved | zzxu_pm.hpp | |
| ZZYG | near-miss | zzyg.hpp | the 13:00 afternoon open |
| ZZYJ | near-miss | zzyj.hpp | the 11:30 lunch boundary |
| ZZZL | solved | zzzl.hpp | |
| ZZZS | solved | zzrg.hpp | |

State-only families (no model column; checked against PM's day-end .jz, docs/PM_DATA.md section 6): ZZBD (zzbd.hpp),
ZZEB (zzeb.hpp), ZZQJ (zzqj.hpp), ZZTX (zztx.hpp), ZZUI (zzui.hpp), CDC (cdc.hpp).

Open across families: the 26-65 PM-only rows a day (SCOREBOARD, Open causes).
