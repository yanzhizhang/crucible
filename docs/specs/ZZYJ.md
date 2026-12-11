# ZZYJ (cte::TermZZYJ)

Engine: research/engine/cpp/families/zzyj.hpp (shared with ZZLK). Terms zzyj, zzyj2..zzyj5; outputs a..d each:
age sums of the resting orders of the first book levels, bucketed by order size.
cfg keys: hl (int), lvlId (int; < 0 = all levels), ptdata = hstats ZZUG samplerSS (previous day, one row per stock,
V = ab, cd, s, m, a, c, b, d). Probe knob: CRUCIBLE_ZZYJ (prior, lunch).

## Source
Slot 2, slot 7, ctor 0x137740, running stats 0x135ec0, misc::hob 0x868c0.

## Slot 2 (per new order)
Session windows (local) and trading clock > 0 (pre-open updates are off: [0x1b0] never set). Deletes excluded.
For order SIZE x > 0: running stats S.push(x) (0x135ec0: min, max, mean, population var = sum x^2 / n - mean^2).
If hl > 0: Ema_hl(clk, mean) -> m1 and Ema_hl(clk, ssqrt(var)) -> m2 (ssqrt = sign-preserving sqrt).

## Slot 7 (outputs); clk <= 0: all 0
Band (on the order's remaining shares; ZZUG is an order-size table, its m / s are sizes, not prices):
- terms with hl > 0: the live band hi = m1 + m2, lo = m1 - m2 (slot 2's Emas);
- terms with hl = 0: ZZUG, hi = m, lo = s.
A stock missing from the table: slot 7 returns without writing, outputs keep 0.
Per side over the first lvlId levels of the per-level order-queue book (misc::hob), every resting order o contributes
age = now - o.time: ALL += age; ABOVE (rem > hi) / BELOW (rem < lo) / IN (otherwise) += age, with rem = the order's
remaining shares (o+0x08).
a = imb(ALL), b = imb(BELOW), c = imb(IN), d = imb(ABOVE), with imb(X) = (X_bid - X_ask) / (X_bid + X_ask), 0 when
both are 0.
Age clock: local wall clock (lunch included) for both now and the order time field o+0x10 (the order's local receive
time rec+0x18); afternoon ages include the 5400 s lunch.

## Open
1. Which instruction selects the live band for hl > 0 terms; the listing had the table first for every term. Before
   its first order an hl > 0 term uses ZZUG in the engine (unverified).
2. Slot 7's time argument: at src_epoch 09:30:00.000 PM writes 0 while a local-clock gate gives nonzero, consistent
   with exchange time through 0x132aa0, but not read.
3. The 11:30 row. Probes: "prior" (the size statistics start from one pseudo-observation of ZZUG 'ab', as ZZXT's do;
   this class's ctor reads 'ab' too) and "lunch" (no order stamped after 11:30:00 local in the morning).
4. The band columns are not exact on every row.
