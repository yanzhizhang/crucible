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
Per day, count of the 209 model columns (PM capture vs engine feat/pm-repro 7c0fb63, grade_loop tag r1b, every probe knob
at its default):
| day | pearson >= .99 | < .99 | exact >= .999 | mean exact |
|---|---|---|---|---|
| 1203 | 209 | 0 | 175 | .9920 |
| 1204 | 209 | 0 | 169 | .9909 |
mean exact = the sum of the columns' exact shares / 209 (207.33 and 207.09). Exact >= .999 counts the unrounded share.
The grades run on 1203 and 1204 only; 1202's rings are an older source and it is not graded any more.
Columns below exact .999, by cause (1204):
- zzxc.d: the divisor steps at the table's bar edges and is flat inside a bar; it is not ZZXC's q / n of that bar.
- zzuc.c .. and zzfq.b / .e on a few stocks: bit-equal until one bin change, a constant small offset after it (the
  rested-order mean differs by one lot; a bucket's sell average differs).
- zzie*.c (.972-.997): the age of some resting orders.
- zzqf on 1204 (.9993-.9998), zzqo.c and zzaa (one unit on a row), zzyj (the 11:30 row), zzag.c, zzbs, zzoe (.997).
- carried state: zzui.r, zzxo.r first push; zzhx and zzfb state keys.
The per-column tables and the alpha lines below are from an older engine (see their own tags) and are regenerated with
research/pm_daily/scoreboard.py on the next run on 97.
Alpha on 1204 (engine 2c70fde, before the current tables; alpha_cmp, the engine's matrix through PM's tk5m 202612 models vs PM's captured alpha): pearson .9676,
per-mark spearman .9633, |d| q50 / q90 / q99 3.4e-5 / 1.3e-4 / 4.0e-4; by session s1 .937, s2 .941, s3 .973, s4 .975; by
half hour 09:30 .939, the rest .969-.980. Share of the models' gain in columns with exact >= .999: .636.
Swap gain (PM's columns for one family at a time, base .9676): zzqf .0117, zzho .0043, zzjx .0037, zzeg .0021, zzbt .0019,
zzuc .0017, zzkp .0015, zzyg .0015, zzwa .0013, zzsf .0006, zzro .0006, zzwf .0005; the rest <= .0005.
1204 is the reference day below (engine = feat/pm-repro 4dd3614 on 97 with every probe knob at its default, grade_loop tag wkH3). Per-column tables: research/pm_daily/scoreboard.py (dump on 97, md here).
Exact >= .9995 on 1204 (103): zzab zzab2 zzag2.a zzag2.c zzag2.f zzal.a zzal.b zzal.c zzal.d zzal.e zzal.f zzal.g zzal.h zzav zzav2 zzbt.a zzbt.b zzbt2.a zzdw zzef zzef2 zzel.a zzel.b zzeu zzeu2 zzfb.b zzfb2.a zzfe zzfe2 zzhi.b zzhi.h zzhi2.b zzhi2.c zzhi2.h zzhi2.i zzhj zzhk.d zzht zzhx.d zzja zzko zzkp zzlk zzlk2 zzlk3 zzmh zzmo zzop.i zzop.j zzor.a zzor2.a zzpe.a zzpe.b zzpe.c zzpe.d zzpe.e zzpk zzpp.a zzpp.b zzpp.e zzpp2.d zzpp2.e zzpz.a zzrg zzri.f zzri2.a zzri2.f zzro.a zzro.b zzro2.a zzro2.b zzsa.a zzsa.b zzsa2.a zzsa2.b zzsf.d zzup zzvm zzvm2 zzvx.a zzwa.a zzwa.b zzwa.c zzwa.d zzwa.e zzxo zzxu.a zzxu.b zzyg.0.a zzyg.1.a zzyg2.0.b zzyj.d zzyj3.c zzzl.d zzzl.f zzzl2.b zzzl2.c zzzl2.d zzzl2.e zzzl2.f zzzl2.g zzzl2.i zzzs.a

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
- zzeg2 (exact .220, pearson .710): same class as zzeg (cfg: no hl, no loadCp, an extra blen); PM's zzeg2 / zzeg is a
  per-stock constant (median within-day cv 2e-5). The hl default when the key is absent is the double at 0x17a9d0.
- zzie*.c (exact .74-.98, pearson .997-.999): the young bucket is settled; the remaining misses are open.
- zzhx: zzhx.d exact; the day-end state still differs: PM's last push lands in (14:56:32.52, 14:56:33.17] local, the
  engine's at 15:02:30 (end bound not read yet).
- Largest alpha gaps (swap gain): zzqf, zzho, zzjx, zzeg (zzeg2), zzbt, zzuc.
- Columns with no output (pearson NaN) and inverted ones (pearson < 0): not yet decoded or wired.

## No direction yet (pearson < .9 or NaN) -- 11 columns (1204)
NaN: none. Pearson < .9, ascending: zzuc.c .040, zzuc.f .048, zzuc.d .197, zzpz.d .571, zzbt2.h .597, zzqf9.a .734,
zzqf9.c1 .771, zzqf10.c3 .773, zzwf .790, zzal.b .841, zzpz.c .856. (zzal.b, exact 1.000, is a few huge outliers, not a
wrong form.)

## Shape right, numbers off (pearson >= .9995): a formula / state detail -- 42 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzxc.c | zzxc | 0.399 | 0.399 | 1.000 | 0.999 |
| zzag.c | zzag | 0.792 | 0.792 | 1.000 | 1.000 |
| zzrb | zzrb | 0.857 | 0.873 | 1.000 | 1.000 |
| zzjb.b | zzjb | 0.887 | 0.887 | 1.000 | 1.000 |
| zzjb2.b | zzjb | 0.887 | 0.887 | 1.000 | 1.000 |
| zzeg2 | zzeg | 0.941 | 0.941 | 1.000 | 0.999 |
| zzow2 | zzow | 0.950 | 0.951 | 1.000 | 1.000 |
| zzbs2.b | zzbs | 0.964 | 0.968 | 1.000 | 1.000 |
| zzpz.b | zzpz | 0.979 | 0.979 | 1.000 | 1.000 |
| zzbo.c | zzbo | 0.982 | 0.982 | 1.000 | 1.000 |
| zzro.e | zzro | 0.982 | 0.997 | 1.000 | 1.000 |
| zzbo.a | zzbo | 0.988 | 0.988 | 1.000 | 1.000 |
| zzqo.d | zzqo | 0.988 | 0.988 | 1.000 | 0.997 |
| zzqo.e | zzqo | 0.988 | 0.988 | 1.000 | 0.998 |
| zzqo.a | zzqo | 0.989 | 0.989 | 1.000 | 0.999 |
| zzaa.a | zzaa | 0.994 | 0.994 | 1.000 | 1.000 |
| zzba | zzba | 0.994 | 0.995 | 1.000 | 1.000 |
| zzhi2.e | zzhi | 0.994 | 0.994 | 1.000 | 1.000 |
| zzgh2.b | zzgh | 0.996 | 0.996 | 1.000 | 1.000 |
| zzhi2.f | zzhi | 0.996 | 0.996 | 1.000 | 1.000 |
| zzhi2.l | zzhi | 0.996 | 0.996 | 1.000 | 1.000 |
| zzaa.b | zzaa | 0.997 | 0.997 | 1.000 | 1.000 |
| zzqo.c | zzqo | 0.997 | 0.997 | 1.000 | 1.000 |
| zzxt2 | zzxt | 0.997 | 0.997 | 1.000 | 1.000 |
| zzgh.b | zzgh | 0.998 | 0.998 | 1.000 | 1.000 |
| zzxt | zzxt | 0.998 | 0.998 | 1.000 | 1.000 |
| zzxt6 | zzxt | 0.998 | 0.998 | 1.000 | 1.000 |
| zzyj2.a | zzyj | 0.998 | 0.998 | 1.000 | 1.000 |
| zzyj5.a | zzyj | 0.998 | 0.998 | 1.000 | 1.000 |
| zzag2.e | zzag | 0.999 | 0.999 | 1.000 | 1.000 |
| zzcb | zzcb | 0.999 | 0.999 | 1.000 | 1.000 |
| zzsf.c | zzsf | 0.999 | 0.999 | 1.000 | 1.000 |
| zzts | zzts | 0.999 | 0.999 | 1.000 | 1.000 |
| zzxc.a | zzxc | 0.999 | 0.999 | 1.000 | 1.000 |
| zzxc.b | zzxc | 0.999 | 0.999 | 1.000 | 1.000 |
| zzxt5 | zzxt | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj2.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj4.a | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj4.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj5.b | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |
| zzyj5.c | zzyj | 0.999 | 0.999 | 1.000 | 1.000 |

## A few huge outliers (pearson < .9, spearman >= .9) -- 1 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzbt2.h | zzbt | 0.974 | 0.976 | 0.597 | 0.972 |

## Partly right (pearson 0-.9995) -- 63 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzho | zzho | 0.000 | 0.000 | 0.974 | 0.971 |
| zzho2 | zzho | 0.000 | 0.000 | 0.972 | 0.967 |
| zzjx.a | zzjx | 0.000 | 0.000 | 0.998 | 0.997 |
| zzuc.c | zzuc | 0.000 | 0.000 | 0.040 | 0.046 |
| zzuc.f | zzuc | 0.000 | 0.000 | 0.048 | 0.021 |
| zzxt3 | zzxt | 0.000 | 0.095 | 0.979 | 1.000 |
| zzjx2.a | zzjx | 0.001 | 0.001 | 0.998 | 0.996 |
| zzjx3.a | zzjx | 0.001 | 0.001 | 0.999 | 0.998 |
| zzjx3.b | zzjx | 0.001 | 0.001 | 0.978 | 0.958 |
| zzpz.d | zzpz | 0.001 | 0.001 | 0.571 | 0.551 |
| zzuc.d | zzuc | 0.003 | 0.003 | 0.197 | 0.307 |
| zzwa.j | zzwa | 0.005 | 0.005 | 0.954 | 0.956 |
| zzwa.k | zzwa | 0.005 | 0.005 | 0.912 | 0.802 |
| zzwf | zzwf | 0.019 | 0.019 | 0.790 | 0.754 |
| zzwa.i | zzwa | 0.022 | 0.022 | 0.948 | 0.954 |
| zzlf | zzlf | 0.028 | 0.028 | 0.901 | 0.899 |
| zzwa.g | zzwa | 0.057 | 0.070 | 0.963 | 0.930 |
| zzwa.f | zzwa | 0.060 | 0.072 | 0.959 | 0.926 |
| zzwa.h | zzwa | 0.060 | 0.060 | 0.923 | 0.925 |
| zzpz.c | zzpz | 0.075 | 0.075 | 0.856 | 0.806 |
| zzxc.d | zzxc | 0.082 | 0.986 | 0.999 | 0.999 |
| zzso | zzso | 0.138 | 0.140 | 0.949 | 0.934 |
| zzoe | zzoe | 0.273 | 0.276 | 0.969 | 0.959 |
| zzqf6.q.c1 | zzqf | 0.348 | 0.817 | 0.998 | 0.999 |
| zzop.a | zzop | 0.372 | 0.372 | 0.973 | 0.984 |
| zzop2.b | zzop | 0.375 | 0.375 | 0.989 | 0.986 |
| zzqf10.c3 | zzqf | 0.413 | 0.413 | 0.773 | 0.801 |
| zzqf6.q.a | zzqf | 0.496 | 0.836 | 0.998 | 1.000 |
| zzqf.q.c2 | zzqf | 0.543 | 0.965 | 0.998 | 0.998 |
| zzqf9.a | zzqf | 0.580 | 0.595 | 0.734 | 0.728 |
| zzqf.q.c1 | zzqf | 0.592 | 0.968 | 0.998 | 0.998 |
| zzqf9.c1 | zzqf | 0.601 | 0.682 | 0.771 | 0.783 |
| zzqf.q.c3 | zzqf | 0.623 | 0.964 | 0.999 | 0.999 |
| zzfq.b | zzfq | 0.646 | 0.649 | 0.995 | 0.998 |
| zzfq.e | zzfq | 0.647 | 0.649 | 0.995 | 0.998 |
| zzqf7.q.b | zzqf | 0.655 | 0.656 | 0.997 | 0.997 |
| zzie.c | zzie | 0.737 | 0.737 | 0.998 | 0.998 |
| zzie2.c | zzie | 0.737 | 0.737 | 0.997 | 0.998 |
| zzqf7.q.c2 | zzqf | 0.765 | 0.949 | 0.993 | 0.994 |
| zzqf.q.a | zzqf | 0.771 | 0.958 | 0.996 | 0.998 |
| zzie5.c | zzie | 0.774 | 0.774 | 0.997 | 0.998 |
| zzie4.c | zzie | 0.809 | 0.809 | 0.997 | 0.998 |
| zzqf7.q.c1 | zzqf | 0.818 | 0.957 | 0.993 | 0.996 |
| zzqf5.q.c1 | zzqf | 0.820 | 0.822 | 0.946 | 0.968 |
| zzqf5.q.c2 | zzqf | 0.822 | 0.825 | 0.970 | 0.979 |
| zzqf5.q.c4 | zzqf | 0.854 | 0.856 | 0.988 | 0.992 |
| zzqf8.q.c2 | zzqf | 0.868 | 0.920 | 0.983 | 0.983 |
| zzqf2.q.c1 | zzqf | 0.870 | 0.879 | 0.971 | 0.978 |
| zzqf8.q.c1 | zzqf | 0.899 | 0.933 | 0.982 | 0.986 |
| zzag.a | zzag | 0.905 | 0.905 | 0.999 | 0.999 |
| zzqf3.q.c1 | zzqf | 0.944 | 0.944 | 0.987 | 0.991 |
| zzeg | zzeg | 0.966 | 0.966 | 0.999 | 0.998 |
| zzwj.d | zzwj | 0.969 | 0.969 | 0.999 | 1.000 |
| zzqf4.q.c1 | zzqf | 0.973 | 0.973 | 0.998 | 0.998 |
| zzqf4.q.c2 | zzqf | 0.973 | 0.974 | 0.996 | 0.997 |
| zzwj.c | zzwj | 0.975 | 0.975 | 0.999 | 1.000 |
| zzwj.b | zzwj | 0.976 | 0.976 | 0.999 | 1.000 |
| zzie3.c | zzie | 0.979 | 0.979 | 0.999 | 0.999 |
| zzwj.a | zzwj | 0.979 | 0.979 | 0.998 | 1.000 |
| zzro2.c | zzro | 0.987 | 0.993 | 0.994 | 1.000 |
| zzqo.f | zzqo | 0.989 | 0.989 | 0.996 | 0.995 |
| zzqo.b | zzqo | 0.990 | 0.990 | 0.996 | 0.997 |
| zzbs.b | zzbs | 0.993 | 0.993 | 0.996 | 0.988 |

## Inverted or unrelated (pearson < 0) -- 0 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|


## No usable output (pearson NaN: the engine's column is constant / empty) -- 0 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
