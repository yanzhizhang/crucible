# ZZFB (cte::TermZZFB): outputs

Sources: relay 2026-11-30 (slot 7 0xde280, 77 rows). State exact on PM's feed (STATUS.md: 1.000; .333 on the lake, which
lacks its index input). Status: **spec** (outputs).
Slot 7 (0xde280, re-read on screen 2026-12-04; supersedes the 11-30 relay, which had the bin divisor / bound swapped,
round for floor, and out[1] inverted):
- x = fmod(t, 86400 [176b08]) (UTC seconds of day). Elapsed trading seconds e: x < 12600 [17a988] (11:30 CST) -> x - 5400
  [17a980] (09:30); x > 18000 [17a990] (13:00) -> x - 5400 - 5400 (lunch removed); else (lunch) 7200 (= 12600 - 5400).
- e <= 0 -> memset every output to 0, return.
- k = floor(e / DWORD [0x100]) (roundsd imm 9 = round down); k < 0 or k >= DWORD [0x104] -> return, outputs NOT written
  (keep their previous values).
- out[0] = [0xf8] * 800 [17b8f8] / ([0x1c0] + [0x1c8]); 0 when the sum == 0 (NaN sum -> computed, NaN).
- out[1] = [0x128][k] * 800 / ([0x1a8][k] + [0x168][k]); 0 when the sum == 0 (vectors of doubles, index k).

Vtable 0x1b1d70 (13 slots): 0 / 1 = 0x6b880 / 0x6b8b0, 2-4 = shared 0x8c440, own code 5 = 0xddf40, 6 = 0xde0a0, 7 = 0xde280.
Bin objects (0x133d50, the same sampler as ZZZL's: k = floor(e / width), last value per bin, skipped bins forward-filled):
+0x100 (width DWORD +0x100, count DWORD +0x104, vector +0x128), +0x140 (vector +0x168), +0x180 (vector +0x1a8).

Slot 5 (the stock's own snapshot, rec):
- tod = local seconds of day of rec+0x18 ((int t + 28800) mod 86400 + frac). Pass only for tod in [34199.99999 [17a998],
  41550 [17a9a0]] or [46799.99999 [17a9a8], 54150 [17a9b0]] (09:30 - 11:32:30, 13:00 - 15:02:30).
- e as in slot 7. e <= 0 -> continue only if byte [0x1e1].
- v = rec+0x30; NaN -> return. If byte [0x1e0]: sampler +0x100 .push(e, v). F = [0xf8] = v.
  (F = the engine's zzfb on_snap amount; state-exact on PM's feed.)

Slot 6 (index records, rec):
- only records whose instrument pointer rec+0x10 == [0x1d0] (A) or [0x1d8] (B). Both are set in the ctor (e2c0e / e2c2b)
  from globals 1b8120 / 1b8128, members of a static registry object at 1b7e10 (guard 1b8198, init e2e90 / e3318); the two
  instrument names are NOT read yet.
- byte [0x220] (forH): the 0x1336f0(rec+0x18) session check must pass. e as in slot 7 (no tod window); e <= 0 -> continue
  only if byte [0x1e1].
- v = rec+0x30; v > 0 required. A: if byte [0x1e0] sampler +0x140 .push(e, v); [0x1c0] = v.
  B: if byte [0x1e0] sampler +0x180 .push(e, v); [0x1c8] = v.
So out[0] = 800 * stock amount / (amount A + amount B); out[1] the same per bin k: the stock's share of the two index
instruments' turnover (A / B are most likely the two exchanges' composite indices; unconfirmed).
Open: the names behind [0x1d0] / [0x1d8]; an index event carrying rec+0x30 (the engine's kind-4 event has only the level).

## Update 2026-12-04 (1203 / 1204 diagnostics)
- Index inputs: the SZ copies 399300.SZ / 399905.SZ and the SH 000300.SH are all in the real ring (1204: 000300.SH 8004,
  399300.SZ 4500, 399905.SZ 4499 amount records). ring_export and lake_rings key them by code AND market (bea2f8d, 2f0f9ba).
- out[0] (zzfb2.a) is exact .99934 with A = 399300.SZ ONLY (engine default CRUCIBLE_ZZFB_SUM=a); summing a second index of the
  same size would break it, so B is either not 000300.SH or never fires. The registry names (1b7e10) decide.
- out[1] (zzfb.b): PM holds one value per 20 s bin (changes at the first row at or after each 20 s edge), above zzfb2.a and
  smoother; the engine's zzfb.b equals zzfb2.a. Ruled out on 1203 (600519 / 601318 / 300750, best median error .13): a
  narrower index-sampler width, an auction-excluded ratio, a running mean of the per-bin ratio, per-bin increments.
  Next: the ctor stores of the sampler widths / counts [0x140] / [0x144] / [0x180] / [0x184] and the 1b7e10 names.
- zzfb2.a is 0 for the first rows at 09:30:00-09:30:06 where PM has a value: the engine drops records with e <= 0 before
  setting F / A (PM keeps A from the open-auction record). Open.
