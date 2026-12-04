# SCOREBOARD -- every model column, unheld, 1202

Date 2026-12-03. Engine: feat/pm-repro 28d4d6b (97 tree = base 92b4358c0 + every research/engine/cpp/families header changed since, md5-checked equal to 28d4d6b). Input: /work/pmrun/20261202/ring_inputs (events.bin md5 21b964b5..., levels.bin ff374312..., as recorded when saved; not re-hashed for this run). Run: run_cpp.py --events-from, CRUCIBLE_UNHOLD=1, every other switch default (REC20 exchange, ZZQF clock exchange, ZZYJ_AGE ll). Graded by research/pm_capture/grade.py against the 1202 capture (1,382,113 PM rows, 1,382,039 with an engine match). Output /work/pmrun/20261202/engine_gradeI2. This UNHOLD run is a one-off at the user's request; the default build stays held.

**Totals (209 columns):** exact >= .999: 22 | .95-.999: 12 | .5-.95: 27 | < .5: 126 | not built: 22

Columns: exact = share of rows with float32(engine) == PM; close = |d| <= 1e-9 max(1, |PM|); med / max |d| over rows where both are finite; pm_nan = PM NaN while the engine is finite (0 everywhere here). Shares within 1e-6 / 1e-3 are not computed (grade.py does not emit them). Sorted worst first (exact, then close, then median |d| descending).

