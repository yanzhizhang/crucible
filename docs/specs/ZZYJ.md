# ZZYJ (cte::TermZZYJ): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-29 (slot 2, slot 7, ctor 0x137740, 135ec0, misc::hob 0x868c0). Status: decoded; open:
the clock of the order timestamp o+0x10.

## Config
Terms zzyj, zzyj2..zzyj5: hl (int), lvlId (int; < 0 = all levels), ptdata = hstats ZZUG samplerS (previous day, one row per
stock, V = ab, cd, s, m, a, c, b, d). Values stay in the private constants file.

## Per order (slot 2)
Session windows (local) and trading clock > 0 (pre-open updates are off: [0x1b0] never set). For order price p = rec+0x38 > 0:
running stats S.push(p) (min, max, mean by mean += (p - mean) / n, population var = Σp²/n - mean²). If hl > 0:
Ema_hl(clk, mean) -> m1 and Ema_hl(clk, ssqrt(var)) -> m2 (ssqrt = sign-preserving sqrt). With hl <= 0, m1 / m2 = the raw ones.

## Outputs (slot 7), clk <= 0: all 0
Band: with a ZZUG table loaded: if the stock is in it ([table+0xa0] = its row >= 0) hi = ZZUG.m, lo = ZZUG.s, else slot 7
returns WITHOUT writing (outputs keep their previous values, 0 from init). Only with no table: hi = m1 + m2, lo = m1 - m2
(m2 = 0 if its Ema has no weight; outputs unchanged when both are 0).
Per side (asks = side 0, bids = side 1) over the first lvlId levels of the per-level ORDER-QUEUE book (misc::hob), every resting
order o contributes age = t - o.time: ALL += age; ABOVE (o.price > hi) / IN (lo <= price <= hi) / BELOW (price < lo) += age.
a = imb(ALL), b = imb(BELOW), c = imb(IN), d = imb(ABOVE), imb(X) = (X_ask - X_bid) / (X_ask + X_bid), 0 when both are 0.
Engine needs an order-level book with each resting order's arrival time.

## Grade F samples (2026-12-03, facts)
zzyj2.a: PM = -engine at near-equal magnitude (0.9541 vs -0.9542, -0.5870 vs 0.5871, 0.7483 vs -0.7492) with the engine's
imb(ask, bid) -> the imbalances are (bid - ask) / (bid + ask). Engine flipped. At src_epoch 09:30:00.000 PM writes 0 while the
engine (gate on its local trading clock > 0) is nonzero: PM's slot-7 clock is <= 0 at that instant -- consistent with the exchange
time through 0x132aa0, but slot 7's time argument is UNREAD; not changed. Small magnitude gaps (0.96737 vs 0.96864) remain: age clock.

## Age clock, graded (1202, 2026-12-03, CRUCIBLE_ZZYJ_AGE probe; exact share zzyj2.a / zzyj4.a / zzyj5.a)
| now / order time | exact |
| --- | --- |
| exchange / exchange (xx) | .003 / .003 / .003 |
| local / exchange (lx) | .003 / .003 / .003 |
| exchange / local (xl) | .003 / .003 / .003 |
| **local / local (ll)** | **.573 / .669 / .573**, median abs 0 |
So age = (trading clock of slot 7's local time) - (trading clock of the order's local receive time rec+0x18); engine default ll.
Band columns (.b / .c / .d) unchanged by the clock (.001 - .07): the ZZUG band (m / s orientation, bucketing) is still open.

2026-12-03 (later): default age mode "ww" = local wall clock (lunch included), from the ZZAG grade J samples (same order-time
field o+0x10; PM afternoon ages include the 5400 s lunch). "ll" stays as a probe (CRUCIBLE_ZZYJ_AGE=ll).
