# ZZMH (cte::TermZZMH)

Status: complete. The key -> member binding is inferred (see Open). Engine check: the column is finite on all marks
and matches the formula on raw state.

Source: slot 7 f763b..f76d0; ctor key strings f8d9b / f8df5. cfg keys: hl, m, s (values on 97).

## Config / constructor
- hl (cfg; ctor default 300). The state average zzmh.r uses it.
- [+0x100] = C, a cfg double, default 1152. [+0x108] = a cfg double, default 100.
- Binding, inferred: +0x100 <- "m", +0x108 <- "s". Evidence: the update's value measures as (s * dd)^2 against PM.
- loadCp keys: r.wgt, r.sum, r.t, hm.
- Private constants: zzmh.hl, zzmh.m, zzmh.s, zzmh.loadCp. The engine reads m (output divisor) and s (drawdown scale,
  2 when absent); hl stays the rule table's 10.

## State
- hm = highest snapshot price from 09:30 exchange time, with no end (the closing snapshot counts).
- zzmh.r = the shared average (hl 10) of (s * (hm - p) / hm)^2 on every snapshot.

## Output (slot 7), 1 value: model column "zzmh"
t = trading clock; t <= 0 -> 0.
m_r = raw stored sum / wgt ([+0x128] / [+0x120]), with no decay to t (0 when wgt == 0); y = m_r / C.
zzmh = y == 0 ? 0 : sign(y) * sqrt(|y|) (sqrtsd, or -sqrt|y| via andpd / xorpd). With m = 3 and s = 2:
sqrt(mean((2 dd)^2) / 3).
Edges: wgt == 0 -> 0, NaN -> NaN, t <= 0 -> 0. A checker must use the raw state; a value decayed to the mark time agrees
only to 1 ulp.

## Open
1. The key strings at f8d9b / f8df5 are not read byte-exact, so the m / s binding stays inferred.