| # | column | family | exact | close | med abs d | max abs d | pm_nan |
|---|---|---|---|---|---|---|---|
| 1 | zzal.c | zzal | 0.0000 | 0.0000 | 8.3e+07 | 4.8e+09 | 0 |
| 2 | zzjb2.b | zzjb | 0.0000 | 0.0000 | 1.8e+04 | 3.6e+04 | 0 |
| 3 | zzjb.b | zzjb | 0.0000 | 0.0000 | 1.2e+04 | 2.4e+04 | 0 |
| 4 | zzag2.c | zzag | 0.0000 | 0.0000 | 5.7e+03 | 1.7e+04 | 0 |
| 5 | zzag2.a | zzag | 0.0000 | 0.0000 | 5.5e+03 | 1.6e+04 | 0 |
| 6 | zzpp.a | zzpp | 0.0000 | 0.0000 | 4e+03 | 5.1e+04 | 0 |
| 7 | zzpp.b | zzpp | 0.0000 | 0.0000 | 3.8e+03 | 3.2e+04 | 0 |
| 8 | zzag2.e | zzag | 0.0000 | 0.0000 | 2e+03 | 1.3e+04 | 0 |
| 9 | zzpp.e | zzpp | 0.0000 | 0.0000 | 15 | 84 | 0 |
| 10 | zzuc.c | zzuc | 0.0000 | 0.0000 | 11 | 59 | 0 |
| 11 | zzal.e | zzal | 0.0000 | 0.0000 | 1.5 | 56 | 0 |
| 12 | zzal.d | zzal | 0.0000 | 0.0000 | 0.51 | 18 | 0 |
| 13 | zzuc.f | zzuc | 0.0000 | 0.0000 | 0.28 | 9 | 0 |
| 14 | zzuc.d | zzuc | 0.0000 | 0.0000 | 0.25 | 4.4 | 0 |
| 15 | zzal.a | zzal | 0.0000 | 0.0000 | 0.066 | 0.19 | 0 |
| 16 | zzho2 | zzho | 0.0000 | 0.0000 | 0.06 | 0.97 | 0 |
| 17 | zzag2.f | zzag | 0.0000 | 0.0000 | 3.2e+02 | 7.6e+03 | 0 |
| 18 | zzor.a | zzor | 0.0000 | 0.0000 | 1.3 | 2 | 0 |
| 19 | zzho | zzho | 0.0000 | 0.0000 | 0.062 | 0.91 | 0 |
| 20 | zzie2.c | zzie | 0.0000 | 0.0000 | 0.45 | 2 | 0 |
| 21 | zzal.f | zzal | 0.0000 | 0.0000 | 1.1 | 11 | 0 |
| 22 | zzal.g | zzal | 0.0000 | 0.0000 | 0.53 | 2 | 0 |
| 23 | zzwa.g | zzwa | 0.0000 | 0.0003 | 6.7e-06 | 0.068 | 0 |
| 24 | zzal.h | zzal | 0.0000 | 0.0000 | 1.3e+02 | 1.2e+04 | 0 |
| 25 | zzie.c | zzie | 0.0000 | 0.0000 | 0.36 | 2 | 0 |
| 26 | zzxt3 | zzxt | 0.0000 | 0.0000 | 0.00079 | 3.4 | 0 |
| 27 | zzkp | zzkp | 0.0000 | 0.0000 | 0.051 | 0.67 | 0 |
| 28 | zzie5.c | zzie | 0.0000 | 0.0000 | 0.49 | 1.9 | 0 |
| 29 | zzwa.j | zzwa | 0.0001 | 0.0001 | 1.3e-05 | 0.07 | 0 |
| 30 | zzie4.c | zzie | 0.0001 | 0.0001 | 0.52 | 2 | 0 |
| 31 | zzsf.d | zzsf | 0.0001 | 0.0001 | 0.00059 | 0.034 | 0 |
| 32 | zzsf.c | zzsf | 0.0001 | 0.0001 | 0.00059 | 0.01 | 0 |
| 33 | zzbo.c | zzbo | 0.0002 | 0.0002 | 0.91 | 9.4 | 0 |
| 34 | zzvm | zzvm | 0.0002 | 0.0002 | 0.00016 | 1 | 0 |
| 35 | zzts | zzts | 0.0003 | 0.0003 | 36 | 5e+04 | 0 |
| 36 | zzwa.i | zzwa | 0.0004 | 0.0004 | 0.0052 | 24 | 0 |
| 37 | zzht | zzht | 0.0004 | 0.0004 | 0.51 | 1.8 | 0 |
| 38 | zzpz.d | zzpz | 0.0007 | 0.0007 | 2.2 | 15 | 0 |
| 39 | zzwa.k | zzwa | 0.0008 | 0.0008 | 0.0017 | 9.9 | 0 |
| 40 | zzyg.0.a | zzyg | 0.0008 | 0.0008 | 0.75 | 6 | 0 |
| 41 | zzyg.1.a | zzyg | 0.0009 | 0.0009 | 0.82 | 7.2 | 0 |
| 42 | zzyj3.c | zzyj | 0.0012 | 0.0012 | 0.24 | 1.2 | 0 |
| 43 | zzyg2.0.b | zzyg | 0.0012 | 0.0012 | 1.2 | 7.7 | 0 |
| 44 | zzfq.b | zzfq | 0.0016 | 0.0016 | 0.046 | 6.7 | 0 |
| 45 | zzfq.e | zzfq | 0.0016 | 0.0016 | 0.047 | 7 | 0 |
| 46 | zzqf6.q.c1 | zzqf | 0.0018 | 0.0062 | 0.00051 | 0.055 | 0 |
| 47 | zzqf9.c1 | zzqf | 0.0021 | 0.0063 | 0.0015 | 0.056 | 0 |
| 48 | zzlk | zzlk | 0.0021 | 0.0021 | 0.28 | 1 | 0 |
| 49 | zzbo.a | zzbo | 0.0022 | 0.0022 | 0.018 | 0.77 | 0 |
| 50 | zzup | zzup | 0.0024 | 0.0024 | 5.3e-05 | 0.018 | 0 |
| 51 | zzxt5 | zzxt | 0.0024 | 0.0024 | 0.24 | 2 | 0 |
| 52 | zzqf.q.c1 | zzqf | 0.0024 | 0.0067 | 0.00073 | 0.056 | 0 |
| 53 | zzxt6 | zzxt | 0.0028 | 0.0028 | 0.25 | 2 | 0 |
| 54 | zzwa.h | zzwa | 0.0029 | 0.0029 | 0.012 | 6.8e+03 | 0 |
| 55 | zzwa.f | zzwa | 0.0029 | 0.0032 | 5.9e-06 | 0.0079 | 0 |
| 56 | zzeu2 | zzeu | 0.0029 | 0.0029 | 0.96 | 2 | 0 |
| 57 | zzbt2.h | zzbt | 0.0030 | 0.0032 | 0.00047 | 0.071 | 0 |
| 58 | zzxt | zzxt | 0.0030 | 0.0030 | 0.4 | 1.6 | 0 |
| 59 | zzxt2 | zzxt | 0.0030 | 0.0030 | 0.4 | 1.6 | 0 |
| 60 | zzyj5.c | zzyj | 0.0030 | 0.0030 | 0.61 | 2 | 0 |
| 61 | zzeu | zzeu | 0.0032 | 0.0032 | 0.86 | 2 | 0 |
| 62 | zzag.c | zzag | 0.0034 | 0.0034 | 0.37 | 1.9 | 0 |
| 63 | zzdw | zzdw | 0.0042 | 0.0042 | 0.015 | 7.8 | 0 |
| 64 | zzqf7.q.c1 | zzqf | 0.0043 | 0.0086 | 0.0011 | 0.055 | 0 |
| 65 | zzqf.q.c2 | zzqf | 0.0053 | 0.0097 | 0.00073 | 0.056 | 0 |
| 66 | zzag.a | zzag | 0.0060 | 0.0060 | 0.26 | 2 | 0 |
| 67 | zzlk3 | zzlk | 0.0065 | 0.0065 | 0.21 | 1 | 0 |
| 68 | zzyj2.c | zzyj | 0.0076 | 0.0076 | 0.58 | 2 | 0 |
| 69 | zzqf.q.c3 | zzqf | 0.0088 | 0.0132 | 0.00072 | 0.056 | 0 |
| 70 | zzqf8.q.c1 | zzqf | 0.0093 | 0.0135 | 0.0016 | 0.071 | 0 |
| 71 | zzqf2.q.c1 | zzqf | 0.0093 | 0.0136 | 0.0015 | 0.079 | 0 |
| 72 | zzyj4.c | zzyj | 0.0101 | 0.0101 | 0.7 | 2 | 0 |
| 73 | zzqf7.q.c2 | zzqf | 0.0106 | 0.0150 | 0.0011 | 0.055 | 0 |
| 74 | zzhx.d | zzhx | 0.0109 | 0.0109 | 5.2 | 1e+02 | 0 |
| 75 | zzhi2.h | zzhi | 0.0109 | 0.0109 | 0.0018 | 1.7 | 0 |
| 76 | zzhi2.i | zzhi | 0.0112 | 0.0112 | 0.0028 | 0.87 | 0 |
| 77 | zzhi2.c | zzhi | 0.0115 | 0.0115 | 0.0098 | 2.5 | 0 |
| 78 | zzpz.c | zzpz | 0.0122 | 0.0122 | 0.28 | 2 | 0 |
| 79 | zzpp2.d | zzpp | 0.0124 | 0.0124 | 0.017 | 6.4 | 0 |
| 80 | zzpp2.e | zzpp | 0.0127 | 0.0127 | 0.03 | 1.8 | 0 |
| 81 | zzhi.h | zzhi | 0.0133 | 0.0133 | 0.0017 | 10 | 0 |
| 82 | zzhi2.b | zzhi | 0.0138 | 0.0138 | 0.0062 | 4.4 | 0 |
| 83 | zzqf5.q.c1 | zzqf | 0.0140 | 0.0183 | 0.0018 | 0.1 | 0 |
| 84 | zzyj.c | zzyj | 0.0175 | 0.0175 | 0.66 | 2 | 0 |
| 85 | zzwf | zzwf | 0.0191 | 0.0191 | 0.14 | 10 | 0 |
| 86 | zzlk2 | zzlk | 0.0219 | 0.0219 | 0.25 | 1 | 0 |
| 87 | zzxu.b | zzxu | 0.0224 | 0.0224 | 0.0029 | 0.079 | 0 |
| 88 | zzxu.a | zzxu | 0.0224 | 0.0224 | 0.0015 | 0.049 | 0 |
| 89 | zzqf8.q.c2 | zzqf | 0.0226 | 0.0270 | 0.0016 | 0.071 | 0 |
| 90 | zzhi.b | zzhi | 0.0232 | 0.0232 | 0.0034 | 10 | 0 |
| 91 | zzjx.a | zzjx | 0.0243 | 0.0243 | 0.0089 | 0.11 | 0 |
| 92 | zzrg | zzrg | 0.0255 | 0.0255 | 0.0098 | 16 | 0 |
| 93 | zzpz.a | zzpz | 0.0276 | 0.0276 | 0.17 | 2 | 0 |
| 94 | zzjx2.a | zzjx | 0.0279 | 0.0279 | 0.0088 | 0.11 | 0 |
| 95 | zzjx3.a | zzjx | 0.0283 | 0.0283 | 0.0089 | 0.11 | 0 |
| 96 | zzso | zzso | 0.0385 | 0.0439 | 0.19 | 6.2e+02 | 0 |
| 97 | zzjx3.b | zzjx | 0.0392 | 0.0392 | 0.0098 | 0.11 | 0 |
| 98 | zzor2.a | zzor | 0.0438 | 0.0438 | 0.6 | 2 | 0 |
| 99 | zzqf5.q.c2 | zzqf | 0.0480 | 0.0522 | 0.0016 | 0.1 | 0 |
| 100 | zzyj5.b | zzyj | 0.0603 | 0.0603 | 0.064 | 2 | 0 |
| 101 | zzpz.b | zzpz | 0.0673 | 0.0731 | 0.53 | 10 | 0 |
| 102 | zzyj.d | zzyj | 0.0674 | 0.0674 | 0.75 | 2 | 0 |
| 103 | zzie3.c | zzie | 0.0839 | 0.0839 | 0.41 | 2 | 0 |
| 104 | zzxc.c | zzxc | 0.0887 | 0.0887 | 0.7 | 10 | 0 |
| 105 | zzxc.d | zzxc | 0.0887 | 0.1037 | 9.1e-05 | 4.9 | 0 |
| 106 | zzxc.b | zzxc | 0.0958 | 0.0958 | 0.56 | 10 | 0 |
| 107 | zzgh.b | zzgh | 0.0974 | 0.0974 | 4 | 24 | 0 |
| 108 | zzqf10.c3 | zzqf | 0.1057 | 0.1146 | 0.0017 | 0.067 | 0 |
| 109 | zzow2 | zzow | 0.1085 | 0.1112 | 0.00016 | 0.13 | 0 |
| 110 | zzbs.b | zzbs | 0.1115 | 0.1582 | 0.0023 | 0.083 | 0 |
| 111 | zzgh2.b | zzgh | 0.1126 | 0.1126 | 4 | 24 | 0 |
| 112 | zzqf3.q.c1 | zzqf | 0.1134 | 0.1176 | 0.0012 | 0.066 | 0 |
| 113 | zzqf5.q.c4 | zzqf | 0.1357 | 0.1401 | 0.0011 | 0.1 | 0 |
| 114 | zzqf4.q.c2 | zzqf | 0.1532 | 0.1762 | 0.00076 | 0.055 | 0 |
| 115 | zzqf4.q.c1 | zzqf | 0.1634 | 0.1675 | 0.00078 | 0.055 | 0 |
| 116 | zzro.e | zzro | 0.1773 | 0.4016 | 7.3e-09 | 0.028 | 0 |
| 117 | zzba | zzba | 0.1839 | 0.1969 | 1.9e-07 | 0.14 | 0 |
| 118 | zzoe | zzoe | 0.1947 | 0.2044 | 0.0024 | 10 | 0 |
| 119 | zzaa.a | zzaa | 0.1948 | 0.1948 | 53 | 2.6e+05 | 0 |
| 120 | zzro2.c | zzro | 0.2061 | 0.3364 | 2e-07 | 32 | 0 |
| 121 | zzaa.b | zzaa | 0.2472 | 0.2472 | 3 | 2.4e+02 | 0 |
| 122 | zzmh | zzmh | 0.3340 | 0.3401 | 0.0069 | 0.094 | 0 |
| 123 | zzav2 | zzav | 0.4085 | 0.4085 | 2.4e-07 | 7.6 | 0 |
| 124 | zzqf6.q.a | zzqf | 0.4232 | 0.7084 | 4.7e-10 | 0.034 | 0 |
| 125 | zzav | zzav | 0.4347 | 0.4353 | 4.5e-08 | 4 | 0 |
| 126 | zzrb | zzrb | 0.4984 | 0.5881 | 5.7e-13 | 1 | 0 |
| 127 | zzqf9.a | zzqf | 0.5256 | 0.5444 | 0 | 0.046 | 0 |
| 128 | zzko | zzko | 0.5329 | 0.5364 | 0 | 0.86 | 0 |
| 129 | zzyj2.a | zzyj | 0.5734 | 0.5734 | 0 | 1.8 | 0 |
| 130 | zzyj5.a | zzyj | 0.5734 | 0.5734 | 0 | 1.8 | 0 |
| 131 | zzro2.b | zzro | 0.5859 | 0.8772 | 0 | 0.017 | 0 |
| 132 | zzro.b | zzro | 0.6090 | 0.6329 | 0 | 0.024 | 0 |
| 133 | zzqf7.q.b | zzqf | 0.6272 | 0.6281 | 0 | 2 | 0 |
| 134 | zzro.a | zzro | 0.6339 | 0.6339 | 0 | 0.036 | 0 |
| 135 | zzal.b | zzal | 0.6339 | 0.6339 | 0 | 0.69 | 0 |
| 136 | zzef | zzef | 0.6380 | 0.6445 | 0 | 7.7 | 0 |
| 137 | zzqo.e | zzqo | 0.6392 | 0.6392 | 0 | 2.3e+09 | 0 |
| 138 | zzef2 | zzef | 0.6408 | 0.6472 | 0 | 7.7 | 0 |
| 139 | zzqf.q.a | zzqf | 0.6515 | 0.8000 | 0 | 0.038 | 0 |
| 140 | zzyj4.a | zzyj | 0.6692 | 0.6692 | 0 | 2 | 0 |
| 141 | zzeg | zzeg | 0.7011 | 0.7011 | 0 | 0.045 | 0 |
| 142 | zzhi2.l | zzhi | 0.7478 | 0.7478 | 0 | 0.83 | 0 |
| 143 | zzhi2.f | zzhi | 0.7479 | 0.7479 | 0 | 3 | 0 |
| 144 | zzbt.b | zzbt | 0.7522 | 0.7838 | 0 | 0.0021 | 0 |
| 145 | zzwa.a | zzwa | 0.7590 | 0.7590 | 0 | 0.11 | 0 |
| 146 | zzhi2.e | zzhi | 0.7688 | 0.7688 | 0 | 2 | 0 |
| 147 | zzwa.c | zzwa | 0.7774 | 0.7774 | 0 | 0.3 | 0 |
| 148 | zzwa.b | zzwa | 0.7908 | 0.7908 | 0 | 0.18 | 0 |
| 149 | zzwa.e | zzwa | 0.8532 | 0.8532 | 0 | 0.092 | 0 |
| 150 | zzwa.d | zzwa | 0.8631 | 0.8631 | 0 | 0.069 | 0 |
| 151 | zzro2.a | zzro | 0.8771 | 0.8772 | 0 | 0.017 | 0 |
| 152 | zzcb | zzcb | 0.9191 | 0.9191 | 0 | 2.8e+03 | 0 |
| 153 | zzzs.a | zzzs | 0.9477 | 0.9568 | 0 | 6e-08 | 0 |
| 154 | zzri2.f | zzri | 0.9507 | 0.9507 | 0 | 0.13 | 0 |
| 155 | zzbs2.b | zzbs | 0.9552 | 0.9608 | 0 | 0.045 | 0 |
| 156 | zzri.f | zzri | 0.9642 | 0.9642 | 0 | 0.071 | 0 |
| 157 | zzwj.d | zzwj | 0.9644 | 0.9644 | 0 | 0.88 | 0 |
| 158 | zzwj.c | zzwj | 0.9701 | 0.9701 | 0 | 0.91 | 0 |
| 159 | zzwj.b | zzwj | 0.9723 | 0.9723 | 0 | 0.94 | 0 |
| 160 | zzwj.a | zzwj | 0.9747 | 0.9747 | 0 | 0.93 | 0 |
| 161 | zzri2.a | zzri | 0.9766 | 0.9766 | 0 | 0.13 | 0 |
| 162 | zzhk.d | zzhk | 0.9891 | 0.9891 | 0 | 0.087 | 0 |
| 163 | zzfe2 | zzfe | 0.9907 | 0.9907 | 0 | 4.9e+03 | 0 |
| 164 | zzfe | zzfe | 0.9971 | 0.9971 | 0 | 4.9e+03 | 0 |
| 165 | zzxc.a | zzxc | 0.9989 | 0.9989 | 0 | 79 | 0 |
| 166 | zzzl2.c | zzzl | 0.9994 | 0.9994 | 0 | 0.097 | 0 |
| 167 | zzzl2.d | zzzl | 0.9994 | 0.9994 | 0 | 0.18 | 0 |
| 168 | zzzl2.b | zzzl | 0.9994 | 0.9994 | 0 | 0.095 | 0 |
| 169 | zzzl2.f | zzzl | 0.9994 | 0.9994 | 0 | 0.13 | 0 |
| 170 | zzzl2.i | zzzl | 0.9994 | 0.9994 | 0 | 0.2 | 0 |
| 171 | zzzl2.g | zzzl | 0.9994 | 0.9994 | 0 | 0.18 | 0 |
| 172 | zzzl2.e | zzzl | 0.9994 | 0.9994 | 0 | 0.2 | 0 |
| 173 | zzvm2 | zzvm | 0.9999 | 0.9999 | 0 | 2.2e-06 | 0 |
| 174 | zzpe.e | zzpe | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 175 | zzbt2.a | zzbt | 0.9999 | 0.9999 | 0 | 0.0022 | 0 |
| 176 | zzpe.c | zzpe | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 177 | zzpe.b | zzpe | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 178 | zzbt.a | zzbt | 0.9999 | 0.9999 | 0 | 0.0022 | 0 |
| 179 | zzzl.f | zzzl | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 180 | zzel.a | zzel | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 181 | zzel.b | zzel | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 182 | zzop.i | zzop | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 183 | zzop.j | zzop | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 184 | zzpe.d | zzpe | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 185 | zzxo | zzxo | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 186 | zzpe.a | zzpe | 0.9999 | 0.9999 | 0 | 0 | 0 |
| 187 | zzzl.d | zzzl | 0.9999 | 0.9999 | 0 | 0 | 0 |

