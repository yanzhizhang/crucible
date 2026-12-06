# ZZPZ (cte::TermZZPZ)

Status: matches PM. 1204: zzpz.a / c exact 1.000, zzpz.b pearson .9997, zzpz.d pearson .9986. One term; the model
uses zzpz.a, zzpz.b, zzpz.c, zzpz.d. Related to ZZYG
(same touch-level match pattern).

Source: slot 5 0x1052a0, slot 7 0x10aed0 (outputs 0x10b4fb..0x10b7cd, 0x10bdff..0x10bfe3).
Constants: K 17af90 = 2.0, K 17afa0 = ln 2, K 17aa30 = -0.0 (sign mask), K 17aa40 = 1.0, K 176b00 = level-match
tolerance (1e-5). xmm4 = 0.0 throughout slot 7 (pxor at 0x10b0f3).

## Ctor / parameters
- The cfg entry of zzpz is empty, so the ctor's default literals apply. Its only strings are 'name' and "{}.{}"
  (0x10a9d7, 0x10aa53, 0x10aacf).
- Lag list [0x190] = 2 x int32 at rodata 0x17d330 (8-byte load at 0x10a8fb -> 0x144da0 into rbp+0x190; stored at
  0x10a5d7). Private keys zzpz.lag.0, zzpz.lag.1.
- Bank hl list [0x1d8] = 2 x double at rodata 0x17d340 (movapd at 0x10a91d -> 0x15aa40 into rbp+0x1d8), used by both
  bank builders (0x10abf1 bank1 [0x1a8]; 0x10ac67 / 0x10ae82 bank2 [0x1c0]; vectors stored at 0x10ac2e [0x1b0] /
  0x10acbd [0x1c8]). Private keys zzpz.hl.0, zzpz.hl.1.
- These are the only rip-relative literal-block loads in the ctor (no per-universe block).

## Slot 5 (snapshot)
- time = rec+0x20. tod < 34199.99999 (K 17a998) -> return; then the 41550 (K 17a9a0) window test -> return (0x105548).
  So the ring write is gated by the session tod windows.
- Ring of 10 snapshots. c = DWORD [0x188] read at the start (0x105313); row c is written; c = (c + 1) mod 10 stored at
  0x10553a (imul 0x66666667 / sar 0x22 = /10).
- The record's level arrays (rec+0x48 -> +0x08, +0x38, +0x20, +0x50) are copied, 10 levels each, into row c of
  [0xf8] (bid px), [0x128] (bid qty), [0x110] (ask px), [0x140] (ask qty). Fewer levels are zero-filled; a snapshot with
  no levels zeroes the row.

## Slot 7 (outputs)
clk = lunch-free clock ([rsp+0x10]). prev = (c + 9) mod 10 = the most recently written snapshot.
Per entry i of the lag list (L_i):
1. row_b = (prev - L_i + 10) mod 10. Level-0 price of row_b must be > 0.
2. V_bid [0x158] and V_ask [0x170] are cleared (end = begin, 0x10b18d..0x10b1a4 / 0x10b1b7..0x10b1c7), then get the
   level-0 qty of row_b. Walk r14d from 1 while r14d <= L_i (0x10b4c2..0x10b4cd) over the rows from row_b toward the
   newest one ((row_b + r14d) mod 10): append the qty at the level whose price matches row_b's level-0 price (tol
   K 176b00). A row with no matching level ends that side's walk.
   So V = [qty_lvl0(row_b), qty at the same price in row_b+1, row_b+2, ...] (<= L_i + 1 entries, oldest first), and
   r = V[n-1] / V[0] is the queue's growth at that price.
3. Per side (n = len V): if n > 1: r = V[n-1] / V[0] (the walk's last entry over its first); ind = [r >= 2.0]
   (K 17af90, cmpnlesd, blendvpd). If n <= 1: r = 1.0, ind = 0. Settled by the grade (1204: zzpz.c exact 1.000,
   zzpz.d pearson .9986); the halves' sums or means (S2 / S1 over m = n >> 1) differ from it only when n = 3.
   Bid: r_b = xmm5, ind_b = xmm6. Ask: r_a = xmm2, ind_a = xmm8.
4. bank1[i] ([0x1a8] + 48 i).push(clk, ind_a); bank2[i] ([0x1c0] + 48 i).push(clk, ind_b) (inlined 0x1329d0 copy,
   devirtualised by vtable compare): s' = s*w + x, n' = n*w + 1, t' = max(clk, t), 20-half-life cutoff,
   |s'| < 1e-10 -> 0.
5. out[2i] = (r_a - r_b) / (r_a + r_b) (0x10b6ab..0x10b700); NaN / |.| > DBL_MAX -> 0.
6. out[2i+1] = bank1[i].s * w1 - bank2[i].s * w2 (0x10b706..0x10b7cd), each decayed to clk (w = 2^-age; 0 when
   age >= 20; 1 when clk <= t); NaN / |.| > DBL_MAX -> 0.
Model columns: zzpz.a = out[0], zzpz.b = out[1] (entry 0); zzpz.c = out[2], zzpz.d = out[3] (entry 1).

## Open
None in the output path.
