# ZZOR (cte::TermZZOR)

Status: matched (1204: zzor.a .881 / pearson .9998, zzor2.a .928 / .9965). Terms zzor, zzor2; the model uses zzor.a and zzor2.a.

Source: slot 2 0xfe560, slot 7 0xfe6a0 (zones 0xfe86e..0xfe96b).

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x134])
If the order size > 0: S@0x100.push(size) (0x135ec0, running stats since the open: mean [0x110], var [0x120]). The
pushed field is the order's size in shares, not its price (the field was read as rec+0x38 = price; the match says size). No EMA (unlike ZZYJ / ZZXT, which smooth mean / sd with an Ema).

## Slot 7 (outputs)
Zero before the open. Band: lo = mean - sd, hi = mean + sd, sd = sqrt(var) (var <= 0 or NaN -> special paths).
nlvl = DWORD [0x130] (negative = all). Over the first nlvl levels of each side of the per-order queue book [0xf8]
(orders o, x = o[+0x8] = remaining shares), count orders per zone and side (+1.0 per order):
x < lo -> below (strict); lo <= x <= hi -> inside; x > hi -> above.
Side A = book+0x10 = BIDS, side B = book+0x28 = ASKS (empty-level sentinels: bid levels at price 1e-6, ask levels at
1e6, as ZZAL / ZZYJ).
Outputs, each (bids - asks) / (bids + asks) on the engine's sides (the asks - bids reading gives pearson -.9998 against
PM: either side A is the asks or the subtraction is the other way round; to re-read):
- a = out[0] = above hi;
- b = out[1] = inside;
- c = out[2] = below lo.
Model columns zzor.a / zzor2.a = bid-minus-ask imbalance of resting orders larger than mean + sd of today's order sizes.
Evidence, 1204 grade (exact / pearson, zzor.a, zzor2.a): price axis .000 / -.19, .052 / -.31; remaining shares with
asks - bids .002 / -.9998, .053 / -.9965; remaining shares with bids - asks .881 / .9998, .928 / .9965; original qty
.247 / .9993, .396 / .9726.

## Open
1. Which instruction gives the sign (side order or subtraction), and the order-size field offset in slot 2.
2. The rest of the mismatch at pearson .9998: book (misc::ob) or rule, by the SH / SZ split.
