# ZZPZ (cte::TermZZPZ)

Engine: research/engine/cpp/families/zzpz.hpp. One term zzpz; outputs a, b (entry 0), c, d (entry 1).
Touch-queue growth ratios over a 10-snapshot ring. Related to ZZYG (same touch-level match pattern).

## Source
Slot 5 0x1052a0, slot 7 0x10aed0 (outputs 0x10b4fb..0x10b7cd, 0x10bdff..0x10bfe3).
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
- Gate on rec+0x20 (the exchange stamp), 0x1052a0..0x105564: tod = (int)rec+0x20 + 8 h mod 1 day (whole seconds);
  run for 34199.99999 (K 17a998) <= tod < 41550 (K 17a9a0) or 46799.99999 <= tod <= 54150 (return at 0x105548).
- Ring of 10 snapshots. c = DWORD [0x188] read at the start (0x105313); row c is written; c = (c + 1) mod 10 stored at
  0x10553a (imul 0x66666667 / sar 0x22 = /10).
- The record's level arrays (rec+0x48 -> +0x08, +0x38, +0x20, +0x50) are copied, 10 levels each, into row c of the
  four ring arrays [0xf8], [0x110] (prices) and [0x128], [0x140] (quantities). Fewer levels are zero-filled; a
  snapshot with no levels zeroes the row.

## Slot 7 (outputs)
clk = lunch-free clock ([rsp+0x10]). prev = (c + 9) mod 10 = the most recently written snapshot.
Per entry i of the lag list (L_i):
1. row_b = (prev - L_i + 10) mod 10. Level-0 price of row_b must be > 0.
2. The two work vectors [0x158] and [0x170] are cleared (end = begin, 0x10b18d..0x10b1a4 / 0x10b1b7..0x10b1c7), then
   each gets the level-0 qty of row_b on its side. Walk r14d from 1 while r14d <= L_i (0x10b4c2..0x10b4cd) over the
   rows from row_b toward the newest one ((row_b + r14d) mod 10): append the qty at the level whose price matches
   row_b's level-0 price (tol K 176b00). A row with no matching level ends that side's walk.
   So V = [qty_lvl0(row_b), qty at the same price in row_b+1, row_b+2, ...] (<= L_i + 1 entries, oldest first).
3. Per side (n = len V): if n > 1: r = V[n-1] / V[0] (the walk's last entry over its first); ind = [r >= 2.0]
   (K 17af90, cmpnlesd, blendvpd). If n <= 1: r = 1.0, ind = 0.
4. bank1[i] ([0x1a8] + 48 i).push(clk, ind_bid); bank2[i] ([0x1c0] + 48 i).push(clk, ind_ask) (inlined 0x1329d0 copy,
   devirtualised by vtable compare): s' = s*w + x, n' = n*w + 1, t' = max(clk, t), 20-half-life cutoff,
   |s'| < 1e-10 -> 0.
5. out[2i] = (r_bid - r_ask) / (r_bid + r_ask) (0x10b6ab..0x10b700); NaN / |.| > DBL_MAX -> 0.
6. out[2i+1] = bank1[i].s * w1 - bank2[i].s * w2 (0x10b706..0x10b7cd), each decayed to clk (w = 2^-age; 0 when
   age >= 20; 1 when clk <= t); NaN / |.| > DBL_MAX -> 0.
Registers of the listing: one side's r / ind in xmm2 / xmm8, the other's in xmm5 / xmm6; the xmm2 / xmm8 side is the
numerator's first term and feeds bank1, i.e. it is the BID side (LEVELS.md).

## Open
None in the output path.
