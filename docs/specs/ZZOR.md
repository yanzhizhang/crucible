# ZZOR (cte::TermZZOR): engine spec decoded from the runtime (partial)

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
Outputs follow the ZZXT / ZZAG imbalance pattern; a = (A - B) / (A + B) of the first zone counted (rows 121-273 hold the
stores).

## Open
1. Rows 121-273: exact zone → output letter mapping (a is the only model column).
2. Side convention of +0x10 vs +0x28.
