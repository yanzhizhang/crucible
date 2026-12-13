# Ex-rights days: the carried state moves to the new price base

Status: fitted from PM's replay output on one stock-day (601816 on 20261203, ratio 65/66), not yet read in the binary.
In the engine by default (runner.hpp, at seeding; `CRUCIBLE_EXR=0` switches it off; PM_QUIRKS 27). The automatic
detection finds one stock of 300 on 1203 (seven columns move to exact >= .999, none down) and none on 1204 (every column
unchanged). The previous days' channel (chan.bin) is rescaled with the carried state; zzeg2's channel also takes PM's
one-day-late dividend factors (PM_QUIRKS 30).

## What happens

On the day a stock goes ex-rights the exchange's pre_close is below the previous day's close. PM's start state (the .jz)
was written at that previous close, and it is byte-identical to the file we seed from, yet PM's terms start the day from
values on the NEW price base: every carried number that is a price, an average of prices or an average of price ranges is
multiplied by

    r = pre_close of the day's first snapshot / the close the state carries

Returns, volumes, amounts and counts are not touched. No term's own code does this (ZZXU has no load slot and never reads
pre_close), so it sits in the state loader; where exactly is the open asm question.

## Detection

The carried close is the seed key `zzxu.last` (`zzxo.last` holds the same number): on a normal day it equals the first
snapshot's pre_close for every stock (299 of 299 on 1203), on the ex-rights stock it equals pre_close / r. The engine
compares the two with a relative tolerance of 1e-6. PM's own test and tolerance are not read yet.

PM's daily CED file does NOT mark this stock on this day (its ret_adj is 1), so the ratio cannot come from there.

## Keys

Rescaled (x r), each confirmed by the columns it closes on the ex-rights stock, with no other stock moving:

| keys | closes |
| --- | --- |
| zzxu.last, .high, .low, .upper, .lower, zzxu.a.sum, zzxu.p.sum | zzxu.a, zzxu.b |
| zzpk.open, .high, .low, zzpk.p.sum | zzpk |
| zzvx.high, .low, zzvx.trEmaO / trDEmaO / trEmaD / trDEmaD .sum | zzvx.a |
| zzmh.hm | zzmh |
| zzeg.c.low | zzeg (most rows) |
| zzup.pf.sum, zzup.ps.sum | zzup |
| zzhj.c.0..15 (the reference prices) | zzhj |
| zzxo.last, zzxo.r.* | included, effect not isolated |
| zzab.r.sum, zzab2.r.sum | zzab2 (all of its ex-day cells: 601816 1203, 300999 1208, 300124 / 300832 1209; 2026-12-12) |
| zzba.p.sum AND zzba.r.sum | zzba (all its ex-day cells; 2026-12-12: each alone is worse, the two together exact) |
| (the day after an ex-date) zzeg's open channel | zzeg: min / max(seed, yesterday's exchange high / low x r) at the open, PM's double adjustment of the ex-day's own bar (lake.eg_open, CRUCIBLE_EG_OPEN, default on; 601816 1204 exact) |
| (the day after an ex-date) zzeg2's open channel | zzeg2: the previous days' channel (chan.bin) is widened (min / max) by the same eg-open bar (CRUCIBLE_EG_OPEN2=1, default since 2026-12-13; 601816 1204 zzeg2 1,726 -> 119; replacing it breaks 1201) |

Not rescaled (doing so costs rows): zzmh.r.* (the drawdown average is a ratio), zzeg.c.high, zzeg.c.rEma.sum, zzvm.c.re.sum (zzvm
worse on every ex day). No effect either way (2026-12-12 grid): zzsa / zzsa2.r, zzeb.p, zztx.r, zzui.r / .k, zzqj.r, zzvm2.c.re, zzzs.c / .h,
zzhx.uEma / dEma, the tpv sums, zzbd.pEmaS / T (logw). The day after an ex-date: zzeg's open channel, see CRUCIBLE_EG_OPEN.
No effect either way: zzeg.c.span. zzxu.p.sum must go together with zzxu.a.sum: alone it costs zzxu.a about 200 rows.
Not involved: zzvm / zzqj volume and amount sums.

Open on the ex-rights stock: zzeg (1,772 rows with a residue of 1e-6 that heals by 11:03), zzab2, zzba. zzeg2 is closed by
the channel rules above.

The ratio must be the double pre_close / carried close: a 9-digit decimal of it costs rows in zzpk and zzhj.

## Probes

- `CRUCIBLE_EXR_KEYS="<pat>|<pat>"` adds key patterns to the list (exact name, or a prefix ending in `*`). A pattern may start with
  `sq:` (the key scales as r^2: variances, sums of squares), `log:` (adds log r: a log price) or `logw:` (adds wgt x log r to the
  .sum of an Ema of log price, reading the paired .wgt key); otherwise x r.
- `CRUCIBLE_SEED_SCALE="<sid>:<ratio>:<pat>|..."` rescales chosen keys of one stock by hand (ratio 0 = not carried).
- `CRUCIBLE_NOSEED=<sid,...>` starts a stock without any carried state. Refuted as PM's behaviour: ZZFB, ZZGH, ZZBA and
  ZZVM clearly use their carried state on the ex-rights stock.
