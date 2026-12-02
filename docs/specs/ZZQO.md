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

## Formula-first block (97 store survey 2026-12-03)
Model column: zzqo.e only. OUTPUT: zzqo.e = No - Nf = [0x108] - [0x110] (sum of q*p over the book-list entries touched by
records of the non-0xff side minus the 0xff side, slot 2 lambda 0x10f2b0).
RESETS: slot 7 (rows 18-24) and slot 8 (rows 87-92) zero the interval set [0x100], [0x108], [0x110], [0x128], [0x130],
[0x148], [0x150], [0x158], [0x170], [0x178]; [0x118], [0x120], [0x138], [0x140], [0x160], [0x168], [0x180], [0x188] are never
reset (running day totals). So No / Nf are per-interval sums.
OPEN (not chased): whether the slot-7 reset sits on the pre-open path only or runs after every output (rows 18-24 are near
the top: likely the before-open branch; then slot 8 is the per-interval reset -- check which event drives slot 8);
what the impl+0xf0 lists hold (entries touched by the record: q = e+8, p = e+0x10); field [0x1a0] (only d uses it).
INPUTS: zzqo.e runtime-only (order book). d alone needs ptdata hstats ZZQO samplerS field [0x1a0] (V = 'q', 48 bins).
CONFIRMED (97 full slot 7 0x109170..0x1092fe, 2026-12-03, facts): DWORD [0x1a4] += 1 on every call. Dump flag BYTE [0x190] != 0:
out[0] = [0x148], then the zeroing block 0x109199..0x1091c8. Otherwise: seek table [0x198] (0x136170); out+0x00 a = [0x170]-[0x178];
out+0x08 b = a / ([0x170]+[0x178]) (0 sum -> unchanged 0); out+0x10 c = [0x180]-[0x188]; out+0x18 d = ([0x150]-[0x158]) / f with
f = field DWORD [0x1a0] via 0x1362c0; out+0x20 e = [0x108]-[0x110]; out+0x28 = ([0x108]-[0x110]) / ([0x108]+[0x110]); then
jmp 0x109199 -> the SAME zeroing block ([0x158]=[0x110]=0, [0x170..0x178], [0x148..0x150], [0x128..0x130], [0x100..0x108] = 0).
=> the interval set is reset AFTER EVERY OUTPUT (both paths). zzqo.e = sum q*p (non-0xff-side records) - sum q*p (0xff side) since
the previous output call. Slot 8 (0x109320: fmod time test, DWORD [0x1a8] += 1) zeroes the same set too (rows 87-92).
LISTS CONFIRMED (book code 0x890a0..0x89170 / 0x89430..0x894b5, facts): obj = [impl+0xf0]; per affected order the book appends the
order object pointer (from 0x84a50) to obj+0x48 when BYTE [obj+0x28] == 0, else to obj+0x90 (push_back: end +0x50 / +0x98, cap
+0x58 / +0xa0). The lambda reads q = e+8, p = e+0x10 of those order objects. Which event pushes (fills vs new) depends on the
caller of 0x890a0 / 0x89430 (not traced); the side split is the byte [obj+0x28].
