# ZZOR (cte::TermZZOR)

Engine: research/engine/cpp/families/zzor.hpp. Terms zzor, zzor2; outputs a, b, c each (the model uses zzor.a and
zzor2.a). cfg key: <term>.lvlId -> DWORD [0x130] (nlvl; negative = all levels).

## Source
Slot 2 0xfe560, slot 7 0xfe6a0 (zones 0xfe86e..0xfe96b). Running stats S@0x100 (push 0x135ec0): mean [0x110],
var [0x120]. Pre-open flag BYTE [0x134].

## Slot 2 (per new order; session windows; pre-open only if BYTE [0x134])
Deletes are excluded. If the order size > 0: S.push(size).
0x135ec0: n += 1; mean += (x - mean) / n; population var = sum x^2 / n - mean^2. Running since the open, no Ema.
The pushed value is the order's size in shares.

## Slot 7 (outputs)
Zero before the open.
sd = sign(var) * sqrt(|var|); lo = mean - sd, hi = mean + sd. A negative var inverts the band.
Over the first nlvl levels of each side of the per-order queue book [0xf8] (orders o, x = o[+0x8] = remaining shares),
count +1.0 per order by zone and side: x < lo -> below (strict); x > hi -> above; otherwise inside.
With var NaN (no order yet, 0 / 0) every order counts as inside (x86 unordered compares: "x < lo" false, "x <= hi" true).
Sides: book+0x10 and book+0x28 (empty-level sentinels: bid levels at price 1e-6, ask levels at 1e6, as ZZAL / ZZYJ).
Each output = (bids - asks) / (bids + asks), 0 when the sum is 0:
- a = out[0] = above hi;
- b = out[1] = inside;
- c = out[2] = below lo.

## Open
1. The sign is fixed by the grade, not read: which instruction gives it (which of book+0x10 / +0x28 is the bid side
   here, or the order of the subtraction).
2. The offset of the order-size field in slot 2 (the field was first read as rec+0x38).
3. That deletes do not reach slot 2 (dispatcher: deletes go to slot 4) is not confirmed against a capture.
