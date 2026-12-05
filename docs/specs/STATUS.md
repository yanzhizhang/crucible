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
| ZZAA | spec complete | zzag.hpp | zzaa.a .206, zzaa.b .257; pearson 1.000 |
| ZZAB | solved | zzab_pm.hpp | both columns exact |
| ZZAG | spec complete | zzag.hpp | 6 columns: exact .649-.893 (median .855); pearson .999-1.000 |
| ZZAL | spec complete | zzal.hpp | 8 columns: exact .609-.699 (median .609); pearson .841-1.000 |
| ZZAV | solved | outs.hpp | both columns exact |
| ZZBA | partial | zzba.hpp | zzba .465; pearson 1.000 |
| ZZBO | partial | zzbo.hpp | zzbo.a .216, zzbo.c .179; pearson 1.000 |
| ZZBS | partial | zzbs.hpp | zzbs.b .111, zzbs2.b .964; pearson .299-1.000 |
| ZZBT | partial | zzbt.hpp | zzbt.a exact, zzbt.b exact, zzbt2.a exact, zzbt2.h .000; pearson .089-1.000 |
| ZZCB | spec complete | zzcb.hpp | zzcb .921; pearson .952 |
| ZZDW | spec complete | zzdw.hpp | zzdw .721; pearson 1.000 |
| ZZEF | solved | zzef.hpp | both columns exact |
| ZZEG | partial | zzeg_pm.hpp | zzeg .966, zzeg2 .000; pearson .999 (some nan) |
| ZZEL | solved | research/engine/sod.py | both columns exact |
| ZZEU | solved | outs.hpp | both columns exact |
| ZZFB | solved | zzfb_out.hpp | both columns exact |
| ZZFE | solved | outs.hpp | both columns exact |
| ZZFQ | partial | zzfq.hpp | zzfq.b .023, zzfq.e .023; pearson .847-.848 |
| ZZGH | spec complete | zzgh.hpp | zzgh.b .099, zzgh2.b .113; pearson 1.000 |
| ZZHI | spec complete | zzhi.hpp | 9 columns: exact .789-.988 (median .930); pearson .978-.998 |
| ZZHJ | spec complete | zzhj.hpp | zzhj .513; pearson 1.000 |
| ZZHK | partial | zzhk.hpp | zzhk.d .991; pearson .999 |
| ZZHO | partial | zzho.hpp | zzho .000, zzho2 .000; pearson .939-.949 |
| ZZHT | solved | outs.hpp | exact |
| ZZHX | solved | zzuc.hpp | exact |
| ZZIE | spec complete | zzie.hpp | 5 columns: exact .000-.097 (median .000); pearson -0.212-.240 |
| ZZJA | solved | zzja.hpp | exact |
| ZZJB | spec complete | zzjb.hpp | zzjb.b .887, zzjb2.b .887; pearson 1.000 |
| ZZJX | spec complete | zzjx.hpp | zzjx.a .018, zzjx2.a .024, zzjx3.a .024, zzjx3.b .047; pearson nan |
| ZZKO | solved | zzko.hpp | exact |
| ZZKP | spec complete | outs.hpp | zzkp .000; pearson .561 |
| ZZLF | not built | -- | zzlf .000; pearson nan |
| ZZLK | spec complete | zzyj.hpp | zzlk .001, zzlk2 .023, zzlk3 .006; pearson nan |
| ZZMH | solved | zzmh.hpp | exact |
| ZZMO | spec complete | zzmo.hpp | zzmo .845; pearson .999 |
| ZZOE | partial | zzoe.hpp | zzoe .253; pearson .957 |
| ZZOP | spec complete | zzop.hpp (+ sod.py for i / j) | zzop.a .276, zzop.i exact, zzop.j exact, zzop2.b .159; pearson .971-1.000 |
| ZZOR | spec complete | zzor.hpp | zzor.a .000, zzor2.a .052; pearson -0.308--0.192 |
| ZZOW | spec complete | zzko.hpp | zzow2 .126; pearson 1.000 |
| ZZPE | solved | research/engine/sod.py | all 5 columns exact |
| ZZPK | solved | zzpk_pm.hpp | exact |
| ZZPP | spec complete | zzhi.hpp | 5 columns: exact .952-1.000 (median 1.000, 3 exact); pearson 1.000 |
| ZZPZ | partial | zzpz.hpp | zzpz.a .033, zzpz.b .046, zzpz.c .016, zzpz.d .001; pearson -0.444-.046 |
| ZZQF | partial | zzqf.hpp | 21 columns: exact .002-.660 (median .023); pearson .440-.997 |
| ZZQO | partial | zzyg.hpp | 6 columns: exact .000-.638 (median .000); pearson .933 (some nan) |
| ZZRB | partial | zzrb.hpp | zzrb .857; pearson 1.000 |
| ZZRG | spec complete | zzrg.hpp | zzrg .013; pearson .895 |
| ZZRI | spec complete | zzri.hpp | zzri.f .946, zzri2.a .969, zzri2.f .931; pearson .999-1.000 |
| ZZRO | spec complete | zzro.hpp | 6 columns: exact .247-.876 (median .609); pearson .088-1.000 |
| ZZSA | solved | zzsa_pm.hpp | all 4 columns exact |
| ZZSF | spec complete | zzjx.hpp | zzsf.c .000, zzsf.d .000; pearson .984-.985 |
| ZZSO | partial | zzso.hpp | zzso .047; pearson .744 |
| ZZTS | spec complete | zzts.hpp | zzts .000; pearson .406 |
| ZZUC | spec complete | zzuc.hpp | zzuc.c .000, zzuc.d .000, zzuc.f .000; pearson .038-.131 |
| ZZUP | solved | zzup.hpp | exact |
| ZZVM | solved | zzvm.hpp | both columns exact |
| ZZVX | spec complete | zzvx_pm.hpp | zzvx.a .658; pearson .099 |
| ZZWA | spec complete | zzwa.hpp | 11 columns: exact .000-.918 (median .001); pearson .541-1.000 |
| ZZWF | partial | zzwf.hpp | zzwf .019; pearson .790 |
| ZZWJ | partial | zzwj.hpp | zzwj.a .979, zzwj.b .976, zzwj.c .975, zzwj.d .969; pearson .998-.999 |
| ZZXC | spec complete | zzie.hpp | zzxc.a .999, zzxc.b .089, zzxc.c .082, zzxc.d .082; pearson .196-1.000 |
| ZZXO | solved | zzxo.hpp | exact |
| ZZXT | spec complete | zzxt.hpp | 5 columns: exact .000-.011 (median .000); pearson -0.103-.710 |
| ZZXU | solved | zzxu_pm.hpp | both columns exact |
| ZZYG | partial | zzyg.hpp | zzyg.0.a .001, zzyg.1.a .001, zzyg2.0.b .001; pearson .201-.799 |
| ZZYJ | spec complete | zzyj.hpp | 10 columns: exact .000-.894 (median .043); pearson .026-.999 |
| ZZZL | solved | zzzl.hpp | all 9 columns exact |
| ZZZS | solved | zzrg.hpp | exact |

State-only families (no model column; checked against PM's day-end .jz, docs/PM_DATA.md section 6): ZZBD (zzbd.hpp),
ZZEB (zzeb.hpp), ZZQJ (zzqj.hpp), ZZTX (zztx.hpp), ZZUI (zzui.hpp), CDC (cdc.hpp).