**Not built (22, no engine output):** zzfb.b (zzfb), zzpk (zzpk), zzfb2.a (zzfb), zzab2 (zzab), zzhj (zzhj), zzop2.b (zzop), zzja (zzja), zzsa2.b (zzsa), zzsa2.a (zzsa), zzqo.c (zzqo), zzsa.b (zzsa), zzsa.a (zzsa), zzeg2 (zzeg), zzop.a (zzop), zzvx.a (zzvx), zzqo.a (zzqo), zzab (zzab), zzqo.f (zzqo), zzqo.b (zzqo), zzmo (zzmo), zzqo.d (zzqo), zzlf (zzlf)

## 15 worst: first mismatch and samples

For all 15 the first mismatching row is the first output row of the day (src_epoch 1796175000 = 09:30:00): wrong from the start, not an open-boundary drift. Two rows each: the first mismatch (sid 601872) and a fixed later row (sid 605117, 14:21:55). (Values as printed by grade.py --samples; PM values are float32.)

| column | sid | time | PM | engine | reading |
|---|---|---|---|---|---|
| zzal.c | 601872 | 09:30:00 | -28439696.0 | 28439696.0 | exact sign flip (PM = -engine) on all 4 samples |
|  | 605117 | 14:21:55 | -62386692.0 | 62379040.0 |  |
| zzjb2.b | 601872 | 09:30:00 | 0.010487353429198265 | 24.0 | engine ~ a count (24, 30299), PM ~ 1e-2 ratio |
|  | 605117 | 14:21:55 | 0.00039530900539830327 | 30299.0 |  |
| zzjb.b | 601872 | 09:30:00 | 0.010487353429198265 | 24.0 | same as zzjb2.b |
|  | 605117 | 14:21:55 | 0.00039530900539830327 | 20199.0 |  |
| zzag2.c | 601872 | 09:30:00 | 284.214599609375 | 0.0 | PM ~ 284 / 9760 (price-like scale), engine ~ 0 |
|  | 605117 | 14:21:55 | 9759.5849609375 | -0.6024200320243835 |  |
| zzag2.a | 601872 | 09:30:00 | 284.2150573730469 | -0.36614173650741577 | same scale gap as zzag2.c |
|  | 605117 | 14:21:55 | 9863.2958984375 | -0.543749988079071 |  |
| zzpp.a | 601872 | 09:30:00 | 5.989603519439697 | 1680.120849609375 | PM ~ 6 / 22, engine 1680 / -7013 |
|  | 605117 | 14:21:55 | 21.813676834106445 | -7012.7470703125 |  |
| zzpp.b | 601872 | 09:30:00 | 6.135290622711182 | 930.0567016601562 | same as zzpp.a |
|  | 605117 | 14:21:55 | 22.013181686401367 | -8419.8330078125 |  |
| zzag2.e | 601872 | 09:30:00 | 284.2158203125 | 186.37110900878906 | PM ~ 284 / 10051, engine 186 / 6138 |
|  | 605117 | 14:21:55 | 10051.126953125 | 6138.486328125 |  |
| zzpp.e | 601872 | 09:30:00 | 5.29504919052124 | 6.2646870613098145 | PM 5.3 / 18.0, engine 6.3 / -1.4 |
|  | 605117 | 14:21:55 | 18.01011848449707 | -1.443874716758728 |  |
| zzuc.c | 601872 | 09:30:00 | -13.851682662963867 | -13.80309772491455 | close at 09:30 (-13.85 vs -13.80), far later |
|  | 605117 | 14:21:55 | 3.349947690963745 | -7.189301490783691 |  |
| zzal.e | 601872 | 09:30:00 | 0.21044869720935822 | 1.70802640914917 | PM 0.21 / -0.20, engine 1.7 / 2.2 |
|  | 605117 | 14:21:55 | -0.19529005885124207 | 2.151512384414673 |  |
| zzal.d | 601872 | 09:30:00 | -0.022150246426463127 | -0.4787620007991791 | different values |
|  | 605117 | 14:21:55 | 0.08428230881690979 | -0.6193588376045227 |  |
| zzuc.f | 601872 | 09:30:00 | -0.42985934019088745 | -0.22701820731163025 | different values |
|  | 605117 | 14:21:55 | 0.03600317984819412 | -0.3588564395904541 |  |
| zzuc.d | 601872 | 09:30:00 | -0.4002193510532379 | -0.26605165004730225 | different values |
|  | 605117 | 14:21:55 | 0.04882451146841049 | -0.3388369083404541 |  |
| zzal.a | 601872 | 09:30:00 | 0.04483228921890259 | -0.031238842755556107 | sign differs, magnitude ~0.7x |
|  | 605117 | 14:21:55 | 0.041398681700229645 | -0.028476791456341743 |  |

