# ZZXC (cte::TermZZXC): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 3 0x128f10 rows 13-73, slot 7 0x129d70 rows 3-77). Status: **spec**; slot 8
(57 rows) assumed to be the usual clock gate. One term; ptdata = hstats ZZXC samplerS (previous day).

## Slot 3 (per trade)
q = trade qty, a = q · price (xmm1 / xmm0 at entry); side byte rec+0x50 (1 or 0xff; 0xff = sell per misc::ob).
Always: [0x148] += q, [0x100] += a. Then by side (each block also counts trades with 1.0 = K 17aa40):
- side 1:    [0x150] += q, [0x160] += q, [0x170] += 1, [0x180] += 1, [0x108] += a, [0x118] += a, [0x128] += q·1 (see Open), [0x138] += 1
- side 0xff: [0x158] += q, [0x168] += q, [0x178] += 1, [0x188] += 1, [0x110] += a, [0x120] += a, [0x130] += …, [0x140] += 1
- other values: only the "always" sums.
The first copy of each pair ([0x150]/[0x158], [0x170]/[0x178], [0x108]/[0x110]) is per-interval (reset after each output);
the second copy runs all day.

## Slot 7 (outputs a..f)
dump BYTE [0x190]: out = [0x148], [0x100] only. Otherwise seek ZZXC ([0x198]) to t; F1 = field DWORD [0x1a0],
F2 = field DWORD [0x1a4]. With Cb = [0x170], Cs = [0x178] (trade counts), Qb = [0x150], Qs = [0x158] (qty),
Ab = [0x108], As = [0x110] (amount), all per-interval:
- a = Cb - Cs
- b = (Cb - Cs) / (Cb + Cs) (0 when the sum is 0)
- c = (Qb - Qs) / F1
- d = (Qb - Qs) / F2
- e = Ab / F? - As / F? … (rows 56-71: (Ab / F1) - (As / F1) and their sum ratio) → e = (Ab - As) / F1, f = (Ab - As) / (Ab + As)
After each call the per-interval sums are zeroed: [0x158], [0x110], [0x170..0x178], [0x148..0x150], [0x128..0x130], [0x100..0x108].

## Open
1. e / f exact form (rows 56-77 show two divisions by xmm1 then (x0 - x3) / (x0 + x3)): confirm whether the divisor is F1 or F2.
2. ZZXC field names bound to DWORD [0x1a0] / [0x1a4] (ctor).
3. The third accumulator pair ([0x128] / [0x130]) adds a value from xmm1 after the count update; unused by the outputs.
Structure is the trade-side twin of ZZQO (which accumulates the same sums over the book's order lists).
