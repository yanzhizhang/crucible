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

## Totals
Per day, count of the 209 model columns (PM capture vs engine, grade_loop):
| day | pearson >= .999 | >= .99 | >= .9 | < .9 | negative | NaN | spearman >= .999 | exact >= .999 | exact >= .99 | exact >= .9 | mean exact |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1202 | 122 | 129 | 144 | 53 | - | 12 | - | 93 | 116 | 129 | .666 |
| 1203 | 127 | 136 | 151 | 47 | - | 11 | - | 105 | 125 | 133 | .672 |
| 1204 | 125 | 134 | 147 | 51 | 5 | 11 | 134 | 101 | 119 | 131 | .671 |
Exact >= .999 counts the unrounded share (grade_loop); the per-column tables below print 3 decimals, so 1.000 there means
>= .9995. Negative and spearman for 1202 / 1203 are not in the grade_loop summary.
Alpha on 1204 (alpha_cmp, the engine's matrix through PM's tk5m 202612 models vs PM's captured alpha): pearson .8839;
by session s1 .719, s2 .751, s3 .908, s4 .930. The book rule (BOOK.md) moved 46 columns to exact without moving the alpha:
the book families never sat on a split that mattered (swap gain ~0 before and after).
Swap gain (PM's columns for one family at a time, base .8839): zzts .020, zzpz .019, zzyg .013, zzeg .011, zzqf .010,
zzie .010, zzwa .007, zzqo .006, zzho .005, zzxc .005, zzjx .003, zzbt .002, zzsf .002, zzuc .002, zzlf .001; the rest < .001.
1204 is the reference day below (engine = feat/pm-repro 414821c on 97, grade_loop tag wkZ; rings = the day-chain copy, capture
cap4). Per-column tables: research/pm_daily/scoreboard.py (dump on 97, md here).
Exact >= .9995 on 1204 (96, printed 1.000): zzab zzab2 zzag2.a zzag2.c zzag2.f zzal.a zzal.b zzal.c zzal.d zzal.e zzal.f zzal.g zzal.h zzav zzav2 zzbt.a zzbt.b zzbt2.a zzdw zzef zzef2 zzel.a zzel.b zzeu zzeu2 zzfb.b zzfb2.a zzfe zzfe2 zzhi.b zzhi.h zzhi2.b zzhi2.c zzhi2.h zzhi2.i zzhj zzhk.d zzht zzhx.d zzja zzko zzlk zzlk2 zzlk3 zzmh zzmo zzop.i zzop.j zzor.a zzor2.a zzpe.a zzpe.b zzpe.c zzpe.d zzpe.e zzpk zzpp.a zzpp.b zzpp.e zzpp2.d zzpp2.e zzrg zzri.f zzri2.a zzri2.f zzro.a zzro.b zzro2.a zzro2.b zzsa.a zzsa.b zzsa2.a zzsa2.b zzup zzvm zzvm2 zzwa.a zzwa.b zzwa.c zzwa.d zzwa.e zzxo zzxu.a zzxu.b zzyj.d zzyj3.c zzzl.d zzzl.f zzzl2.b zzzl2.c zzzl2.d zzzl2.e zzzl2.f zzzl2.g zzzl2.i zzzs.a

## State grade (engine day-end state vs PM's end-of-D .jz)
Engine seeded with sod/<D>.jz, same rings; its day-end state vs p1_intrading_dcp/<D>.jz (= sod/<D+1>.jz), research/engine/eng_vs_jz.py.
300 stocks, 7778 keys (1426 PM only, 280 engine only). Share of keys x stocks bit-exact, 1130 / 1201 / 1202 / 1203:
| term | keys | PM only | engine only | exact | within 1e-6 |
|---|---|---|---|---|---|
| zzjb | 948 | 0 | 0 | 1 1 1 1 | 1 |
| zzjb2 | 1422 | 0 | 0 | 1 1 1 1 | 1 |
| zzxo | 31 | 0 | 0 | 1 1 1 1 | 1 |
| zzhj | 478 | 1 | 0 | .994 x4 | .996-.997 |
| zzgh | 955 | 0 | 6 | .988 .980 .974 .965 | same |
| zzgh2 | 1423 | 0 | 0 | .974 .959 .945 .929 | same |
| zzui | 18 | 0 | 3 | .68 x4 | .74 |
| zzpk | 6 | 0 | 0 | .500 x4 | .69-.75 |
| zzeg | 9 | 0 | 3 | .49-.50 | .68-.75 |
| zzvm | 6 | 0 | 1 | .400 x4 | .44-.49 |
| zzqj | 11 | 0 | 6 | .400 x4 | .44-.48 |
| zzxu | 168 | 3 | 156 | .333 x4 | .58-.67 |
| zzmh | 4 | 0 | 0 | .250 x4 | .67-.73 |
| zzvx | 20 | 0 | 0 | .100 x4 | .41-.44 |
| zzfb | 2133 | 1422 | 0 | .06-.14 | 1.000 (last bits) |
| zztx, zzab2, zzeb, zzup, zzba, zzcb, zzbd | 3-16 | 0 | 0-2 | 0 | .08-.50 |
Not in PM's .jz (nothing to compare): zzav zzav2 zzeu zzeu2 zzfe zzfe2 zzht zzqf* zzvm2 cdc.
Caveat: for zzpk.p, zzab2.r, zzeg.c.rEma, zzxu.p / .a and zzmh.r the state file held the OLD generic rule Emas, not the
decoded families' Emas (those families had no state writer); their rows above measure the old path. The writer is being added
(relay) and these terms regraded. Value keys (high / low / open / last / tpv / v) are exact. zzfb: F bins (zzfb.c.<j>) right to
1e-6; PM also stores zzfb.c3.<j> and zzfb.c5.<j> (711 bins each, both non-zero on every stock), the index sides of term zzfb.
zzgh / zzgh2: c.<i> is a sparse table; the engine has 0-8 fewer non-zero entries per stock than PM; nb is a value close to PM's.

## Open causes (current)
- Book (BOOK.md): PM's misc::ob rule is the engine's book. Book columns on 1204, exact SH / SZ: zzal.a 1.0000 / .9997,
  zzlk 1.0000 / 1.0000, zzor.a 1.0000 / 1.0000, zzmo .9999 / .9999, zzhi.b 1.0000 / 1.0000. Leftovers: zzow2 .959 / .936
  (worst 14:30-15:00, .925 / .901), zzbo.a .997 / .972, zzaa.a .998 / .987 (worst SZ bin 09:30-10:00), zzxt .998 / .999
  (worst at the open). Not modelled: the cancel skip gate, the min(.., level qty, ..) clamp, the out-of-order deferral.
- zzuc: AOS inputs now come from the book's own cross (orders that come to rest; resting orders consumed by a cross).
- zzrb (.857), zzgh.b / zzgh2.b (.998 / .996), zzjb.b / zzjb2.b (.887): pearson 1.000, formula or state detail.
- zzag.c (.792, pearson 1.000): age clock or band detail.
- zzeg .966 (pearson .999): the misses are float drift (relative 1e-7 to 1e-6) on 3-29 SZ stocks, mostly high-priced
  (300308, 300502, 300274, 002001, 300896, 300803, 300394, 300433, 002050); miss rate 2 % at 09:35 rising to 19 % at
  13:40. An accumulation-order question.
- zzeg2: no output yet. Same class as zzeg (cfg: no hl, no loadCp, an extra blen); PM's zzeg2 / zzeg is a per-stock
  constant (median within-day cv 2e-5). The hl default when the key is absent is the double at 0x17a9d0.
- zzie*.c: wrong from the first scored row (PM already has values at 09:30:00; the engine 0 on SZ): pre-open input or side
  mapping, open.
- zzhx: zzhx.d exact; the day-end state still differs: PM's last push lands in (14:56:32.52, 14:56:33.17] local, the
  engine's at 15:02:30 (end bound not read yet).
- Largest alpha gaps (swap gain): zzts, zzpz, zzyg, zzeg (zzeg2), zzqf, zzie.
- Columns with no output (pearson NaN) and inverted ones (pearson < 0): not yet decoded or wired.

## Shape right, numbers off (pearson >= .9995): a formula / state detail -- 31 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzag.c | zzag | 0.792 | 0.792 | 1.000 | 1.000 |
| zzrb | zzrb | 0.857 | 0.873 | 1.000 | 1.000 |
| zzjb.b | zzjb | 0.887 | 0.887 | 1.000 | 1.000 |
| zzjb2.b | zzjb | 0.887 | 0.887 | 1.000 | 1.000 |
| zzow2 | zzow | 0.950 | 0.951 | 1.000 | 1.000 |
| zzbs2.b | zzbs | 0.964 | 0.968 | 1.000 | 1.000 |
| zzbo.c | zzbo | 0.982 | 0.982 | 1.000 | 1.000 |
| zzbo.a | zzbo | 0.988 | 0.988 | 1.000 | 1.000 |
| zzaa.a | zzaa | 0.994 | 0.994 | 1.000 | 1.000 |
| zzba | zzba | 0.994 | 0.995 | 1.000 | 1.000 |
| zzhi2.e | zzhi | 0.994 | 0.994 | 1.000 | 1.000 |
| zzgh2.b | zzgh | 0.996 | 0.996 | 1.000 | 1.000 |
| zzhi2.f | zzhi | 0.996 | 0.996 | 1.000 | 1.000 |
| zzhi2.l | zzhi | 0.996 | 0.996 | 1.000 | 1.000 |
| zzaa.b | zzaa | 0.997 | 0.997 | 1.000 | 1.000 |
| zzxt2 | zzxt | 0.997 | 0.997 | 1.000 | 1.000 |
| zzgh.b | zzgh | 0.998 | 0.998 | 1.000 | 1.000 |
| zzxt | zzxt | 0.998 | 0.998 | 1.000 | 1.000 |
| zzxt6 | zzxt | 0.998 | 0.998 | 1.000 | 1.000 |
| zzyj2.a | zzyj | 0.998 | 0.998 | 1.000 | 1.000 |
| zzyj5.a | zzyj | 0.998 | 0.998 | 1.000 | 1.000 |
| zzag2.e | zzag | 0.999 | 0.999 | 1.000 | 1.000 |
| zzcb | zzcb | 0.999 | 0.999 | 1.000 | 1.000 |
| zzxc.a | zzxc | 0.999 | 0.999 | 1.000 | 1.000 |
| zzxt5 | zzxt | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj2.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj4.a | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj4.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj5.b | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj5.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |

## A few huge outliers (pearson < .9, spearman >= .9) -- 4 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzwa.i | zzwa | 0.000 | 0.000 | 0.730 | 0.923 |
| zzso | zzso | 0.056 | 0.057 | 0.758 | 0.922 |
| zzxc.d | zzxc | 0.082 | 0.097 | 0.561 | 0.968 |
| zzro2.c | zzro | 0.987 | 0.992 | 0.088 | 0.999 |

## Partly right (pearson 0-.9995) -- 62 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzbt2.h | zzbt | 0.000 | 0.000 | 0.089 | 0.101 |
| zzho | zzho | 0.000 | 0.000 | 0.949 | 0.943 |
| zzho2 | zzho | 0.000 | 0.000 | 0.939 | 0.929 |
| zzie4.c | zzie | 0.000 | 0.000 | 0.239 | 0.212 |
| zzie5.c | zzie | 0.000 | 0.000 | 0.178 | 0.149 |
| zzkp | zzkp | 0.000 | 0.000 | 0.561 | 0.544 |
| zzsf.c | zzsf | 0.000 | 0.000 | 0.985 | 0.961 |
| zzsf.d | zzsf | 0.000 | 0.000 | 0.986 | 0.961 |
| zzts | zzts | 0.000 | 0.000 | 0.406 | 0.167 |
| zzuc.c | zzuc | 0.000 | 0.000 | 0.009 | 0.017 |
| zzuc.f | zzuc | 0.000 | 0.000 | 0.043 | 0.118 |
| zzwa.f | zzwa | 0.000 | 0.000 | 0.540 | 0.558 |
| zzwa.g | zzwa | 0.000 | 0.000 | 0.596 | 0.573 |
| zzwa.h | zzwa | 0.000 | 0.000 | 0.630 | 0.561 |
| zzwa.j | zzwa | 0.000 | 0.000 | 0.907 | 0.954 |
| zzxt3 | zzxt | 0.000 | 0.095 | 0.979 | 1.000 |
| zzwa.k | zzwa | 0.001 | 0.001 | 0.912 | 0.801 |
| zzyg.0.a | zzyg | 0.001 | 0.001 | 0.799 | 0.783 |
| zzyg.1.a | zzyg | 0.001 | 0.001 | 0.765 | 0.719 |
| zzyg2.0.b | zzyg | 0.001 | 0.001 | 0.201 | 0.220 |
| zzqf9.c1 | zzqf | 0.002 | 0.003 | 0.440 | 0.389 |
| zzuc.d | zzuc | 0.002 | 0.002 | 0.106 | 0.216 |
| zzqf6.q.c1 | zzqf | 0.004 | 0.006 | 0.829 | 0.825 |
| zzqf7.q.c1 | zzqf | 0.004 | 0.005 | 0.829 | 0.826 |
| zzqf.q.c1 | zzqf | 0.005 | 0.006 | 0.832 | 0.827 |
| zzqf.q.c2 | zzqf | 0.009 | 0.009 | 0.771 | 0.771 |
| zzqf7.q.c2 | zzqf | 0.010 | 0.011 | 0.766 | 0.766 |
| zzqf8.q.c1 | zzqf | 0.010 | 0.011 | 0.842 | 0.835 |
| zzqf2.q.c1 | zzqf | 0.011 | 0.012 | 0.732 | 0.724 |
| zzqf.q.c3 | zzqf | 0.013 | 0.014 | 0.889 | 0.878 |
| zzqf5.q.c1 | zzqf | 0.016 | 0.017 | 0.677 | 0.675 |
| zzwf | zzwf | 0.019 | 0.019 | 0.790 | 0.754 |
| zzfq.b | zzfq | 0.023 | 0.023 | 0.847 | 0.813 |
| zzfq.e | zzfq | 0.023 | 0.023 | 0.848 | 0.810 |
| zzqf8.q.c2 | zzqf | 0.023 | 0.023 | 0.778 | 0.790 |
| zzpz.a | zzpz | 0.033 | 0.033 | 0.046 | -0.033 |
| zzqf5.q.c2 | zzqf | 0.042 | 0.043 | 0.701 | 0.729 |
| zzxc.c | zzxc | 0.082 | 0.082 | 0.222 | 0.846 |
| zzxc.b | zzxc | 0.089 | 0.089 | 0.196 | 0.754 |
| zzqf10.c3 | zzqf | 0.092 | 0.094 | 0.727 | 0.738 |
| zzie3.c | zzie | 0.097 | 0.097 | 0.052 | 0.052 |
| zzqf3.q.c1 | zzqf | 0.103 | 0.103 | 0.826 | 0.821 |
| zzbs.b | zzbs | 0.111 | 0.144 | 0.299 | 0.264 |
| zzqf4.q.c2 | zzqf | 0.139 | 0.155 | 0.802 | 0.801 |
| zzqf4.q.c1 | zzqf | 0.144 | 0.145 | 0.821 | 0.811 |
| zzqf5.q.c4 | zzqf | 0.169 | 0.170 | 0.868 | 0.883 |
| zzoe | zzoe | 0.256 | 0.258 | 0.957 | 0.947 |
| zzop.a | zzop | 0.372 | 0.372 | 0.973 | 0.984 |
| zzop2.b | zzop | 0.375 | 0.375 | 0.989 | 0.986 |
| zzqf6.q.a | zzqf | 0.429 | 0.703 | 0.926 | 0.910 |
| zzqf9.a | zzqf | 0.543 | 0.556 | 0.720 | 0.710 |
| zzqo.e | zzqo | 0.638 | 0.638 | 0.933 | 0.927 |
| zzqf7.q.b | zzqf | 0.655 | 0.656 | 0.997 | 0.997 |
| zzvx.a | zzvx | 0.658 | 0.658 | 0.099 | 0.683 |
| zzqf.q.a | zzqf | 0.660 | 0.804 | 0.915 | 0.898 |
| zzag.a | zzag | 0.905 | 0.905 | 0.999 | 0.999 |
| zzeg | zzeg | 0.966 | 0.966 | 0.999 | 0.998 |
| zzwj.d | zzwj | 0.969 | 0.969 | 0.999 | 1.000 |
| zzwj.c | zzwj | 0.975 | 0.975 | 0.999 | 1.000 |
| zzwj.b | zzwj | 0.976 | 0.976 | 0.999 | 1.000 |
| zzro.e | zzro | 0.979 | 0.994 | 0.992 | 0.998 |
| zzwj.a | zzwj | 0.979 | 0.979 | 0.998 | 1.000 |

## Inverted or unrelated (pearson < 0) -- 5 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzie2.c | zzie | 0.000 | 0.000 | -0.153 | -0.165 |
| zzie.c | zzie | 0.001 | 0.001 | -0.212 | -0.224 |
| zzpz.d | zzpz | 0.001 | 0.001 | -0.444 | -0.436 |
| zzpz.c | zzpz | 0.016 | 0.016 | -0.025 | -0.072 |
| zzpz.b | zzpz | 0.046 | 0.050 | -0.076 | -0.004 |

## No usable output (pearson NaN: the engine's column is constant / empty) -- 11 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzeg2 | zzeg | 0.000 | 0.000 | nan | nan |
| zzlf | zzlf | 0.000 | 0.000 | nan | nan |
| zzqo.a | zzqo | 0.000 | 0.000 | nan | nan |
| zzqo.b | zzqo | 0.000 | 0.000 | nan | nan |
| zzqo.c | zzqo | 0.000 | 0.000 | nan | nan |
| zzqo.d | zzqo | 0.000 | 0.000 | nan | nan |
| zzqo.f | zzqo | 0.000 | 0.000 | nan | nan |
| zzjx.a | zzjx | 0.018 | 0.018 | nan | nan |
| zzjx2.a | zzjx | 0.024 | 0.024 | nan | nan |
| zzjx3.a | zzjx | 0.024 | 0.024 | nan | nan |
| zzjx3.b | zzjx | 0.047 | 0.047 | nan | nan |