## Fix log (worst first)
| date | columns | evidence | change | commit / next grade |
|---|---|---|---|---|
| 2026-12-03 | zzal.a..h | zzal.c PM = -engine exactly on all 4 samples (full-depth notional difference) | ZZAL side 1 (book+0x10) = BIDS again, reverting c76a095 for ZZAL only | WRONG, reverted in 00a7eda: grade K put zzal.a..h at 0; grade L with asks .634-.759. ZZAL book+0x10 = ASKS |
| 2026-12-03 | zzag2.a / c / e | PM 284.215 / 284.2146 / 284.2158 at 09:30:00 (age-like, ~09:25:16 order time), 9760-10051 later; engine imbalances ~0 | none yet: output store order of slot 7 0xc3c70 to be reread (spec maps a..c to imbalances) | relay read |
| 2026-12-03 | zzpp.a / b / e | PM 6 / 22 vs engine 1680 / -7013 | none yet: ZZQI field binding [0x114..0x128] and the int at level+0x10 | relay read |
| 2026-12-03 | zzjb.b / zzjb2.b | PM 0.010487 for BOTH blen variants (blen-independent ratio); engine's 25 idx + 5 b + code encoding is wrong | none yet: slot 7 f5a60 output .b | relay read |
| 2026-12-03 | zzuc.c / d / f | 09:30 close (-13.85 vs -13.80), apart later | none yet: AOS layout (open) | relay read |
| 2026-12-03 | zzag* (grade J, 532d56c) | zzag2.a 0 -> .393, zzag.a .006 -> .416; zzag2.c / e / f stay 0. Samples: PM c = engine e and PM e = engine c (sid 301165 2555.33 / 2663.41); afternoon PM ages + up to 5400 s (600066 14:21:55 12189 vs 8395) | ZZAG asks first (book+0x10 = asks), age on the local wall clock; ZZYJ default age ww | 6d9c64d / grade K |
| 2026-12-03 | grade K (6d9c64d + 75f368b + c4f0174 zzal) | zzag2.e 0 -> .890, zzag2.f 0 -> .890, zzag.a .416 -> .880, zzag2.c 0 -> .860, zzag2.a .393 -> .776, zzag.c .002 -> .664; zzyj2.a / zzyj5.a .573 -> .872, zzyj4.a .669 -> .899; zzal.a..h .64-.76 (J) -> 0 | zzal back to asks (00a7eda) to test | grade L |
| 2026-12-03 | zzpp.a..f | ctor read: ZZQI [0x114..0x128] = ab, a, b, cd, c, d; level+0x10 = lvlPlain order count; a..c = cbrt(diff), d..f plain z, empty book cbrt(F) | 75f368b | graded in K (zzpp not in K's CHG list: unchanged) |
| 2026-12-03 | zzjb.b / zzjb2.b | the engine emitted out[0] (composite code) as .b; .b = out[1] = last / pre_close - 1 | 6855f3a | grade L |
| 2026-12-03 | zzuc.d / f | slot 5 read: D = [0x170..0x180] written only in the ctor = whole-day means of yesterday's ZZUG cd / c / d (0x1367b0) | e577d89 | grade L |
| 2026-12-03 | grade L (00a7eda + 6855f3a + e577d89) | zzjb.b / zzjb2.b 0 -> .898; zzal.a..h 0 -> .634-.759 (asks restored: book+0x10 = ASKS for ZZAL, c4f0174 was wrong); zzuc.c / d / f and zzpp.* exact shares unchanged | samples next for zzpp, zzuc | -- |
| 2026-12-03 | grade M / N (139e0bc / 877d75b: ZZUC AOS hists from rested / matched orders, D = day means) | zzuc.c / f exact share .000593 (M) -> .000492 (N); every other column unchanged. N debug (CRUCIBLE_ZZPP_DBG=603392) 13:30:57: engine DA / DB = 582 / 380 order counts, ZZQI F = 9049.96, 9607.53, 8392.55, 5713.25, 5656.27, 5606.42; PM a^3 = 9110, b^3 = 9388, e = 17.99 -> PM DA >= ~9400 (not an order count) and F4 ~ 522 | ae33e65 probe CRUCIBLE_ZZPP_W=lots | grade O |
| 2026-12-03 | grade O (ae33e65, CRUCIBLE_ZZPP_W=lots) | zzpp2.d / e .0124 / .0127 -> .0001 / .0008: per-level int is not qty in lots (probe removed in dd039ff) | -- | disproven |
| 2026-12-03 | grade P (dd039ff: ZZPP lvlId == 0 -> cbrt(F), 0xffa75 tests lvlId) | zzpp.a / b / e 0 -> .0130; zzpp2.d / e back to .0124 / .0127. Residual: on 37,233 rows (8 sids) every PM zzpp.a = float32(engine) at a time 0..60 s later (lag q5..q95 = 3 / 15 / 30 / 45 / 60 s): PM reads the next minute row of ZZQI | c6e0cc8 probe CRUCIBLE_TAB_AHEAD | grade R |
| 2026-12-03 | grade Q (perf/grade-loop 617aa94 merged onto dd039ff, CRUCIBLE_PROFILE=1) | regrade gate for the book-family speedup: grade TSV identical to P; matrix (1410578 x 214) identical after sorting rows (row order differs run to run), 0 columns differing bitwise. Profile vs grade M: stocks cpu 2637 -> 1046 s; zzag 766 -> 58, zzie 683 -> 89, zzyj 368 -> 63, zzhi 308 -> 138 s | 617aa94 | PASSED |
| 2026-12-03 | grade R (CRUCIBLE_TAB_AHEAD=ZZQI) | zzpp.a / b / e .013 -> .999946; zzpp2.e .0127 -> .9757; zzpp2.d .0124 -> .9537; zzie.c .0030 -> .0038 | c6e0cc8 | ZZQI read one row ahead |
| 2026-12-03 | grade S (CRUCIBLE_TAB_CEIL=ZZQI + run_cpp --grade gate) | CEIL (first label >= t) = AHEAD on every graded row (no column changed vs R). C++ in-place grade tsv == grade.py tsv on the same run: GATE_IDENTICAL. Totals: >= .999 25, .95-.999 14, .5-.95 42, < .5 128, not built 0 | 552007c | gate passed |
| 2026-12-03 | grade T (TAB_AHEAD on all 14 samplerS tables) | AHEAD is per table: better for ZZVC (zzhi.b / h .02 -> .94, zzhi2.e / f / l .75 -> .98-.99, zzhi2.b / c / h / i .01 -> .81-.84), ZZHL (zzdw .004 -> .725), ZZGW (zzfq.b / e .002 -> .042); WORSE for ZZAL (zzal.d / e / f / g .63-.76 -> .006-.010) and the ZZWA set (zzwa.a..e .76-.86 -> .007-.46); no change elsewhere. Next: AHEAD = ZZQI, ZZVC, ZZHL, ZZGW only; find what separates the two groups | -- | open |
| 2026-12-04 | grade U (TAB_CEIL = ZZQI, ZZVC, ZZHL, ZZGW, ZZUG, ZZAC: the END-labelled tables, first label after 09:30) | vs S: zzhi2.f / l .748 -> .987, zzhi2.e .769 -> .981, zzhi.b / h .02 -> .94, zzhi2.b / c / h / i .01 -> .81-.84, zzdw .004 -> .725, zzfq.b / e .002 -> .042; no column worse (ZZAL / ZZWA keep the floor seek). C++ --grade GATE_IDENTICAL. Separator found: label convention, not the family | -- | rule |
| 2026-12-04 | daytab default seek by label convention | `day_table::end_labelled()` = first label > 09:30:00 -> first label >= now; START-labelled -> last label <= now. CRUCIBLE_TAB_CEIL / _FLOOR force either. Grade V (no env): every exact share == U, C++ gate identical | (this commit) | default |
| 2026-12-04 | ZZGH slot 7 out order (crucible item 1) | 0xe5200: out[0] stored at e548b, out[1] at e54a8 = T[m] (rbx+0x1a8) + 25 m (17bd70) + 5 c (17bd68), the engine's .b exactly (zzgh.hpp). No swap; zzgh.b miss is in m / c / the T index | -- | open |
| 2026-12-04 | ZZFB slots 5 / 6 / 7 (crucible item 0) | vtable 0x1b1d70, own code slots 5 / 6 / 7 only. out[0] = 800 F / (A + B), out[1] = 800 F[k] / (A[k] + B[k]): F = stock snapshot amount (slot 5 rec+0x30, already state-exact), A / B = rec+0x30 of two fixed index instruments (slot 6, pointers [0x1d0] / [0x1d8] from a static registry at 1b7e10, names not yet read). docs/specs/ZZFB.md | -- | needs index amount input |
| 2026-12-04 | grades W / X / Y (ZZOP 75aca68: default / SWAP=1 / LOOKUP=after, vs V) | zzop.a .037 / 0 / .2346; zzop2.b .008 / 0 / .1554. LOOKUP=after made the default by crucible | 75aca68 | open (age unit / seed) |
| 2026-12-04 | grades Z / ZA / ZB (ZZPK slots 5 / 7 coded, no seed / D = prev close / PRE=1) | zzpk 0 -> .0022 / .0020 / .0022; PM >= engine on every row (ratio q50 2.15), PM .084 at 09:30:02 vs ours .003 -> carried state | c23d734 | -- |
| 2026-12-04 | grades ZD / ZE / ZF (ZZPK loadCp seed from the .jz: all / no D / Ema only) | zzpk .0224 / .0010 / 0; ZD corr .9998, ratio q01 / q50 / q99 .977 / 1.0003 / 1.016, exact at the open, drift through the day -> the carried Ema's time (p.wgt ~86 after a full day: PM decays within the day; max() time would not) | (pushed) | probing EMAT |
| 2026-12-04 | grade ZC (zzhj model column) | built, exact 0: engine zzhj all 0 -- v[k] came from a 16-entry CRUCIBLE_HJ_PREV the grade never sets; PM's v is the .jz zzhj.c.0..151 (seeded since 8cdc989) | 8cdc989 | grade ZG |
| 2026-12-04 | grade ZG (zzhj seeded from the .jz zzhj.c.0..151) | zzhj 0 -> .454 | d9dce11 | open |
| 2026-12-04 | grades ZH / ZI (ZZPK EMAT = zero / 14400, header-only tarball) | matrix bit-identical to ZD: NOT REBUILT -- tar xzf restored the archive's (older) mtimes, so run_cpp's mtime check kept the old exe. Deliveries now use tar xzf --touch | -- | void |
| 2026-12-04 | grade ZJ (97 synced to 8fc3c8d incl. zzab, vs ZG) | zzab 0 -> .0011 (close .0028); zzop.a .037 -> .2346, zzop2.b .008 -> .1554 (LOOKUP=after default); others unchanged | 8fc3c8d | open |
| 2026-12-04 | grade ZK (rebuilt, CRUCIBLE_ZZPK_EMAT=zero) | zzpk .0224 -> .6086 (close .6088): the carried Ema's time restarts at 0 on today's trading clock | 8c6bb04 | candidate default |
| 2026-12-04 | grades ZL / ZO / ZP / ZQ (EMAT = p.t - 14400 / 14200 / 13800 / 12600) | zzpk .6286 / .6998 / .5823 / .4717. Misses only 09:30-10:00 (engine / PM ratio 1.0000 at q05..q95 after 10:00). Carried p.t in the .jz = 14490..14549 (end of yesterday's window on the trading clock), p.wgt 81..113; same for zzeg.c.rEma, zzab2.r, zzxu.p | -- | -- |
| 2026-12-04 | ZZEG slot 5 0xdbe20 read; grades ZM / ZN (zzeg_pm, raw carried t; W0 hold / mid) | H [0x128] / L [0x130] from rec+0x78 / +0x80; span [0x138] = (H + L) * 0.5; Ema@0x148.push(e, span). zzeg .701 (rule path) -> .158 both: bias all day (ratio q95 1.005) | 2ef3559 | carry time |
| 2026-12-04 | grades ZR / ZS / ZT (CRUCIBLE_CARRY_T = first / 14400 / zero on every loadCp Ema, vs ZM) | zzeg .158 -> .662 / .658 / .662; zzpk .609 / .629 / .609; zzxu.a .022 -> .236 / .255 / .236, zzxu.b .022 -> .227 / .249 / .226 | 422cb4d | -- |
| 2026-12-04 | grades ZU / ZV (zzeg half-life 300 / + push on every snapshot) | ZU = ZM (no change); ZV zzeg .157 | 478eb68 | disproven |
| 2026-12-04 | grades ZW / ZX / ZY / ZZ (CARRY_T shift 14300 / 14100, absolute =300 / =200) | zzpk .656 / .639 / .719 / .646; zzxu.a .283 / .266 / .348 / .273; zzxu.b .275 / .259 / .334 / .266; zzeg ~.643-.657 flat. One absolute restart time beats any per-stock shift | 40978bc | sweeping |
| 2026-12-04 | grades YA..YG (CARRY_T absolute =450 / =700 / =1100 / =1800, hl, =250, =350) | zzpk .633 / .586 / .542 / .482, hl .7195 (= =300 bitwise), .668 / .677; zzxu.a .260 / .221 / .197 / .183, hl .348, .294 / .304; zzeg .56-.66. Peak exactly at t = the term's half-life: the carried Ema does not decay for one half-life after the open. Made the default (CARRY_T=raw restores the old path); PM's restore code still unread | a270736 | default (empirical) |
| 2026-12-04 | grade 1203 (second day: lake HS300 ring + 399300 / 399905, plain mirror, b1fc91f, UNHOLD) vs YH (1202) | >= .999 25 -> 25; >= .9 46 -> 49; >= .5 89 -> 89; mean exact .404 -> .405. Up: zzaa .221 -> .264, zzmh .334 -> .366, zzow .109 -> .131, zzpk .719 -> .735, zzjb .898 -> .914; down: zzeg .329 -> .292, zzdw .725 -> .704. Fixes hold on a second day. zzfb still 0: slot 6 fed index AMOUNTS but index rec+0x30 = the LEVEL (QTAPI_LAYOUT.md) | ee16e39 (level) | FB1 pending |
| 2026-12-04 | ZZFB diagnostic on grade 1203 (amount input) + ZQ5 / ZQ6 | ee16e39 (level) was WRONG: PM / engine med zzfb.b 1.089 (p10 / p90 .695 / 1.638), zzfb2.a 1.898 (1.862 / 1.960), engine nonzero 1.0 -> amounts are the right input (the SZ index copies come as snapshot records). zzfb2.a ~1.9 tight: denominator suspect (one index only?) -> probe CRUCIBLE_ZZFB_SUM=a / b. ZQ5 (zzqf drop rule) bit-identical to S; ZQ6 (thr float32) zzqf7.q.b .627 -> .463: thr is double | (this commit) | default back to amount |

## Alpha check (2026-12-04, research/pm_capture/alpha_cmp.py on grade S, every 10th 3 s bucket: 138,407 rows, 475 marks)
Session map (facts, from PM's own rows: the session whose 3-fit mean reproduces alpha): s1 tod 34200..34800 (09:30-09:40),
s2 34801..36000 (-10:00), s3 36001..52200 (-14:30), s4 52201..close. 1 row unmatched. PM rows through the models: |d| q99 1.3e-13,
per-mark Spearman 1.0000 (pipeline verified; only the fits' summation order differs).
| rows | exact | Pearson | per-mark Spearman | decile overlap |
|---|---|---|---|---|
| engine, all | 0 | 0.394 | 0.538 (475 marks) | 0.424 |
| s1 09:30-09:40 | 0 | -0.041 | 0.084 | 0.209 |
| s2 09:40-10:00 | 0 | 0.437 | 0.382 | 0.366 |
| s3 10:00-14:30 | 0 | 0.554 | 0.555 | 0.422 |
| s4 14:30-close | 0 | 0.729 | 0.713 | 0.562 |
Gain share in columns already >= .999 exact: 0.240. Families by lost = sum(gain share x (1 - exact)): zzqf .036, zzgh .032, zzfb .030,
zzwa .028, zzro .026, zzxu .026, zzeu .023, zzsf .022, zzjx .021, zzsa .021, zzeg .013, zzab .012, zzuc .012, zzpk .012, zzqo .011,
zzhj .011, zzal .011, zzup .011, zzop .010. Top columns: zzfb2.a .019, zzgh2.b .016, zzro2.c .016, zzgh.b .016, zzxu.a .013,
zzxu.b .013, zzeu .012, zzpk .012, zzwa.j .012, zzfb.b .012, zzsf.c .011, zzeu2 .011, zzjx3.b .011, zzsf.d .011, zzhj .011.

## Correlation grade (2026-12-04, 5e4716b, 4e0c19a columns; 209 cols per day, pearson / spearman over rows where both finite)
| day | metric | >=.9999 | .999 | .99 | .9 | <.9 | nan |
|---|---|---|---|---|---|---|---|
| 1202 | pearson | 56 | 17 | 17 | 21 | 76 | 22 |
| 1202 | spearman | 55 | 26 | 15 | 21 | 70 | 22 |
| 1203 | pearson | 57 | 20 | 21 | 20 | 71 | 20 |
| 1203 | spearman | 55 | 28 | 17 | 21 | 68 | 20 |
(zzsa.* nan in both: zzsa_pm did not exist yet; it now gives 1203 zzsa.a .976 / zzsa.b .973 / zzsa2.a .964 / zzsa2.b .957, pearson 1, misses = 1 float32 ulp.)
1202 vs grade M: mean exact .3382 -> .4135, >= .999 22 -> 26; drops: zzeg .701 -> .657 (1203 .585 -> .366, not env: bisecting), zzuc.c / .f .00059 -> .00049.
Triage:
- sign flips (side swap): zzeu / zzeu2 pearson -1.0000, zzbo.c -.98.
- pearson ~0 but spearman ~1 (a few outliers): zzfe / zzfe2 (exact .99), zzro2.c, zzal.b, zzxc.d, zzro.e, zzrg.
- shape right, numbers off (exact < .9, pearson >= .9999): 32 cols 1202 / 34 1203: zzwa.a-e, zzal.*, zzag2.*, zzpk, zzdw, zzab/2, zzaa.a/b, zzgh.b / zzgh2.b, zzow2, zzav/2, zzko, zzrb, zzbt.b, zzxu.a, zzhj, (1203) zzro.a/b, zzef/2.
- zzfb.b: the lake rebuild drops 000300.SH (raw 1203 ring 8720 recs, lake ring 0), but zzfb2.a is exact with 399300 alone, so B = 000300.SH is unproven: registry 1b7e10 names first.
- 1202 PROFILE: 1053 s cpu (scored rows 719 s, events 335 s); top blocks zzhi 137, zzag 57, zzbs 46, zzri 21, zzhk 14 s.
Triage fixes (1203, relay, pushed 1b621b7): zzeu / zzeu2 .0003 -> .99949 / .99948 (sides swapped: V1 = ask qty, V2 = bid qty;
CRUCIBLE_ZZEU_SIDE=old), zzbo.c = b - a (pearson -.983 -> +.983, exact .00009 -> .00245; zzbo.a scale still off, close .11;
CRUCIBLE_ZZBO_C=ab), zzsa / zzsa2 .957-.976 (zzsa_pm, misses 1 float32 ulp). zzeg: the drop is ffed1b9's carry_time = hl
(1202 .701 -> .657, 1203 .585 -> .366), waits on PM's carried-Ema restore read. zzfb.b: PM holds one value per 20 s bin, above
zzfb2.a; ruled out on 1203 (600519 / 601318 / 300750): narrower index bins, auction-excluded ratio, running mean of the per-bin
ratio, per-bin increments; next = ctor widths [0x140]/[0x180] + registry 1b7e10. zzfe / zzfe2 outliers: 10 rows at 34206-34208
where PM's window holds a zero return (repeated snapshot) the engine lacks.
Carry rule and zzbo (2026-12-04 night, relay eng3 / eng4, 97 engine synced to HEAD; --lake on every run):
- 1202 CRUCIBLE_CARRY_T hl vs raw (exact): zzxu.a .348 / .022, zzxu.b .334 / .022, zzpk .720 / .022, zzab2 .367 / .022,
  zzeg .658 / .158 (M .701), zzbo.a .0022 both. hl stays the global default; zzeg's M value came from another change
  between M and ffed1b9 (bisect pending).
- 1203 zzeg with chan.bin (--lake): .366 -> .585; the earlier 1203 runs had no channel rows. zzbo.c b - a confirmed (.0024).
- zzbo.a: no zzbo keys in the seed .jz (carry ruled out). pm/eng median by 10 min on 1203 rises 1.01 (09:30) -> 1.42
  (10:50) -> 1.08 (11:30), then 1.0000 from 13:00: a morning-only difference cleared at the lunch boundary.
1204 (third graded day; day-chain rings, capture cap4, synced engine, --lake): exact >= .999 29 / 209, >= .9 55, mean exact
.4422; pearson >= .999 81, .99 19, .9 22, .5 36, < .5 35, nan 16. PM replay deterministic (alpha md5 equal in two runs).
Double-clock scan of every slot listing: only ZZBO slot 5 feeds a clock result back into 132aa0 (zzbo fix in eng6);
ZZHO / ZZQF / ZZUI call it twice on the same or a fresh input (not double).
Three-day stability (1202 / 1203 / 1204 exact) of the "shape right, numbers off" set: zzko .533 / .533 / .537, zzal.c/e/f/g
.64 / .63 / .61 (identical within a day), zzal.a = zzal.d = zzwa.a .76 / .77 / .70, zzpk .72 / .735 / .735, zzab .71 / .72 / .71,
zzdw .73 / .70 / .71, zzav .44 / .47 / .41, zzrb .50 / .48 / .51, zzgh.b ~.10. Stable across days = formula detail, not data;
equal shares across families (zzal.a / zzwa.a) suggest a shared helper. Next: exact share per 10-minute bucket for these.
