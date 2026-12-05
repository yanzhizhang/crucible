# ZZYJ (cte::TermZZYJ)

Status: decoded; band columns matched on zzyj3-5 (size axis), zzyj / zzyj2 .c and .d open. Graded age clocks (1202, exact share zzyj2.a / zzyj4.a / zzyj5.a): local / local
.573 / .669 / .573 (median abs 0); exchange / exchange, local / exchange, exchange / local .003 each.
Engine: age clock "ww" (now and the order time both on the local wall clock).

Source: slot 2, slot 7, ctor 0x137740, running stats 0x135ec0, misc::hob 0x868c0.

## Config
Terms zzyj, zzyj2..zzyj5: hl (int), lvlId (int; < 0 = all levels), ptdata = hstats ZZUG samplerS (previous day, one
row per stock, V = ab, cd, s, m, a, c, b, d). Values stay in the private constants file.

## Per order (slot 2)
Session windows (local) and trading clock > 0 (pre-open updates are off: [0x1b0] never set). For order price
p = rec+0x38 > 0: running stats S.push(p) (min, max, mean by mean += (p - mean) / n, population
var = sum p^2 / n - mean^2). If hl > 0: Ema_hl(clk, mean) -> m1 and Ema_hl(clk, ssqrt(var)) -> m2 (ssqrt =
sign-preserving sqrt). With hl <= 0, m1 / m2 = the raw ones.

## Outputs (slot 7); clk <= 0: all 0
Band: with a ZZUG table loaded, if the stock is in it ([table+0xa0] = its row >= 0): hi = ZZUG.m, lo = ZZUG.s; else
slot 7 returns without writing (outputs keep their previous values, 0 from init). Only with no table: hi = m1 + m2,
lo = m1 - m2 (m2 = 0 if its Ema has no weight; outputs unchanged when both are 0).
Per side (asks = side 0, bids = side 1) over the first lvlId levels of the per-level order-queue book (misc::hob), every
resting order o contributes age = now - o.time: ALL += age; ABOVE (o.rem > hi) / IN (lo <= rem <= hi) / BELOW
(rem < lo) += age, with rem = the order's remaining shares (o+0x08): ZZUG is the order-size table, its m / s are sizes
(m / mean resting remaining ~1.6), not prices.
Evidence, 1204 grade (exact / pearson, .c): by price the band holds no order (zzyj.c 0 on 93 % of stocks); by remaining
shares with rem < s / s <= rem <= m / rem > m: zzyj3.c .819 / 1.0000, zzyj4.c .926 / .997, zzyj5.c .903 / .999;
rem <= s below .26-.45 on zzyj3-5; rem >= m above .52-.73; (m - s, m + s) or a single cut at m pearson <= .89.
a = imb(ALL), b = imb(BELOW), c = imb(IN), d = imb(ABOVE), with imb(X) = (X_bid - X_ask) / (X_bid + X_ask), 0 when
both are 0.
Age clock: local wall clock (lunch included) for both now and the order time field o+0x10 (the order's local receive
time rec+0x18); PM afternoon ages include the 5400 s lunch.
The engine needs an order-level book with each resting order's arrival time.

## Open
1. zzyj.c / zzyj2.c (.018 / .007 exact at pearson .95 / .97) and zzyj.d (.11 / .75) with the size buckets: the terms with
   a limited lvlId; the level count +-1 makes them worse. Slot 2's running stats probably also take the order size
   (they only matter for stocks missing from ZZUG).
2. Slot 7's time argument: at src_epoch 09:30:00.000 PM writes 0 while a local-clock gate gives nonzero, consistent
   with exchange time through 0x132aa0, but not read.
