# PM alpha reproduction: status per family

One row per family that feeds PM's 209 model columns. Grades are the latest graded day (1204) from SCOREBOARD.md:
exact = share of rows with float32(engine) == PM's captured model input. How the grade is made, the open causes and the
per-column numbers: SCOREBOARD.md. Formulas: the family's spec file in this folder. Inputs: INPUTS.md.

Status:
- **solved**: every model column of the family is >= .999 exact.
- **spec complete**: the spec has no open item for the model columns; built, but not exact yet.
- **partial**: the spec or an input still has open items (listed in the spec).
- **not built**: no engine output for the model columns.

Engine files are under research/engine/cpp/families/ unless noted. Families listed in `held_families`
(research/engine/cpp/main.cpp) output NaN unless the run sets CRUCIBLE_UNHOLD=1; columns in `exact_columns` are never held.

| family | status | engine file | latest grade (1204) |
|---|---|---|---|
| ZZAA | spec complete | zzag.hpp | a .206 / b .257; pearson 1.000 |
| ZZAB | spec complete | zzab_pm.hpp | zzab .706 (close 1.000), zzab2 .375; pearson 1.000 |
| ZZAG | spec complete | zzag.hpp | zzag.a .893, zzag.c .649, zzag2.a / c / e / f .74-.89; pearson ~1 |
| ZZAL | spec complete | zzal.hpp | .61-.70; zzal.b .609; misses on SH stocks (SZ .82-.88) |
| ZZAV | spec complete | outs.hpp | zzav .410, zzav2 .386; misses on SZ (price-0 orders dropped) |
| ZZBA | partial | zzba.hpp | .141; pearson .997 |
| ZZBO | partial | zzbo.hpp | a .002, c .003; pearson .986 (double trading-clock call in slot 5, fix under test) |
| ZZBS | partial | zzbs.hpp | zzbs.b .111, zzbs2.b .964 |
| ZZBT | partial | zzbt.hpp | zzbt.a / zzbt2.a exact; zzbt.b .735, zzbt2.h .000 |
| ZZCB | spec complete | zzcb.hpp | .920; pearson .952 |
| ZZDW | spec complete | zzdw.hpp | .708; misses on SH stocks |
| ZZEF | spec complete | zzef.hpp | zzef .635, zzef2 .638; pearson 1.000 |
| ZZEG | partial | zzeg_pm.hpp | zzeg .490 (needs --lake for chan.bin); zzeg2 no output |
| ZZEL | solved | research/engine/sod.py | a / b exact |
| ZZEU | solved | outs.hpp | zzeu / zzeu2 exact |
| ZZFB | partial | zzfb_out.hpp | zzfb2.a exact; zzfb.b .000 (pearson .940, formula open) |
| ZZFE | spec complete | outs.hpp | zzfe .997, zzfe2 .991 (a few rows at the open) |
| ZZFQ | partial | zzfq.hpp | b / e .019 |
| ZZGH | spec complete | zzgh.hpp | zzgh.b .099, zzgh2.b .113; pearson 1.000 |
| ZZHI | spec complete | zzhi.hpp | zzhi.b / h .93, zzhi2.* .79-.99 |
| ZZHJ | spec complete | zzhj.hpp | .491; pearson 1.000 |
| ZZHK | partial | zzhk.hpp | zzhk.d .991 |
| ZZHO | partial | zzho.hpp | zzho / zzho2 .000; pearson .94-.95 |
| ZZHT | spec complete | outs.hpp | .000; pearson .104 |
| ZZHX | spec complete | zzuc.hpp | zzhx.d .008; pearson .720 |
| ZZIE | spec complete | zzie.hpp | zzie*.c .000-.097; zzie / zzie2 inverted |
| ZZJA | solved | zzja.hpp | exact |
| ZZJB | spec complete | zzjb.hpp | zzjb.b / zzjb2.b .887; pearson 1.000 |
| ZZJX | spec complete | zzjx.hpp | .018-.047; engine column constant (pearson nan); depends on PM's scored-row grid |
| ZZKO | spec complete | zzko.hpp | .537; pearson 1.000 |
| ZZKP | spec complete | outs.hpp | .000; pearson .561 |
| ZZLF | not built | -- | no output |
| ZZLK | spec complete | zzyj.hpp | .001-.023; engine column constant (pearson nan) |
| ZZMH | spec complete | zzmh.hpp | .405; pearson .946 |
| ZZMO | spec complete | zzmo.hpp | built, not graded yet |
| ZZOE | partial | zzoe.hpp | .194; pearson .957 |
| ZZOP | spec complete | zzop.hpp (+ sod.py for i / j) | zzop.i / j exact; zzop.a .235, zzop2.b .149 |
| ZZOR | spec complete | zzor.hpp | zzor.a .000, zzor2.a .052; inverted |
| ZZOW | spec complete | zzko.hpp | zzow2 .111; pearson 1.000 |
| ZZPE | solved | research/engine/sod.py | a..e exact |
| ZZPK | spec complete | zzpk_pm.hpp | .735; exact from 11:20 on, seed decay before |
| ZZPP | spec complete | zzhi.hpp | zzpp.a / b / e exact; zzpp2.d .952, zzpp2.e .973 |
| ZZPZ | partial | zzpz.hpp | .001-.045; inverted |
| ZZQF | partial | zzqf.hpp | .002-.66; pearson .44-.997 |
| ZZQO | partial | zzyg.hpp | zzqo.e .638; zzqo.a..d / f no output |
| ZZRB | partial | zzrb.hpp | .505; pearson 1.000 |
| ZZRG | spec complete | zzrg.hpp | .013; pearson .895 |
| ZZRI | spec complete | zzri.hpp | zzri.f .946, zzri2.f .931, zzri2.a .969 |
| ZZRO | spec complete | zzro.hpp | zzro.a .609, zzro.b .568, zzro.e .166, zzro2.a .876, zzro2.b .579, zzro2.c .193 |
| ZZSA | spec complete | zzsa_pm.hpp | .924-.979 (misses = 1 float32 ulp) |
| ZZSF | spec complete | zzjx.hpp | c / d .000; pearson .98 |
| ZZSO | partial | zzso.hpp | .030; pearson .744 |
| ZZTS | spec complete | zzts.hpp | .000; pearson .406 |
| ZZUC | spec complete | zzuc.hpp | c / d / f .000; pearson < .14 |
| ZZUP | partial | zzup.hpp | .002; pearson .892 |
| ZZVM | spec complete | zzvm.hpp | zzvm2 exact; zzvm .000 (pearson .132) |
| ZZVX | not built | zzvx.hpp (state only) | zzvx.a no output |
| ZZWA | spec complete | zzwa.hpp | a..e .70-.92; f..k .000-.001 |
| ZZWF | partial | zzwf.hpp | .019; pearson .790 |
| ZZWJ | partial | zzwj.hpp | a..d .969-.979 |
| ZZXC | spec complete | zzie.hpp | zzxc.a .999; b / c / d .08-.09 |
| ZZXO | solved | zzxo.hpp | exact |
| ZZXT | spec complete | zzxt.hpp | .000-.011; zzxt3 inverted |
| ZZXU | spec complete | zzxu_pm.hpp | a .271, b .257; exact from 11:20 on, seed decay before |
| ZZYG | partial | zzyg.hpp | .001; pearson .20-.80 |
| ZZYJ | spec complete | zzyj.hpp | zzyj2.a / zzyj5.a .864, zzyj4.a .894; .c / .d columns .00-.09 |
| ZZZL | solved | zzzl.hpp | all model columns exact |
| ZZZS | spec complete | zzrg.hpp | zzzs.a .964 |

State-only families (no model column; checked against PM's day-end .jz, docs/PM_DATA.md section 6): ZZBD (zzbd.hpp),
ZZEB (zzeb.hpp), ZZQJ (zzqj.hpp), ZZTX (zztx.hpp), ZZUI (zzui.hpp), CDC (cdc.hpp).
