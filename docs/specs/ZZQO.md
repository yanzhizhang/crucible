# ZZQO (cte::TermZZQO)

Status: solved to .996-1.000 pearson (1204: a / c / d 1.0000, e .9999, b / f .996; exact .988-.997). Model columns:
zzqo.a..f. Engine: families/zzyg.hpp (struct zzqo), list feed hob::aff.

Source: slot 2 0x108ef0 (lambda invoker 0x10f2b0), slot 7 0x109170..0x1092fe, slot 8 0x109320; book code
0x890a0..0x89170 / 0x89430..0x894b5.

## Config
One term zzqo (dossier keys). ptdata = hstats ZZQO samplerS, previous day; only output d uses it (field [0x1a0],
V = 'q', 48 bins). zzqo.e is runtime-only (order book).

## Book lists
obj = [impl+0xf0]. Per affected order the book appends the order object pointer (from 0x84a50) to obj+0x48 when
BYTE [obj+0x28] == 0, else to obj+0x90 (push_back: end +0x50 / +0x98, cap +0x58 / +0xa0).
The lists are fed by the rest path only: an order record contributes its remainder that comes to rest after the cross
(qty after matching, its own price, its own side); a fully matched order contributes nothing, and the resting orders its
cross consumes are not listed. Graded alternatives, all at or below this: the full order size (.91-.97), also listing
the consumed resting orders (.81-.94).

## Slot 2 (per record, inside the session windows; trading clock 0x132aa0)
No book-state gate: every order record inside the session windows is counted (a two-sided-uncrossed-book gate grades
e .915).
Side flag s = (BYTE rec+0x41 == 0xff). List L = obj+0x90 when s, obj+0x48 otherwise. For each entry e (qty q = e[+8],
price p = e[+0x10]) the lambda 0x10f2b0 adds (and always returns true):
- always: [0x148] += q
- s (0xff side): [0x158] += q, [0x168] += q, [0x178] += 1, [0x188] += 1, [0x100] += q*p, [0x110] += q*p,
  [0x120] += q*p, [0x130] += 1, [0x140] += 1
- other side: [0x150] += q, [0x160] += q, [0x170] += 1, [0x180] += 1, [0x100] += q*p, [0x108] += q*p,
  [0x118] += q*p, [0x128] += 1, [0x138] += 1
(1.0 = K 17aa40.) Side meaning: 0xff = sell (per ZZWA / misc::ob), so "f" = sell side, "o" = buy side.

## Slot 7 (outputs a..f)
DWORD [0x1a4] += 1 on every call.
- Dump flag BYTE [0x190] != 0: out[0] = [0x148], then the zeroing block 0x109199..0x1091c8.
- Otherwise seek table [0x198] (0x136170) and read f = field DWORD [0x1a0] via 0x1362c0. With Co = [0x170],
  Cf = [0x178] (counts), Qo = [0x150], Qf = [0x158] (qty), No = [0x108], Nf = [0x110] (notional):
  - a = Co - Cf
  - b = (Co - Cf) / (Co + Cf) (0 when the sum is 0)
  - c = [0x180] - [0x188]
  - d = (Qo - Qf) / f (0 when f = 0)
  - e = No - Nf
  - out+0x28 = (No - Nf) / (No + Nf) (0 when the sum is 0)
  then jmp 0x109199, the same zeroing block.
Zeroing block: [0x158] = [0x110] = 0, [0x170..0x178], [0x148..0x150], [0x128..0x130], [0x100..0x108] = 0.
So the interval set is reset after every output (both paths). [0x118], [0x120], [0x138], [0x140], [0x160], [0x168],
[0x180], [0x188] are never reset (running day totals).
zzqo.e = sum q*p (non-0xff-side records) - sum q*p (0xff side) since the previous output call.

## Slot 8
0x109320: fmod time test, DWORD [0x1a8] += 1; zeroes the same interval set.

## Open
1. Which event drives slot 8.
2. The last ~1 % (exact .988-.997): parked.
3. Ctor binding of DWORD [0x1a0] (only d uses it).
