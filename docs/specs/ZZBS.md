# ZZBS (cte::TermZZBS): engine spec decoded from the runtime (partial)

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

## Open
1. Slot 7 rows 111-242 and 0x1348e0. 0x134470 is decoded in ZZJX.md (uniform grid over the window's min..max).
