# ZZOR (cte::TermZZOR): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 2 0xfe560 78 rows, slot 7 0xfe6a0 rows 1-120 of 273, compact).
Status: **partial**. Terms zzor, zzor2; the model uses zzor.a and zzor2.a.

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x134])
If the order price rec+0x38 > 0: S@0x100.push(rec+0x38) (0x135ec0 running stats since the open: mean [0x110],
var [0x120]). No EMA (contrast ZZYJ / ZZXT, which smooth mean / sd with an Ema).

## Slot 7 (outputs)
Zero before the open. Band: lo = mean - sd, hi = mean + sd with sd = sqrt(var) (var <= 0 or NaN → special paths).
nlvl = DWORD [0x130] (negative = all). Over the first nlvl levels of each side of the per-order queue book [0xf8]
(sides at +0x10 / +0x28; orders o, price o[+0x8]), count orders with price in each zone, per side (+1.0 per order):
below lo / inside / above hi (xmm3 / xmm8 / xmm10 for side A, the same for side B).
Outputs (rows 150-173), each (B - A) / (A + B) with A = side +0x10 count, B = side +0x28 count:
- a = out[0] = zone 1 (xmm7 = A, xmm8 = B), b = out[1] = zone 2 (xmm6 / xmm10), c = out[2] = zone 3 (xmm2 / xmm3).
Zones by order price: below lo / inside [lo, hi] / above hi (counting order follows the comparisons at rows 122-128:
first zone = price < lo). Rows 181-237: the sd fallback when var is negative or NaN (signed sqrt, libm sqrt 1b6d0).

## Open
1. Confirm the zone order (a = below lo) against rows 122-137; side A = +0x10 meaning (bids per 868c0).
2. Side convention of +0x10 vs +0x28.
