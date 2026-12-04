# ZZOR (cte::TermZZOR)

Status: complete. Terms zzor, zzor2; the model uses zzor.a and zzor2.a.

Source: slot 2 0xfe560, slot 7 0xfe6a0 (zones 0xfe86e..0xfe96b).

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x134])
If the order price rec+0x38 > 0: S@0x100.push(rec+0x38) (0x135ec0, running stats since the open: mean [0x110],
var [0x120]). No EMA (unlike ZZYJ / ZZXT, which smooth mean / sd with an Ema).

## Slot 7 (outputs)
Zero before the open. Band: lo = mean - sd, hi = mean + sd, sd = sqrt(var) (var <= 0 or NaN -> special paths).
nlvl = DWORD [0x130] (negative = all). Over the first nlvl levels of each side of the per-order queue book [0xf8]
(orders o, price p = o[+0x8]), count orders per zone and side (+1.0 per order):
p < lo -> below (strict); lo <= p <= hi -> inside; p > hi -> above.
Side A = book+0x10 = BIDS, side B = book+0x28 = ASKS (empty-level sentinels: bid levels at price 1e-6, ask levels at
1e6, as ZZAL / ZZYJ).
Outputs, each (B - A) / (A + B) = (asks - bids) / (asks + bids):
- a = out[0] = above hi;
- b = out[1] = inside;
- c = out[2] = below lo.
Model columns zzor.a / zzor2.a = ask-minus-bid imbalance of resting orders priced above mean + sd of today's order
prices.

## Open
None.
