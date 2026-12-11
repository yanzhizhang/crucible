# ZZMH (cte::TermZZMH)

Source: slot 7 f763b..f76d0; ctor key strings f8d9b / f8df5.
Engine: the Ema and output in families/zzxu_pm.hpp (seed_mh / snap_mh / mh_out); hm and the rule Ema zzmh.r (state
only) in families/zzmh.hpp, rules.hpp.
One term zzmh (one output). Config keys: hl, m, s, loadCp.

## Config / constructor
- hl (ctor default 300): the Ema's half-life.
- [+0x100] = C, a cfg double, default 1152. [+0x108] = a cfg double, default 100.
- Binding, inferred: +0x100 <- "m" (the output divisor), +0x108 <- "s" (the drawdown scale).
- loadCp keys: zzmh.r.wgt, zzmh.r.sum, zzmh.r.t, zzmh.hm.

## State
- hm = the highest snapshot price from 09:30 exchange time, with no end (the closing snapshot counts); carried in the
  .jz (zzmh.hm).
- Ema zzmh.r (weight [+0x120], sum [+0x128]), carried from yesterday's .jz (time = saved - 14220, PM_QUIRKS 12).

## Slot 5 (snapshot; session windows, clk > 0)
Ema.push(clk, (s * (hm - p) / hm)^2), p = the snapshot price. No push before 09:30.

## Slot 7 (one output)
t = trading clock; t <= 0 -> 0.
m_r = raw stored sum / wgt ([+0x128] / [+0x120]), with no decay to t (0 when wgt == 0); y = m_r / C.
out = y == 0 ? 0 : sign(y) * sqrt(|y|) (sqrtsd, or -sqrt|y| via andpd / xorpd).
Edges: wgt == 0 -> 0, NaN -> NaN.

## PM quirks kept
On an ex-rights day the carried drawdown average is not rescaled (it is a ratio; PM_QUIRKS 27).

## Open
1. The key strings at f8d9b / f8df5 are not read byte-exact, so the m / s binding stays inferred (the update's value
   measures as (s * dd)^2 against PM's state).
