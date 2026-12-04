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
| day | exact >= .999 | mean exact | pearson >= .999 | pearson nan |
|---|---|---|---|---|
| 1202 | 26 | .414 | 73 | 22 |
| 1203 | 29 | .447 | 77 | 20 |
| 1204 | 29 | .442 | 81 | 16 |
1204 is the reference day below (engine = feat/pm-repro HEAD synced on 97, rings = the day-chain copy, capture cap4).
Exact >= .999 on 1204 (29): zzbt.a zzbt2.a zzel.a zzel.b zzeu zzeu2 zzfb2.a zzja zzop.i zzop.j zzpe.a zzpe.b zzpe.c
zzpe.d zzpe.e zzpp.a zzpp.b zzpp.e zzvm2 zzxo zzzl.d zzzl.f zzzl2.b zzzl2.c zzzl2.d zzzl2.e zzzl2.f zzzl2.g zzzl2.i.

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
- zzal / zzdw: misses are on SH stocks (SZ .82-.88 exact, SH .48-.62); both read the engine's reconstructed L3 book (hob).
  Each SH snapshot is independently right or wrong (flips every 3 s), so the SH input path (snapshot vs same-timestamp L3
  order, SH deletes in the order stream) is the suspect. Same-timestamp tie order is ruled out (61 of 973,853 SH snapshots tie).
- zzav / zzav2: SZ market / best-own orders (price 0) now pass on_order (0aecd84): 1204 zzav .410 -> .564, zzav2
  .386 -> .585. The rest of the gap is still SZ-side.
- zzko, zzrb, zzab, zzgh.b: same exact share on both exchanges and on all three days: formula detail, not data.
- zzpk (and zzxu): exact 100 % from 11:20 on. The carried restart time is not the cause (1204: zero / first / raw all
  worse than hl); next suspect: the carried sum / weight (the seed holds one zzpk key).
- zzbo.a / zzbo.c: the double trading clock of slot 5 is the default now (0aecd84): 1203 zzbo.a pearson .981 -> .9999,
  exact .002 -> .255; zzbo.c pearson 1.0000, exact .201. The remaining gap is numeric (table rows are 1204, pre-fix).
- zzfb: solved (cb342d3). zzfb.b = 800 * c[k] / (c3[k] + c5[k]) from YESTERDAY's bins in the seed .jz: exact .99995 / 1.0000 / .99993 on 1202 / 1203 / 1204; zzfb2.a .99995 after the first-tick fix. Totals after it: exact >= .999 29 / 30 / 30, pearson >= .999 82 / 87 / 84.
- zzeg: needs chan.bin (--lake); remaining gap open. zzeg2: no output.
- zzfe / zzfe2: solved (7c81f3d): the first in-window snapshot pushes a return of 0. zzfe .99991 / .99988, zzfe2 .99983 / .99974 (1202 / 1203), pearson 1.
- zzuc: the engine's order-size means are ~2x PM's: the book counts aggressors and both legs of a trade where PM counts orders that come to rest and the resting leg only. Probe under grade.
- zzht: solved: slot 5 zeroes the buy / sell accumulators after each push (ring of per-interval notionals). zzht .99984 / .99987 / .99979 (1202 / 1203 / 1204), pearson 1.
- zzie*.c: wrong from the first scored row (PM already has values at 09:30:00; the engine 0 on SZ): pre-open input or side mapping, open.
- Columns with no output (group N) and inverted ones (group I): not yet decoded or wired.
- Alpha (1204, alpha_cmp): engine vs PM pearson .825 (s1 .521, s2 .583, s3 .877, s4 .903), exact 0; gain share already in
  columns >= .999: .290. Priority by lost gain (gain share x (1 - exact)): zzqf .036, zzgh .032, zzwa .028, zzro .027,
  zzsf .022, zzjx .021, zzxu .020, zzeg .017, zzal .012, zzuc .012, zzfb .012.


