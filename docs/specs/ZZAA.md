# ZZAA (cte::TermZZAA): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 4 0xc27a0 78 rows, slot 7 0xc2970 16 rows, slot 8 0xc3180 81 rows).
Status: **spec**; open points at the end. One term; the model uses zzaa.a and zzaa.b.

## Slot 4 (per cancel record)
The cancelled order is looked up in the book's order map (book [0xf8] → impl+0xf0 → +0x30 node: resting qty at node+0x8).
Cancelled qty q = min(rec+0x48, resting qty) when rec+0x48 > 0, else the resting qty. Resting time
age = rec+0x20 - node+0x18 (cancel time minus order time). side = BYTE rec+0x50.
Always: [0x100] += q, [0x148] += age.
- side 0xff: [0x110], [0x120] += q; [0x130], [0x140] += 1; [0x158], [0x168] += age; [0x178], [0x188] += age · ? (pairs)
- other:     [0x108], [0x118] += q; [0x128], [0x138] += 1; [0x150], [0x160] += age; [0x170], [0x180] += …
(1.0 = K b81ea / b8148. First copy of each pair is per interval, second is all day.)

## Slot 7 / slot 8 (outputs a, b)
a = [0x160] - [0x168]  (resting-time sum of cancelled orders, side other minus side 0xff)
b = [0x138] - [0x140]  (cancel count, side other minus side 0xff)
After each output: the per-interval sums are zeroed ([0x110], [0x158], [0x128..], [0x100..], [0x170..], [0x148..]).
Slot 8 is the clock gate: zero before the open; otherwise it calls slot 7 (DWORD [0x194] counts calls).

## Open
1. Which pair is per-interval vs cumulative (a and b read [0x160]/[0x168] and [0x138]/[0x140]: the second copies, so the
   outputs are likely all-day cumulative differences); confirm with the reset list.
2. Side mapping (0xff = sell per misc::ob): a, b = buy minus sell.
