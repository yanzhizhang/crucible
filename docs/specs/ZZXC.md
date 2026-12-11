# ZZXC (cte::TermZZXC)

Engine: research/engine/cpp/families/zzie.hpp (the zzxc part of struct zzie). One term zzxc, outputs a..f.
ptdata = hstats ZZXC samplerS (previous day; fields q, n). Trade-side twin of ZZQO (which accumulates the same sums
over the book's order lists). Probe knob: CRUCIBLE_ZZXC.

## Source
Slot 3 0x128f10, slot 7 0x129d70, slot 8.

## Slot 3 (per trade; no time gate: the 09:25 auction match counts)
q = trade qty (rec+0x40), a = q * price (xmm1 / xmm0 at entry); side byte rec+0x50 (1 or 0xff; 0xff = sell per
misc::ob).
Always: [0x148] += q, [0x100] += a. Then by side (each block also counts trades with 1.0 = K 17aa40):
- side 1: [0x150] += q, [0x160] += q, [0x170] += 1, [0x180] += 1, [0x108] += a, [0x118] += a, [0x128] += (see Open),
  [0x138] += 1
- side 0xff: [0x158] += q, [0x168] += q, [0x178] += 1, [0x188] += 1, [0x110] += a, [0x120] += a, [0x130] += (see Open),
  [0x140] += 1
- other values: only the "always" sums.
The first copy of each pair ([0x150] / [0x158], [0x170] / [0x178], [0x108] / [0x110]) is per-interval (reset after each
output); the second copy runs all day.

## Slot 7 (outputs a..f)
Zero before the open (the interval is not reset then).
Dump BYTE [0x190]: out = [0x148], [0x100] only. Otherwise seek ZZXC ([0x198]) to t (the engine: the row's local
second); F1 = field DWORD [0x1a0] = q, F2 = field DWORD [0x1a4] = n. With Cb = [0x170], Cs = [0x178] (trade counts),
Qb = [0x150], Qs = [0x158] (qty), Ab = [0x108], As = [0x110] (amount), all per-interval; a zero divisor gives 0:
- a = Cb - Cs
- b = (Qb - Qs) / F1
- c = (Ab - As) / (Ab + As)
- d = (Ab - As) / (F2 * F2)
- e = (Ab - As) / F1 (engine guess; not a model column)
- f = c (engine guess; not a model column)
After each call the per-interval sums are zeroed: [0x158], [0x110], [0x170..0x178], [0x148..0x150], [0x128..0x130],
[0x100..0x108]. The interval therefore runs from output call to output call.

## Slot 8
Assumed to be the usual clock gate (not read).

## Open
1. e / f exact form: the listing shows two divisions by xmm1, then (x0 - x3) / (x0 + x3). The engine's e and f are
   guesses.
2. d: whether PM divides by n twice or by n * n (differs in the last digit; probe CRUCIBLE_ZZXC=dseq).
3. The outputs b / c / d were fixed by PM's values; the listing's mapping of quotients to out[1..3] is to be re-read.
4. The ctor's binding of DWORD [0x1a0] / [0x1a4] to q / n is not read.
5. The third accumulator pair ([0x128] / [0x130]) adds a value from xmm1 after the count update; unused by the
   outputs.
