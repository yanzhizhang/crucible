# ZZFB (cte::TermZZFB)

Status: complete. State exact on PM's feed (1.000). Grade (cb342d3): zzfb.b exact .9999 / .99995 / .99993 (1202 / 1203 / 1204);
zzfb2.a .99995 / .99993 (1203 / 1204).
Engine: A = 399300.SZ, B = 399905.SZ (receive clock); B enters term zzfb only, zzfb2 uses A alone; ring_export and lake_rings key index records by code AND market
(bea2f8d, 2f0f9ba).
Source: slot 5 0xddf40, slot 6 0xde0a0, slot 7 0xde280; vtable 0x1b1d70 (13 slots: 0 / 1 = 0x6b880 / 0x6b8b0, 2-4 =
shared 0x8c440, own code 5-7).

## Bin objects
Sampler 0x133d50 (the same as ZZZL's: k = floor(e / width), last value per bin, skipped bins forward-filled):
+0x100 (width DWORD +0x100, count DWORD +0x104, vector +0x128), +0x140 (vector +0x168), +0x180 (vector +0x1a8).

## Clock
x = fmod(t, 86400 [176b08]) (UTC seconds of day). Elapsed trading seconds e: x < 12600 [17a988] (11:30 CST) ->
x - 5400 [17a980] (09:30); x > 18000 [17a990] (13:00) -> x - 5400 - 5400 (lunch removed); else (lunch) 7200.

## Slot 5 (the stock's own snapshot)
- tod = local seconds of day of rec+0x18 ((int t + 28800) mod 86400 + frac). Pass only for tod in
  [34199.99999 [17a998], 41550 [17a9a0]] or [46799.99999 [17a9a8], 54150 [17a9b0]] (09:30 - 11:32:30, 13:00 - 15:02:30).
- e as above. e <= 0 -> continue only if byte [0x1e1].
- v = rec+0x30 (amount); NaN -> return. If byte [0x1e0]: sampler +0x100 .push(e, v). F = [0xf8] = v.

## Slot 6 (index records)
- Only records whose instrument pointer rec+0x10 == [0x1d0] (A) or [0x1d8] (B). Both are set in the ctor (e2c0e / e2c2b)
  from globals 1b8120 / 1b8128, members of a static registry object at 1b7e10 (guard 1b8198, init e2e90 / e3318).
- byte [0x220] (forH): the 0x1336f0(rec+0x18) session check must pass. e as above (no tod window); e <= 0 -> continue
  only if byte [0x1e1].
- v = rec+0x30; v > 0 required. A: if byte [0x1e0] sampler +0x140 .push(e, v); [0x1c0] = v.
  B: if byte [0x1e0] sampler +0x180 .push(e, v); [0x1c8] = v.
The index inputs (399300.SZ, 399905.SZ, 000300.SH amount records) are all in the real ring.

## Slot 7 (outputs)
- e <= 0 -> memset every output to 0, return.
- k = floor(e / DWORD [0x100]) (roundsd imm 9); k < 0 or k >= DWORD [0x104] -> return, outputs NOT written (keep their
  previous values).
- out[0] = [0xf8] * 800 [17b8f8] / ([0x1c0] + [0x1c8]); 0 when the sum == 0 (NaN sum -> NaN).
- out[1] = [0x128][k] * 800 / ([0x1a8][k] + [0x168][k]); 0 when the sum == 0.
So out[0] = 800 * stock amount / (amount A + amount B) now; out[1] the same ratio from YESTERDAY's bin k. The three bin
vectors are loadCp state (.jz zzfb.c / c3 / c5 .<k>, 711 bins: the stock's, A's and B's cumulative amount per 20 s bin on
the receive clock); today's pushes do not reach the slots out[1] reads, and the day's bins are dumped for tomorrow. Check:
1204, sid 600000, 800 * F_1203[k] / (c3 + c5)[k] equals PM's zzfb.b to 1e-6 at k = 0..3, 355, 356 (PM holds one value
per bin). zzfb2 has no .jz bins.
F / A / B take the record's value before the e > 0 test, so out[0] has a value from the first row after the open
(A from the last index record before 09:30).
Note: dcp_build.load_state drops every <name>.c.<digit> key as a histogram bin, zzfb.c included.

## Open
1. The instrument names behind [0x1d0] / [0x1d8] (registry 1b7e10) are not read; A = 399300.SZ and B = 399905.SZ are
   fixed by the grade (and by the .jz bins c3 / c5 equal to those indices' cumulative amounts).