## Shape right, numbers off (pearson >= .9995): a formula / state detail -- 50 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzgh.b | zzgh | 0.099 | 0.099 | 1.000 | 1.000 |
| zzow2 | zzow | 0.111 | 0.113 | 1.000 | 1.000 |
| zzgh2.b | zzgh | 0.113 | 0.113 | 1.000 | 1.000 |
| zzaa.a | zzaa | 0.206 | 0.206 | 1.000 | 1.000 |
| zzaa.b | zzaa | 0.257 | 0.257 | 1.000 | 1.000 |
| zzxu.a | zzxu | 0.271 | 0.271 | 1.000 | 1.000 |
| zzab2 | zzab | 0.375 | 0.619 | 1.000 | 1.000 |
| zzav2 | zzav | 0.585 | -- | -- | -- |
| zzav | zzav | 0.564 | -- | -- | -- |
| zzhj | zzhj | 0.491 | 0.497 | 1.000 | 0.999 |
| zzrb | zzrb | 0.505 | 0.583 | 1.000 | 1.000 |
| zzko | zzko | 0.537 | 0.540 | 1.000 | 1.000 |
| zzro.b | zzro | 0.568 | 0.608 | 1.000 | 1.000 |
| zzal.c | zzal | 0.609 | 0.609 | 1.000 | 1.000 |
| zzal.e | zzal | 0.609 | 0.609 | 1.000 | 1.000 |
| zzro.a | zzro | 0.609 | 0.609 | 1.000 | 1.000 |
| zzal.f | zzal | 0.609 | 0.609 | 1.000 | 1.000 |
| zzal.g | zzal | 0.609 | 0.609 | 1.000 | 1.000 |
| zzal.h | zzal | 0.611 | 0.611 | 1.000 | 1.000 |
| zzef | zzef | 0.635 | 0.645 | 1.000 | 1.000 |
| zzef2 | zzef | 0.638 | 0.648 | 1.000 | 1.000 |
| zzag.c | zzag | 0.649 | 0.649 | 1.000 | 1.000 |
| zzal.d | zzal | 0.699 | 0.699 | 1.000 | 1.000 |
| zzwa.a | zzwa | 0.699 | 0.699 | 1.000 | 1.000 |
| zzal.a | zzal | 0.699 | 0.699 | 1.000 | 1.000 |
| zzab | zzab | 0.706 | 1.000 | 1.000 | 1.000 |
| zzdw | zzdw | 0.708 | 0.708 | 1.000 | 1.000 |
| zzpk | zzpk | 0.735 | 0.736 | 1.000 | 1.000 |
| zzbt.b | zzbt | 0.735 | 0.769 | 1.000 | 1.000 |
| zzag2.a | zzag | 0.743 | 0.743 | 1.000 | 1.000 |
| zzwa.d | zzwa | 0.808 | 0.808 | 1.000 | 1.000 |
| zzag2.c | zzag | 0.817 | 0.817 | 1.000 | 1.000 |
| zzwa.b | zzwa | 0.819 | 0.819 | 1.000 | 1.000 |
| zzwa.c | zzwa | 0.819 | 0.819 | 1.000 | 1.000 |
| zzjb.b | zzjb | 0.887 | 0.887 | 1.000 | 1.000 |
| zzjb2.b | zzjb | 0.887 | 0.887 | 1.000 | 1.000 |
| zzag2.f | zzag | 0.893 | 0.893 | 1.000 | 1.000 |
| zzag2.e | zzag | 0.893 | 0.893 | 1.000 | 1.000 |
| zzwa.e | zzwa | 0.918 | 0.918 | 1.000 | 1.000 |
| zzsa2.b | zzsa | 0.924 | 0.997 | 1.000 | 1.000 |
| zzri2.f | zzri | 0.931 | 0.931 | 1.000 | 1.000 |
| zzri.f | zzri | 0.946 | 0.946 | 1.000 | 1.000 |
| zzsa.b | zzsa | 0.948 | 0.998 | 1.000 | 1.000 |
| zzpp2.d | zzpp | 0.952 | 0.952 | 1.000 | 1.000 |
| zzbs2.b | zzbs | 0.964 | 0.968 | 1.000 | 1.000 |
| zzzs.a | zzzs | 0.964 | 0.969 | 1.000 | 1.000 |
| zzsa2.a | zzsa | 0.965 | 0.991 | 1.000 | 1.000 |
| zzpp2.e | zzpp | 0.973 | 0.973 | 1.000 | 1.000 |
| zzsa.a | zzsa | 0.979 | 0.996 | 1.000 | 1.000 |
| zzxc.a | zzxc | 0.999 | 0.999 | 1.000 | 1.000 |

