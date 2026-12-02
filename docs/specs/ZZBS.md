# ZZBS (cte::TermZZBS): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 3 0xcc0e0 40 rows, slot 5 0xcbe70 136 rows, slot 7 0xcc550 rows 1-110 of
242). Status: **partial**. Terms zzbs, zzbs2; model uses zzbs.b / zzbs2.b. Same helper family as ZZJX (0x133ca0 window
extract, 0x134470 fit, 0x1348e0 transform).

## Slot 3 (per trade)
B2@0x138.push(clk, qty · price) (binned sampler 0x133d50 of trade notional).

## Slot 5 (snapshot)
B1@0xf8.push(clk, P) with P = mid of the best levels (one side when the other is invalid); [0x1f8] = last valid P within
a tolerance window (cbf.. guards).

## Slot 7 (outputs a, b; cached per bin)
k = round(clk / w) (bin of B1). Outputs are recomputed only when k > DWORD [0x200] (new bin; otherwise the cached
[0x180] / [0x188] are returned):
1. Validity: the last ~2 bins must hold finite, positive values (else out = (0, 0)).
2. Extract windows of both series ending at k (0x133ca0 → vectors X = mid bins, Y = notional bins, length set by the term).
3. 0x134470 on this+0x190 with the window (a fitted / smoothed series, as in ZZJX), then over the result: argmin and argmax
   (minsd / maxsd scans with index tracking), their positions relative to the window end and the values there.
4. Outputs (rows 111-242, not yet read) are formed from those extremes (distance of the current price to the window high /
   low, scaled by notional?) and cached in [0x180] / [0x188].

## Slot 7 rows 111-191 (decoded, filtered)
- 0x1348e0 / 0x134a10 build the normalised kernel density D over the window (as ZZJX), with the notional bins as weights.
- i_lo = argmin and i_hi = argmax of the mid window (minsd / maxsd scans, K 17afb0 bound).
- a (cached [0x180]) = D[i_lo] / D[i_hi]-style density comparison of the low and high points (rows 178-182: D[r12] vs
  D[rbp]);
- b (cached [0x188]) = [0x1f8] (current price) / X[i_hi] (rows 185-190: price divided by the window extreme), i.e. the
  current price relative to the window high (or low).

## Open
1. Exact pairing in a (ratio vs difference) and whether b uses the high or the low (rbp's origin), rows 192-242. 0x134470 is decoded in ZZJX.md (uniform grid over the window's min..max).

## Slot 7 tail exact (97 listing 2026-12-03, 0xcc700..0xcc88f) -- closes open item 1
After 0x134470(this+0x190, window) builds the grid over the window's min..max with per-cell weights V (the notional bins):
- i_min = argmin over cells of V among NONZERO cells (start +inf K 17afb0; strict compare -> first wins; zero cells skipped);
  if no nonzero cell -> the fallback path (outputs 0).
- i_max = argmax of V over all cells (strict >, first wins).
- D = 0x134a10(grid, window prices): per-cell mean of the window mid prices (as ZZJX).
- P = [0x1f8] (current price).
  a = log(P / D[i_min])   (D[i_min] == 0 -> fallback)
  b = log(P / D[i_max])
  i.e. the log distance of the price from the mean price of the least-traded and of the most-traded (POC) price cell.
Stored as the cached pair [0x180] / [0x188] and written to out[0..1] (plt log 0x1b240). Supersedes the earlier "a = density
ratio / b = price over window high" reading.
