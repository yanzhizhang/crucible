# ZZQO (cte::TermZZQO)

Engine: research/engine/cpp/families/zzyg.hpp (the zzqo part of struct zzyg), fed from the book's list hob::aff.
One term zzqo, outputs a..f (all six are model columns).
ptdata = hstats ZZQO samplerS, previous day; only output d uses it (field [0x1a0], V = 'q', 48 bins).

## Source
Slot 2 0x108ef0 (lambda invoker 0x10f2b0), slot 7 0x109170..0x1092fe, slot 8 0x109320; book code
0x890a0..0x89170 / 0x89430..0x894b5.

## Book lists
obj = [impl+0xf0]. Per affected order the book appends the order object pointer (from 0x84a50) to obj+0x48 when
BYTE [obj+0x28] == 0, else to obj+0x90 (push_back: end +0x50 / +0x98, cap +0x58 / +0xa0).
The lists are fed by the rest path only: an order record contributes its remainder that comes to rest after the cross
(qty after matching, its own price, its own side); a fully matched order contributes nothing, and the resting orders its
cross consumes are not listed.

## Slot 2 (per new order record; trading clock 0x132aa0 > 0)
No book-state gate. Deletes are excluded.
Side flag s = (BYTE rec+0x41 == 0xff). List L = obj+0x90 when s, obj+0x48 otherwise. For each entry e (qty q = e[+8],
price p = e[+0x10]) the lambda 0x10f2b0 adds (and always returns true):
- always: [0x148] += q
- s (0xff side): [0x158] += q, [0x168] += q, [0x178] += 1, [0x188] += 1, [0x100] += q*p, [0x110] += q*p,
  [0x120] += q*p, [0x130] += 1, [0x140] += 1
- other side: [0x150] += q, [0x160] += q, [0x170] += 1, [0x180] += 1, [0x100] += q*p, [0x108] += q*p,
  [0x118] += q*p, [0x128] += 1, [0x138] += 1
(1.0 = K 17aa40.) Side meaning: 0xff = sell (per ZZWA / misc::ob), so "f" = sell side, "o" = buy side.

## Slot 7 (outputs a..f)
Zero before the open. DWORD [0x1a4] += 1 on every call.
- Dump flag BYTE [0x190] != 0: out[0] = [0x148], then the zeroing block 0x109199..0x1091c8.
- Otherwise seek table [0x198] (0x136170; the engine seeks on the local time) and read f = field DWORD [0x1a0] via
  0x1362c0. With Co = [0x170], Cf = [0x178] (counts), Qo = [0x150], Qf = [0x158] (qty), No = [0x108], Nf = [0x110]
  (notional):
  - a = Co - Cf
  - b = (Co - Cf) / (Co + Cf) (0 when the sum is 0)
  - c = [0x180] - [0x188] (day counts)
  - d = (Qo - Qf) / f (0 when f = 0)
  - e = No - Nf
  - f = out+0x28 = (No - Nf) / (No + Nf) (0 when the sum is 0)
  then jmp 0x109199, the same zeroing block.
Zeroing block: [0x158] = [0x110] = 0, [0x170..0x178], [0x148..0x150], [0x128..0x130], [0x100..0x108] = 0.
So the interval set is reset after every output (both paths). [0x118], [0x120], [0x138], [0x140], [0x160], [0x168],
[0x180], [0x188] are never reset (running day totals).

## Dump mode (cfg dump = true)
Probed 2026-12-11 (1204, all six zzqo.a..f swapped to zzqo.q in a featFile copy, model inputs captured): the term
registers `zzqo.q` and feeds out[0] = [0x148] to the model; no file receives it. [0x148] is the rested qty of both
sides since the previous output, so the column is a share count: all integers, 93 % multiples of 100, p50 9300 at the
alpha rows. Against the next day's samplerS `q` (sod 1207, 48 5-minute bins) it ranks alike (spearman
.60 overall, .45-.76 per bin) at 1/250 .. 1/70 of the table's size, steady through the day. So samplerS `q` is a
QUANTITY (most likely the 5-minute bin total of [0x148], then the over-days step), not a quantile. Engine probe:
CRUCIBLE_ZZQO_DUMP=1.
Engine check (1204): with the probe, zzqo.a equals PM's captured dump value on 14017 / 14017 rows (max |d| 0). With a row
on every snapshot, the per-(stock, 5-minute bin) total of it ranks with sod 1207 q at spearman .83 overall (.87-.95 per
bin), with the median ratio total / table .5-1.8 by bin. So the bin total is the daily value. Exception: the 09:30 bin
is x9.6 under start labels. The table's bins are END-labelled: 09:30 .. 11:30 plus 13:05 .. 14:55, so its 09:30 cell is
the call period [09:25, 09:30) (SZ ~0) and there is no 13:00 cell. Pairing our [t, t+5 min) with label t+5 min raises the
whole-day spearman to .85. Slot 8 (0x109320) is a session-boundary test, not a periodic reset: fmod(epoch, 86400)
against 12600 / 18000 (11:30 / 13:00 CST, UTC seconds) with a 5400 (09:30) offset.

## Slot 8
0x109320: fmod time test, DWORD [0x1a8] += 1; zeroes the same interval set.

## Open
1. Slot 8 resets at the session boundaries (09:30 / 11:30 / 13:00); the engine has no slot 8 reset.
2. The outputs are not exact on every row (b and f the least); cause not found.
3. Ctor binding of DWORD [0x1a0] (only d uses it).
4. Slot 2's own session-window test: the engine gates on the trading clock > 0 only.