## A few huge outliers (pearson low, spearman >= .9) -- 4 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzxc.d | zzxc | 0.082 | 0.097 | 0.561 | 0.968 |
| zzro2.c | zzro | 0.193 | 0.318 | 0.088 | 0.999 |
| zzfe2 | zzfe | 0.991 | 0.991 | 0.019 | 1.000 |
| zzfe | zzfe | 0.997 | 0.997 | 0.017 | 1.000 |

## Partly right (pearson .04-.999) -- 102 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzfb.b | zzfb | 0.000 | 0.000 | 0.940 | 0.937 |
| zzvm | zzvm | 0.000 | 0.000 | 0.132 | 0.769 |
| zzsf.c | zzsf | 0.000 | 0.000 | 0.984 | 0.961 |
| zzwa.j | zzwa | 0.000 | 0.000 | 0.907 | 0.954 |
| zzsf.d | zzsf | 0.000 | 0.000 | 0.985 | 0.960 |
| zzyj3.c | zzyj | 0.000 | 0.000 | 0.155 | 0.057 |
| zzuc.d | zzuc | 0.000 | 0.000 | 0.131 | 0.207 |
| zzuc.f | zzuc | 0.000 | 0.000 | 0.077 | 0.127 |
| zzuc.c | zzuc | 0.000 | 0.000 | 0.038 | 0.059 |
| zzwa.h | zzwa | 0.000 | 0.000 | 0.631 | 0.560 |
| zzts | zzts | 0.000 | 0.000 | 0.406 | 0.167 |
| zzho | zzho | 0.000 | 0.000 | 0.949 | 0.943 |
| zzho2 | zzho | 0.000 | 0.000 | 0.939 | 0.929 |
| zzbt2.h | zzbt | 0.000 | 0.000 | 0.089 | 0.101 |
| zzwa.f | zzwa | 0.000 | 0.000 | 0.541 | 0.558 |
| zzxt2 | zzxt | 0.000 | 0.000 | 0.709 | 0.713 |
| zzxt | zzxt | 0.000 | 0.000 | 0.710 | 0.716 |
| zzwa.g | zzwa | 0.000 | 0.000 | 0.596 | 0.573 |
| zzkp | zzkp | 0.000 | 0.000 | 0.561 | 0.544 |
| zzht | zzht | 0.000 | 0.000 | 0.104 | 0.097 |
| zzie5.c | zzie | 0.000 | 0.000 | 0.178 | 0.149 |
| zzie4.c | zzie | 0.000 | 0.000 | 0.240 | 0.212 |
| zzwa.i | zzwa | 0.000 | 0.000 | 0.729 | 0.923 |
| zzwa.k | zzwa | 0.001 | 0.001 | 0.912 | 0.801 |
| zzyg.0.a | zzyg | 0.001 | 0.001 | 0.799 | 0.783 |
| zzyg2.0.b | zzyg | 0.001 | 0.001 | 0.201 | 0.220 |
| zzyg.1.a | zzyg | 0.001 | 0.001 | 0.765 | 0.719 |
| zzup | zzup | 0.002 | 0.002 | 0.892 | 0.938 |
| zzbo.a | zzbo | 0.002 | 0.002 | 0.986 | 0.980 |
| zzqf9.c1 | zzqf | 0.002 | 0.003 | 0.440 | 0.389 |
| zzbo.c | zzbo | 0.003 | 0.003 | 0.986 | 0.964 |
| zzyj5.c | zzyj | 0.004 | 0.004 | 0.275 | 0.241 |
| zzqf7.q.c1 | zzqf | 0.004 | 0.005 | 0.829 | 0.826 |
| zzqf6.q.c1 | zzqf | 0.004 | 0.006 | 0.829 | 0.825 |
| zzqf.q.c1 | zzqf | 0.005 | 0.006 | 0.832 | 0.827 |
| zzhx.d | zzhx | 0.008 | 0.008 | 0.720 | 0.760 |
| zzqf.q.c2 | zzqf | 0.009 | 0.009 | 0.771 | 0.771 |
| zzyj2.c | zzyj | 0.009 | 0.009 | 0.283 | 0.250 |
| zzxt5 | zzxt | 0.010 | 0.010 | 0.220 | 0.309 |
| zzqf7.q.c2 | zzqf | 0.010 | 0.011 | 0.766 | 0.766 |
| zzqf8.q.c1 | zzqf | 0.010 | 0.011 | 0.842 | 0.835 |
| zzxt6 | zzxt | 0.011 | 0.011 | 0.204 | 0.292 |
| zzqf2.q.c1 | zzqf | 0.011 | 0.012 | 0.732 | 0.724 |
| zzrg | zzrg | 0.013 | 0.013 | 0.895 | 0.971 |
| zzqf.q.c3 | zzqf | 0.013 | 0.014 | 0.889 | 0.878 |
| zzyj4.c | zzyj | 0.015 | 0.015 | 0.264 | 0.228 |
| zzqf5.q.c1 | zzqf | 0.016 | 0.017 | 0.677 | 0.675 |
| zzfq.b | zzfq | 0.019 | 0.019 | 0.847 | 0.813 |
| zzfq.e | zzfq | 0.019 | 0.019 | 0.848 | 0.810 |
| zzwf | zzwf | 0.019 | 0.019 | 0.790 | 0.754 |
| zzyj.c | zzyj | 0.020 | 0.020 | 0.273 | 0.241 |
| zzqf8.q.c2 | zzqf | 0.023 | 0.023 | 0.778 | 0.790 |
| zzso | zzso | 0.030 | 0.034 | 0.744 | 0.899 |
| zzpz.a | zzpz | 0.033 | 0.033 | 0.046 | -0.033 |
| zzqf5.q.c2 | zzqf | 0.042 | 0.043 | 0.701 | 0.729 |
| zzyj5.b | zzyj | 0.065 | 0.065 | 0.938 | 0.938 |
| zzxc.c | zzxc | 0.082 | 0.082 | 0.222 | 0.846 |
| zzxc.b | zzxc | 0.089 | 0.089 | 0.196 | 0.754 |
| zzyj.d | zzyj | 0.090 | 0.090 | 0.026 | 0.022 |
| zzqf10.c3 | zzqf | 0.092 | 0.094 | 0.727 | 0.738 |
| zzie3.c | zzie | 0.097 | 0.097 | 0.051 | 0.051 |
| zzqf3.q.c1 | zzqf | 0.103 | 0.103 | 0.826 | 0.821 |
| zzbs.b | zzbs | 0.111 | 0.144 | 0.299 | 0.264 |
| zzqf4.q.c2 | zzqf | 0.139 | 0.155 | 0.802 | 0.801 |
| zzba | zzba | 0.141 | 0.147 | 0.997 | 0.988 |
| zzqf4.q.c1 | zzqf | 0.144 | 0.145 | 0.821 | 0.811 |
| zzop2.b | zzop | 0.149 | 0.149 | 0.988 | 0.986 |
| zzro.e | zzro | 0.166 | 0.380 | 0.991 | 0.997 |
| zzqf5.q.c4 | zzqf | 0.169 | 0.170 | 0.868 | 0.883 |
| zzoe | zzoe | 0.194 | 0.201 | 0.957 | 0.947 |
| zzop.a | zzop | 0.235 | 0.235 | 0.971 | 0.983 |
| zzxu.b | zzxu | 0.257 | 0.257 | 0.978 | 0.997 |
| zzmh | zzmh | 0.405 | 0.411 | 0.946 | 0.896 |
| zzqf6.q.a | zzqf | 0.429 | 0.703 | 0.926 | 0.910 |
| zzeg | zzeg | 0.490 | 0.490 | 0.523 | 0.724 |
| zzqf9.a | zzqf | 0.543 | 0.556 | 0.720 | 0.710 |
| zzro2.b | zzro | 0.579 | 0.876 | 0.996 | 0.998 |
| zzal.b | zzal | 0.609 | 0.609 | 0.841 | 1.000 |
| zzqo.e | zzqo | 0.638 | 0.638 | 0.933 | 0.927 |
| zzqf7.q.b | zzqf | 0.655 | 0.656 | 0.997 | 0.997 |
| zzqf.q.a | zzqf | 0.660 | 0.804 | 0.915 | 0.898 |
| zzhi2.b | zzhi | 0.789 | 0.789 | 0.997 | 0.997 |
| zzhi2.h | zzhi | 0.789 | 0.789 | 0.997 | 0.997 |
| zzhi2.c | zzhi | 0.855 | 0.855 | 0.998 | 0.999 |
| zzhi2.i | zzhi | 0.855 | 0.855 | 0.998 | 0.998 |
| zzyj2.a | zzyj | 0.864 | 0.864 | 0.999 | 0.999 |
| zzyj5.a | zzyj | 0.864 | 0.864 | 0.999 | 0.999 |
| zzro2.a | zzro | 0.876 | 0.876 | 0.990 | 0.990 |
| zzag.a | zzag | 0.893 | 0.893 | 0.999 | 0.999 |
| zzyj4.a | zzyj | 0.894 | 0.894 | 0.999 | 0.999 |
| zzcb | zzcb | 0.920 | 0.920 | 0.952 | 0.997 |
| zzhi.h | zzhi | 0.930 | 0.930 | 0.979 | 0.982 |
| zzhi.b | zzhi | 0.932 | 0.932 | 0.978 | 0.981 |
| zzri2.a | zzri | 0.969 | 0.969 | 0.999 | 0.999 |
| zzwj.d | zzwj | 0.969 | 0.969 | 0.999 | 1.000 |
| zzwj.c | zzwj | 0.975 | 0.975 | 0.999 | 1.000 |
| zzwj.b | zzwj | 0.976 | 0.976 | 0.999 | 1.000 |
| zzhi2.e | zzhi | 0.977 | 0.977 | 0.997 | 0.997 |
| zzwj.a | zzwj | 0.979 | 0.979 | 0.998 | 1.000 |
| zzhi2.f | zzhi | 0.988 | 0.988 | 0.996 | 0.997 |
| zzhi2.l | zzhi | 0.988 | 0.988 | 0.994 | 0.997 |
| zzhk.d | zzhk | 0.991 | 0.991 | 0.999 | 0.999 |

