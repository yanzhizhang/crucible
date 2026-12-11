# ZZAA (cte::TermZZAA)

Source: slot 4 0xc27a0, slot 7 0xc2970, slot 8 0xc3180. One term; the model uses zzaa.a and zzaa.b.
Engine: the cancel statistics in hob.hpp / hob_flat.hpp (cx_qty / cx_cnt / cx_age), the outputs in families/zzag.hpp.

## Slot 4 (per cancel record)
The cancelled order is looked up in the book's order map (book [0xf8] -> impl+0xf0 -> +0x30 node; resting qty at node+0x8).
Cancelled qty q = min(rec+0x48, resting qty) when rec+0x48 > 0, else the resting qty.
Resting time age = rec+0x20 - node+0x18 (cancel time minus order time). side = BYTE rec+0x50.
A cancel whose order is not in the book adds nothing.
Always: [0x100] += q, [0x148] += age.
- side 0xff: [0x110], [0x120] += q; [0x130], [0x140] += 1; [0x158], [0x168] += age; [0x178], [0x188] (pairs)
- other: [0x108], [0x118] += q; [0x128], [0x138] += 1; [0x150], [0x160] += age; [0x170], [0x180] (pairs)
(1.0 = K b81ea / b8148. In each pair the first copy is per interval, the second is all day.)

## Slot 7 / slot 8 (outputs a, b)
- a = [0x160] - [0x168]: all-day resting-time sum of cancelled orders, buy minus sell.
- b = [0x138] - [0x140]: all-day cancel count, buy minus sell.
After each output the per-interval sums are zeroed ([0x110], [0x158], [0x128..], [0x100..], [0x170..], [0x148..]).
Slot 8 is the clock gate: zero before the open; otherwise it calls slot 7 (DWORD [0x194] counts calls).

## Engine
Per side all-day sums of q, count and age (cancel exchange second - the order's exchange second), an SH delete counted as
a cancel. a = age[buy] - age[sell], b = count[buy] - count[sell]; 0 while the clock is <= 0.

## Open
1. The engine's reading (all-day copies, "other" side = buy, 0xff = sell) is marked guessed in the code: confirm which
   copy of each pair is per interval against the reset list.
2. What is added to [0x170..0x188] is not read.
