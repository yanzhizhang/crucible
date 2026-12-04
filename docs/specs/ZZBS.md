# ZZBS (cte::TermZZBS)

Status: spec complete (the gap-fill rule of 0x133d50 is inferred).
Source: slot 3 0xcc0e0 (tail 0xcc14d), slot 5 0xcbe70 (0xcbf17..0xcc0cc), slot 7 0xcc550 (tail 0xcc700..0xcc88f),
sampler push 0x133d50. Terms zzbs, zzbs2; the model uses zzbs.b / zzbs2.b.
cfg: zzbs.blen (bin width), zzbs.qbt (grid cells); zzbs2 the same.
Same helper family as ZZJX (0x133ca0 window extract, 0x134470 grid, 0x1348e0 / 0x134a10 per-cell sum / mean; see ZZJX.md).

## Samplers
B1 at this+0xf8 (last bin [0x118]), B2 at this+0x138 (last bin [0x158]); both pushed via 0x133d50.
0x133d50(B, t, v): k = floor(t / w) (roundsd mode 9, w = DWORD [B]); k >= n -> return; bins[k] = v with a plain movsd
(STORE, not add) -> a last-value sampler; bins between the previous last index and k are then gap-filled (loop at
0x133da3..).

## Slot 3 (per trade)
B2.push(clk, rec+0x38 * rec+0x40) (price * qty of that trade; last trade in the bin wins).

## Slot 5 (per snapshot; session windows; clk = trading clock)
v = rec+0x60; bid1 / ask1 = best level prices of the snapshot (xmm5 = first level of side A, xmm4 = of side B;
1e-10 = "empty" test).
- candidate c: two-sided normal book (bid < ask) -> rec+0x58; one side empty -> the other side's best price;
  crossed (bid >= ask, both > 0) -> 0.5 * (bid + ask).
- P = rec+0x60 if > 0, else c; stored to [0x1f8] only if finite and 0 < P < 1e20 (else [0x1f8] keeps its old value).
- B1.push(clk, rec+0x60) on every path -> B1 = last rec+0x60 per bin.
So X (slot 7 window prices) = per-bin last rec+0x60, Y = per-bin last trade notional.

## Slot 7 (outputs a, b; cached per bin)
Outputs are recomputed only on a new bin (k > DWORD [0x200]); otherwise the cached [0x180] / [0x188] are returned.
1. Validity: (k, valid) = 0x133790 on B2 (lea rbp,[this+0x138] at 0xcc5bc), k = floor(clk / DWORD [0xf8]) and
   k < DWORD [0xfc] (0xcc57b..0xcc5b6); invalid -> cached outputs. B1 last index DWORD [0x118] >= 0 and B2 last index
   DWORD [0x158] >= 0, else zeros (0xcc5da..0xcc5f0). m = min(k, last1, last2) (cmovle); m <= 0 -> 0.
2. Window: s = the FIRST B1 bin (index 0 upward) that is finite with 0 < x < 1e20 (0xcc607..0xcc658, K 17afa8);
   requires s < m - 2. 0x133ca0(dst, B, start, end) copies bins [start, end) with one memcpy: X = B1[s, m-1),
   Y = B2[s, m-1). Bins inside the window are not filtered.
3. 0x134470(this+0x190, window) builds the grid over the window's min..max of X; V = per-cell SUM of Y (notional),
   D = 0x134a10(grid, X) = per-cell MEAN of the window prices.
4. i_min = argmin of V among NONZERO cells (start +inf K 17afb0; strict compare, first wins); no nonzero cell -> fallback
   (outputs 0). i_max = argmax of V over all cells (strict >, first wins).
5. P = [0x1f8] (current price).
   a = log(P / D[i_min]) (D[i_min] == 0 -> fallback); b = log(P / D[i_max]) (plt log 0x1b240).
   Stored as the cached pair [0x180] / [0x188] and written to out[0..1].
Reading: log distance of the price from the mean price of the least-traded and of the most-traded (POC) price cell.

## Open
1. The gap-fill rule of 0x133d50 (loop 0x133da3..) is inferred as carry-forward, not read.
2. rec+0x58 / rec+0x60 field names are by offset (map them with the snapshot layout).
3. The cell helpers were not re-read for ZZBS (pairing taken from ZZJX).
