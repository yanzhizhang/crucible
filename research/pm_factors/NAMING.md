# PM naming: what the letters seem to mean

`ZZ` is a common prefix on every name (meaning unknown). A trailing digit (`zzro2`, `zzgh2`) is a variant.
What each family COMPUTES is in docs/specs/PARAMS.md (one paragraph per family) and docs/specs/ZZ<XX>.md (the decoded
spec). This file only records readings of the letters (pinyin initials or English) and their confidence; an empty
reading = no idea.

## Letter conventions inside a family

| letter | meaning | confidence |
| --- | --- | --- |
| `n` / `q` | notional (CNY) / quantity (shares) | high (ZZGW, ZZXC, ZZMS, ZZTS) |
| `a` / `b` | ask (sell) side / bid (buy) side | medium |
| `ab`, `cd`, `ef` | sum of the pair | high (ZZGW identities) |
| `c`/`d`, `e`/`f` | second / third side pair at a higher threshold | medium (ZZUG) |
| `m` / `s` | mean / std | low |
| `c h l o` | close high low open | high (ZZDS) |
| `p` / `r` (state keys) | price-type / range- or return-type average | medium |
| `S` / `T` (state keys) | snapshot clock / trade clock | high |
| `f` / `s` (zzup) | fast (300 s) / slow (600 s) | high |
| `.t` | time of the last update | high |

## Day-end state families (.jz keys; rules in docs/PM_DATA.md section 6)

| name | what the state holds | reading | confidence |
| --- | --- | --- | --- |
| zzpk | day high / low / open, price EMA 300 s | peak | high |
| zzvx | true-range EMAs 30 s | volatility (VIX-like) | high |
| zzbd | price / return EMA on snapshot (S) and trade (T) clocks | 波动 bodong | medium |
| zzup | price EMA fast 300 s / slow 600 s | up (trend) | low |
| zzqj | volume, turnover, running VWAP | 区间 / 全价 ? | low |
| zzmh | highest snapshot price, distance from it | max high | medium |
| zzba | both-clock EMA of the snapshot price, range | bid-ask ? | low |
| zzfb | 20 s grid of cumulative amount | 分笔 fenbi | medium |
| zzgh | 15 s grid, buy-sell imbalance in 5 codes; nb = net buy | | |
| zzjb | 15 s grid flag: price 3.04 % below previous close | 警报 jingbao ? | low |
| zzhj | quarter-hour mids | | |
| zzxo / zzui | 10 s price grids to 14:57 | | |
| zzvm | volume and turnover | volume ... | low |
| cdc.lp | last price | last price | high |
| zzxu, zzeb, zzab2, zzcb, zztx | (see PM_DATA.md) | | |

## Model feature families (lgb_fn_v1_209: 209 features, 68 families)

Gain = the family's share of the model's split gain (the 202509 model folder; `run_cpp.py --gain` gives it for any
month). Rows by gain. Readings marked "name only" have no data behind them.