## Inverted or unrelated (pearson < 0) -- 8 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzxt3 | zzxt | 0.000 | 0.000 | -0.103 | -0.059 |
| zzor.a | zzor | 0.000 | 0.000 | -0.192 | -0.157 |
| zzie2.c | zzie | 0.000 | 0.000 | -0.153 | -0.165 |
| zzpz.d | zzpz | 0.001 | 0.001 | -0.444 | -0.436 |
| zzie.c | zzie | 0.001 | 0.001 | -0.212 | -0.224 |
| zzpz.c | zzpz | 0.016 | 0.016 | -0.025 | -0.072 |
| zzpz.b | zzpz | 0.045 | 0.050 | -0.076 | -0.004 |
| zzor2.a | zzor | 0.052 | 0.052 | -0.308 | -0.337 |

## No usable output (pearson NaN: the engine's column is constant / empty) -- 16 columns (1204)
| column | family | exact | close | pearson | spearman |
|---|---|---|---|---|---|
| zzqo.c | zzqo | 0.000 | 0.000 | nan | nan |
| zzeg2 | zzeg | 0.000 | 0.000 | nan | nan |
| zzvx.a | zzvx | 0.000 | 0.000 | nan | nan |
| zzqo.a | zzqo | 0.000 | 0.000 | nan | nan |
| zzqo.f | zzqo | 0.000 | 0.000 | nan | nan |
| zzqo.b | zzqo | 0.000 | 0.000 | nan | nan |
| zzmo | zzmo | 0.000 | 0.000 | nan | nan |
| zzqo.d | zzqo | 0.000 | 0.000 | nan | nan |
| zzlf | zzlf | 0.000 | 0.000 | nan | nan |
| zzlk | zzlk | 0.001 | 0.001 | nan | nan |
| zzlk3 | zzlk | 0.006 | 0.006 | nan | nan |
| zzjx.a | zzjx | 0.018 | 0.018 | nan | nan |
| zzlk2 | zzlk | 0.023 | 0.023 | nan | nan |
| zzjx2.a | zzjx | 0.024 | 0.024 | nan | nan |
| zzjx3.a | zzjx | 0.024 | 0.024 | nan | nan |
| zzjx3.b | zzjx | 0.047 | 0.047 | nan | nan |
