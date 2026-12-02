# Data inputs per class (what the engine needs, where it comes from, whether it is read yet)

Paths are relative to the prod mirror root `<prod>` (97: `/work/pmrun/<D>/prodfiles` or `prodfiles_shift`); `{D}` = the
replayed trading day, `<D-1>` = the latest folder before D. "Engine" = the engine reads it today (sod.py / run_cpp.py /
the family). "On 97" is filled by the relay from a listing of the mirror (names / shapes only, never values).
Any NEW copy from 224 or 2.23 needs the user's own yes in the relay session.

## Shared, every day
| input | source | used by | engine | on 97 |
|---|---|---|---|---|
| L2 snapshots (price, best levels, 10-level depth, cumulative volume / amount, high / low / open / pre-close) | DataYes shm ring `datayes_shares_buffer` (MarketData 568 B), ring_export -> events.bin + levels.bin (CRULV002) | all snapshot families | yes | ? |
| L3 orders / trades / SZ cancels (order numbers, side, qty, price) | DataYes ring `datayes_shares_order_transaction_buffer` (120 B) | book (hob), all order / trade families | yes | ? |
| index snapshots 399300.SZ | same ring, event kind 4 | ZZZL, ZZFB | yes | ? |
| runtime constants (half-lives, windows, lists flattened `<term>.<key>.<i>`) | private `runtime_consts.tsv` + `flatten_lists.py` from `/work/exec/cfg.json` | all | yes | yes |
| yesterday's carried state | PM `.jz` (224 `p1_intrading_dcp/<D-1>.jz`) via `--prev` | ZZXU (seeded), ZZGH, ZZXO (seeded); ZZMH (NOT seeded: .t rebase rule open) | partial | ? |
| prior days' snapshot high / low (zzeg.c) | lake `prev_channel` -> chan.bin | ZZEG | yes (lake path) | ? |

## Start-of-day tables / constants
| class | input | source path | engine | on 97 |
|---|---|---|---|---|
| ZZPE a..e | STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD | `CEDxr4d/sod/barra/{D}_exp.nc` | yes | ? |
| ZZEL a / b | msr / SRisk | `hstats/sod/HS300/ZZDS/{D}/samplerS.nc` / `CEDxr4d/sod/barra/{D}_stats.nc` | yes | ? |
| ZZOP h / i / j | ab / a / b (I = 0) | `hstats/sod/HS300/ZZSQ/{D}/samplerS.nc` | yes (exact) | yes |
| ZZZL | PBeta | `CEDxr4d/sod/barra/{D}_stats.nc` | yes | ? |
| ZZZL | ret_adj (D and p1..p3) | `CEDxr4d/daily/{D}_SOD.nc`, `CEDxr4d/daily/p{1..3}/{D}_SOD.nc` | yes | yes |
| ZZZL | open / close of D-1..D-3 | `CEDxr4d/daily/p{1..3}/{D}_EOD.nc` | yes | yes |
| ZZZL | minute midPriceLastValid lags 1..3 | `1min_src/p{1..3}/{D}.nc` | yes | yes |
| ZZZL | index open / close, minute lastTradePrice (10399300) | `CEDxr4d/index/daily_eod/p{1..3}/{D}.nc`, `index/1min_src/p{1..3}/{D}.nc` | yes | yes |
| ZZWA | freeshare | `CEDxr4d/daily/{D}_SOD.nc` | yes | ? |
| ZZWA | aq / bq / bn / an; n | `hstats/sod/HS300/ZZWA/{D}/samplerS.nc`; `.../ZZMS/{D}/samplerS.nc` | yes | ? |
| ZZAL | an / bn / da / db; mb | `.../ZZAL/{D}/samplerS.nc`; ZZDS | yes | ? |
| ZZHI / ZZPP | ZZVC / ZZQI fields | `.../ZZVC/{D}/samplerS.nc`, `.../ZZQI/{D}/samplerS.nc` | yes | ? |
| ZZYJ / ZZLK (ZZXT) | ZZUG daily cube | `.../ZZUG/{D}/samplerSS.nc` | yes | ? |
| ZZUC | ab a b cd c d | `.../ZZUG/{D}/samplerS.nc` | yes | ? |
| ZZXC | q / n | `.../ZZXC/{D}/samplerS.nc` | yes | ? |
| ZZDW and others | ZZHL n, ZZMS | `.../ZZHL/{D}/samplerS.nc` | yes | ? |
| ZZTS | q | `.../ZZTS/{D}/samplerS.nc` | yes | ? |
| ZZFQ | qab qa qb nab na nb (+ day means) | `.../ZZGW/{D}/samplerS.nc` | yes | yes |
| ZZSO / ZZOE | as.q* / bs.q* per 48 bins | `hstats/HS300/ZZAC/<D-1>/samplerR.parquet` | yes | yes |
| ZZSO | vr | ZZDS samplerS | yes | ? |
| ZZWF | as / ps / ab / pb q50..q98 per stock | `hstats/HS300/ZZCR/<D-1>/samplerR.parquet` | yes | yes |
| ZZEF, ZZEU, ZZYG | list cfg (lvlIdxList, btsList, hls) | private tsv (flattened) | yes (ZZYG not built) | yes |

## Inputs still unidentified (block or guess)
| class | what | status |
|---|---|---|
| ZZJA | H (multi-day cumulative profile, prevDays) | back-solve on 97 vs ZZMS q pending |
| ZZWJ | lookback list (universe-keyed default) | k-scan on 97 after the slot 7 formula |
| ZZHO | band [0x158] / [0x160] (universe-keyed default) | open |
| ZZSA | day-info store values ("{}.{}.{}" checkpoint keys, adj) | parked: empirical match |
| ZZQF2 | q.forOut (string list) | engine reads no strings yet |
| ZZMH | rebase of the carried .t | open (open-clock bucket) |
| ZZYG / ZZPZ, ZZHK, ZZQO, ZZRB, ZZXT | per decode | pending decode |