| family | gain | features | reading | confidence |
| --- | --- | --- | --- | --- |
| ro | 0.1289 | ro.a/b/e, ro2.a/b/c | return | low |
| qf | 0.0590 | qf, qf2-qf10 x q.a/b/c1-c4 |  |  |
| zl | 0.0563 | zl.d/f, zl2.b-i | 涨落 / 涨率 | medium |
| wa | 0.0535 | wa.a-k |  |  |
| gh | 0.0447 | gh.b, gh2.b |  |  |
| eu | 0.0393 | eu, eu2 |  |  |
| pe | 0.0381 | pe.a-e |  |  |
| al | 0.0278 | al.a-h | ask levels | medium |
| op | 0.0269 | op.a/i/j, op2.b | open ? (name only) | low |
| sf | 0.0233 | sf.c/d |  |  |
| el | 0.0233 | el.a/b |  |  |
| eg | 0.0213 | eg, eg2 |  |  |
| xu | 0.0210 | xu.a/b |  |  |
| ag | 0.0210 | ag.a/c, ag2.a/c/e/f |  |  |
| bt | 0.0209 | bt.a/b, bt2.a/h |  |  |
| sa | 0.0208 | sa.a/b, sa2.a/b |  |  |
| jx | 0.0186 | jx.a, jx2.a, jx3.a/b |  |  |
| fb | 0.0170 | fb.b, fb2.a | 分笔 | low |
| pp | 0.0168 | pp.a/b/e, pp2.d/e |  |  |
| ef | 0.0167 | ef, ef2 |  |  |
| ri | 0.0157 | ri.f, ri2.a/f | 日内 ? (name only) | low |
| yg | 0.0143 | yg.0.a, yg.1.a, yg2.0.b |  |  |
| ba | 0.0135 | ba |  |  |
| qo | 0.0135 | qo.a-f | quantity of orders | low |
| ie | 0.0123 | ie.c, ie2-ie5.c | imbalance | low |
| fe | 0.0116 | fe, fe2 |  |  |
| ab | 0.0112 | ab, ab2 |  |  |
| hi | 0.0112 | hi.b/h, hi2.b/c/e/f/h/i/l |  |  |
| vm | 0.0104 | vm, vm2 | volume ... | low |
| ho | 0.0097 | ho, ho2 |  |  |
| up | 0.0093 | up | up | low |
| pk | 0.0092 | pk | peak | high |
| uc | 0.0085 | uc.c/d/f |  |  |
| rg | 0.0083 | rg |  |  |
| aa | 0.0081 | aa.a/b |  |  |
| mh | 0.0072 | mh | max high | medium |
| yj | 0.0071 | yj.c/d, yj2.a/c, yj3.c, yj4.a/c, yj5.a/b/c | 溢价 ? (name only) | low |
| cb | 0.0070 | cb |  |  |
| xo | 0.0069 | xo |  |  |
| bo | 0.0069 | bo.a/c |  |  |
| jb | 0.0067 | jb.b, jb2.b |  |  |
| ja | 0.0066 | ja |  |  |
| fq | 0.0064 | fq.b/e |  |  |
| pz | 0.0062 | pz.a-d | 盘整 ? (name only) | low |
| hj | 0.0060 | hj |  |  |
| xc | 0.0053 | xc.a-d |  |  |
| dw | 0.0053 | dw | 档位 ? (name only) | low |
| wj | 0.0052 | wj.a-d | 委价 ? (name only) | low |
| vx | 0.0049 | vx.a | volatility | medium |
| lk | 0.0048 | lk, lk2, lk3 |  |  |
| zs | 0.0048 | zs.a | 涨速 ? (name only) | low |
| ts | 0.0047 | ts | taker side ? | low |
| xt | 0.0042 | xt, xt2/3/5/6 | 形态 ? (name only) | low |
| bs | 0.0041 | bs.b, bs2.b | buy / sell ? (name only) | low |
| ow | 0.0040 | ow2 |  |  |
| hx | 0.0034 | hx.d |  |  |
| hk | 0.0033 | hk.d | 回看 ? (name only) | low |
| ht | 0.0031 | ht | 回调 ? (name only) | low |
| kp | 0.0020 | kp | 开盘 ? (name only) | low |
| lf | 0.0019 | lf |  |  |
| or | 0.0015 | or.a, or2.a |  |  |
| so | 0.0015 | so |  |  |
| wf | 0.0014 | wf |  |  |
| av | 0.0012 | av, av2 | average ? (name only) | low |
| ko | 0.0012 | ko |  |  |
| mo | 0.0012 | mo | momentum ? (name only) | low |
| rb | 0.0012 | rb |  |  |
| oe | 0.0008 | oe |  |  |

## samplerS / samplerR families (hstats)

Layouts and rules: docs/PM_DATA.md sections 4-5; field by field: docs/specs/STATIC_INPUTS.md. Each samplerS cell is a
statistic over the last 22 trading days (a median for the tables whose rule is solved).

| name | what it holds | reading | confidence |
| --- | --- | --- | --- |
| ZZTS | q = buy-initiated amount per bar | taker side ? | low |
| ZZXC | n / q = amount / volume per bar | 成交 ? / execution | low |
| ZZMS | n / q = day-cumulative amount / volume; bl / bm / bs unknown | money by size ? | low |
| ZZAL | an / bn = ask / bid resting amount; da / db unknown | ask levels | medium |
| ZZDS | c h l o = snapshot close / high / low / open; ms / msr half spread, mb L1 depth, vr variance | daily stats | medium |
| ZZGW | na / nb / qa / qb notional / quantity per side, ab = a + b (baseline of ZZFQ) | 挂委 guawei ? | low |
| ZZQO | q = new-order volume | quantity of orders | low |
| ZZUG / ZZUG2 | baseline of the mean resting-order size (ZZUC); ZZUG2 folders are empty | | |
| ZZUG samplerSS | the daily ZZUG cube (ab cd s m a c b d) | | |
| ZZQI | read by ZZPP | queue imbalance ? | low |
| ZZVC | read by ZZHI | | |
| ZZWA | an / bn / aq / bq: book-size baselines of ZZWA | weighted ask ? | low |
| ZZHL | n, read by ZZDW | | |
| ZZSQ | one row, a / ab / b: mean order age at fill (ZZOP priors) | | |
| ZZAC | samplerR: as / bs size quantiles per 5-minute bar | | |
| ZZCR | samplerR: as / ps / ab / pb quantiles per stock | | |

## Our own names (rule from 2026-11-08)

PM's names are codes (`zzro2.a`); ours must not be. Every new factor we write is named
`<quantity>_<detail>_<window>`: whole words from a small vocabulary (return, imbalance, spread, depth, volume, amount,
skew, kurt, corr, ema, ...), the window in seconds with an `s` (`_300s`), units or scaling spelled out (`_rel`, `_bp`,
`_per_1e8_cny`). The module that computes it keeps one plain sentence per name, and reports print it next to the name.
Examples: `ofi_level1_norm_60s`, `realized_skew_900s`, `toxicity_abs_imb_1min_mean_1800s`, `tick_size_over_mid`; daily:
`log_close_price`, `tick_size_over_close`, `weekday_mon0`.
