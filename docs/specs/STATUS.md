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
| ZZAA | spec complete | zzag.hpp | zzaa.a .994, zzaa.b .997; pearson 1.000 |
| ZZAB | solved | zzab_pm.hpp | both columns exact |
| ZZAG | spec complete | zzag.hpp | 6 columns: exact .792-1.000 (median 1.000, 3 exact); pearson .999-1.000 |
| ZZAL | solved | zzal.hpp | all 8 columns exact |
| ZZAV | solved | outs.hpp | both columns exact |
| ZZBA | partial | zzba.hpp | zzba .994; pearson 1.000 |
| ZZBO | partial | zzbo.hpp | zzbo.a .988, zzbo.c .982; pearson 1.000 |
| ZZBS | partial | zzbs.hpp | zzbs.b .111, zzbs2.b .964; pearson .299-1.000 |
| ZZBT | partial | zzbt.hpp | zzbt.a exact, zzbt.b exact, zzbt2.a exact, zzbt2.h .000; pearson .089-1.000 |
| ZZCB | spec complete | zzcb.hpp | zzcb .999; pearson 1.000 |
| ZZDW | solved | zzdw.hpp | exact |
| ZZEF | solved | zzef.hpp | both columns exact |
| ZZEG | partial | zzeg_pm.hpp | zzeg .966, zzeg2 .220; pearson .710-.999 |
| ZZEL | solved | research/engine/sod.py | both columns exact |
| ZZEU | solved | outs.hpp | both columns exact |
| ZZFB | solved | zzfb_out.hpp | both columns exact |
| ZZFE | solved | outs.hpp | both columns exact |
| ZZFQ | partial | zzfq.hpp | zzfq.b .023, zzfq.e .023; pearson .847-.848 |
| ZZGH | spec complete | zzgh.hpp | zzgh.b .998, zzgh2.b .996; pearson 1.000 |
| ZZHI | spec complete | zzhi.hpp | 9 columns: exact .994-1.000 (median 1.000, 6 exact); pearson 1.000 |
| ZZHJ | solved | zzhj.hpp | exact |
| ZZHK | solved | zzhk.hpp | exact |
| ZZHO | partial | zzho.hpp | zzho .000, zzho2 .000; pearson .939-.949 |
| ZZHT | solved | outs.hpp | exact |
| ZZHX | solved | zzuc.hpp | exact |
| ZZIE | spec complete | zzie.hpp | 5 columns: exact .737-.979 (median .774); pearson .997-.999 |
| ZZJA | solved | zzja.hpp | exact |
| ZZJB | spec complete | zzjb.hpp | zzjb.b .887, zzjb2.b .887; pearson 1.000 |
| ZZJX | spec complete | zzjx.hpp | zzjx.a .018, zzjx2.a .024, zzjx3.a .024, zzjx3.b .047; pearson nan |
| ZZKO | solved | zzko.hpp | exact |
| ZZKP | spec complete | outs.hpp | zzkp .000; pearson .561 |
| ZZLF | partial | zzlf.hpp | built without the order-size bound; not graded yet |
| ZZLK | solved | zzyj.hpp | all 3 columns exact |
| ZZMH | solved | zzmh.hpp | exact |
| ZZMO | solved | zzmo.hpp | exact |
| ZZOE | partial | zzoe.hpp | zzoe .256; pearson .957 |
| ZZOP | spec complete | zzop.hpp (+ sod.py for i / j) | zzop.a .372, zzop.i exact, zzop.j exact, zzop2.b .375; pearson .973-1.000 |
| ZZOR | solved | zzor.hpp | both columns exact |
| ZZOW | spec complete | zzko.hpp | zzow2 .950; pearson 1.000 |
| ZZPE | solved | research/engine/sod.py | all 5 columns exact |
| ZZPK | solved | zzpk_pm.hpp | exact |
| ZZPP | solved | zzhi.hpp | all 5 columns exact |
| ZZPZ | partial | zzpz.hpp | zzpz.a exact, zzpz.b .979, zzpz.c .075, zzpz.d .001; pearson .571-1.000 |
| ZZQF | partial | zzqf.hpp | 21 columns: exact .002-.771 (median .023); pearson .440-.998 |
| ZZQO | spec complete | zzyg.hpp | 6 columns: exact .988-.997 (median .989); pearson .996-1.000 |
| ZZRB | partial | zzrb.hpp | zzrb .857; pearson 1.000 |
| ZZRG | solved | zzrg.hpp | exact |
| ZZRI | solved | zzri.hpp | all 3 columns exact |
| ZZRO | spec complete | zzro.hpp | 6 columns: exact .979-1.000 (median 1.000, 4 exact); pearson .088-1.000 |
| ZZSA | solved | zzsa_pm.hpp | all 4 columns exact |
| ZZSF | spec complete | zzjx.hpp | zzsf.c .000, zzsf.d .000; pearson .985-.986 |
| ZZSO | partial | zzso.hpp | zzso .056; pearson .758 |
| ZZTS | solved | zzts.hpp | zzts .999 (unrounded .9994); pearson 1.000 |
| ZZUC | spec complete | zzuc.hpp | zzuc.c .000, zzuc.d .003, zzuc.f .000; pearson .034-.199 |
| ZZUP | solved | zzup.hpp | exact |
| ZZVM | solved | zzvm.hpp | both columns exact |
| ZZVX | spec complete | zzvx_pm.hpp | zzvx.a .658; pearson .099 |
| ZZWA | spec complete | zzwa.hpp | 11 columns: exact .000-1.000 (median .059, 5 exact); pearson .684-1.000 |
| ZZWF | partial | zzwf.hpp | zzwf .019; pearson .790 |
| ZZWJ | partial | zzwj.hpp | zzwj.a .979, zzwj.b .976, zzwj.c .975, zzwj.d .969; pearson .998-.999 |
| ZZXC | spec complete | zzie.hpp | zzxc.a .999, zzxc.b .999, zzxc.c .399, zzxc.d .082; pearson .999-1.000 |
| ZZXO | solved | zzxo.hpp | exact |
| ZZXT | spec complete | zzxt.hpp | 5 columns: exact .000-.999 (median .998); pearson .979-1.000 |
| ZZXU | solved | zzxu_pm.hpp | both columns exact |
| ZZYG | solved | zzyg.hpp | zzyg.0.a / zzyg.1.a / zzyg2.0.b exact .9998 / .9996 / .9998, pearson 1.0000 (1204) |
| ZZYJ | spec complete | zzyj.hpp | 10 columns: exact .998-1.000 (median .999, 2 exact); pearson 1.000 |
| ZZZL | solved | zzzl.hpp | all 9 columns exact |
| ZZZS | solved | zzrg.hpp | exact |

State-only families (no model column; checked against PM's day-end .jz, docs/PM_DATA.md section 6): ZZBD (zzbd.hpp),
ZZEB (zzeb.hpp), ZZQJ (zzqj.hpp), ZZTX (zztx.hpp), ZZUI (zzui.hpp), CDC (cdc.hpp).

