# ZZQO (cte::TermZZQO): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 2 0x108ef0 unfiltered 1-156, lambda invoker 0x10f2b0 rows 1-67, slot 7
0x109170 unfiltered 1-80). Status: **spec** for the update and outputs; slot 8 (143 rows) not paged (Open 1).

## Config
One term zzqo (dossier keys; ptdata = hstats ZZQO samplerS, previous day). Own slots 2 (record hook, 158 rows),
7 (outputs, 84), 8 (143).

## Slot 2 (per record, inside the session windows; trading clock 132aa0)
Gate: the book ([this+0xf8] → +0x48 → impl) must be two-sided (both maps of misc::ob non-empty, and best bid < best ask).
Side flag s = (BYTE rec+0x41 == 0xff). List L = impl+0xf0 object: +0x90 vector when s, +0x48 vector otherwise (per-side
lists of 8-byte entry pointers kept by the book; read as the levels/orders touched by this record). For each entry e
(qty q = e[+8], price p = e[+0x10]) the lambda 0x10f2b0 adds, and always returns true:
- always: [0x148] += q
- s (0xff side): [0x158] += q, [0x168] += q, [0x178] += 1, [0x188] += 1, [0x100] += q·p, [0x110] += q·p, [0x120] += q·p,
  [0x130] += 1, [0x140] += 1
- other side: [0x150] += q, [0x160] += q, [0x170] += 1, [0x180] += 1, [0x100] += q·p, [0x108] += q·p, [0x118] += q·p,
  [0x128] += 1, [0x138] += 1
(1.0 = K 17aa40.) Pairs like [0x150]/[0x160] are a per-interval copy and a running copy; slot 7 resets the per-interval set.

## Slot 7 (outputs a..f)
dump flag BYTE [0x190]: out[0] = [0x148] only. Otherwise seek ZZQO ([0x198]) to t and read f = field DWORD [0x1a0].
With Co = [0x170], Cf = [0x178] (counts), Qo = [0x150], Qf = [0x158] (qty), No = [0x108], Nf = [0x110] (notional):
- a = Co - Cf
- b = (Co - Cf) / (Co + Cf)  (0 when the sum is 0)
- c = [0x180] - [0x188]  (the second count copy)
- d = (Qo - Qf) / f  (0 when f = 0)
- e = No - Nf
- f = (No - Nf) / (No + Nf)  (0 when the sum is 0)
After every output call the per-interval accumulators are zeroed: [0x158], [0x110], [0x170..0x178], [0x148..0x150],
[0x128..0x130], [0x100..0x108].

## Open
1. Slot 8 (143 rows): not paged; likely the clock gate plus the reset of the running copies.
2. Field name bound to DWORD [0x1a0] (ctor), and what the book's impl+0xf0 lists hold (orders vs fills).
3. Side meaning: 0xff = sell (per ZZWA / misc::ob), so "f" = sell side, "o" = buy side.
