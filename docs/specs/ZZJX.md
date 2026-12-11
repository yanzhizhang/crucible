# ZZJX (cte::TermZZJX)

Source: slot 5 0xfaed0, slot 7 0xfb290, helper faba0, 0x134470 (grid), 0x134a10 / 0x1348e0 (cell means / sums),
0x133bc0 (sampler init), ctor around 0xfa4ff.
Engine: zzjx_term in families/zzjx.hpp.
Three terms (zzjx, zzjx2, zzjx3); outputs a, b each; the model uses zzjx.a, zzjx2.a, zzjx3.a, zzjx3.b.
There is no kernel density: 0x1348e0 is a plain per-cell sum and 0x134a10 divides by per-cell counts. The std::function
callbacks 13b0e0 / 13b0d0 / 13b100 / 13c3e0 belong to 0x134b50, which ZZJX never calls (its callers are at d3759 / d378d).
K 17afa8 = 1e20 (a validity bound), 17afb0 = +inf, 17c9e0 = -inf.

## Config (ctor)
Keys: type, hl, blen, qbt.
- blen -> int, sampler B@0xf8 init 0x133bc0(B, blen): bin width w = blen seconds of trading clock (DWORD B+0),
  number of bins n (DWORD B+4) computed from blen to cover the session, last bin = -1, vector of n doubles.
- qbt -> int [0x148]; grid object this+0x160 built by 0x1342b0 with qbt cells (its count object at [0x1c0]).
- hl is not read by ZZJX's ctor (PM_QUIRKS 16).

## Members
B@0xf8 time-binned series (0x133d50, as ZZSA: k = floor(t / w) (roundsd imm 9), store at bin k, forward-fill skipped
bins); [0x150] = P (last valid price); [0x158] = x (the log reference, see slot 5); history vector [0x1e0..0x1f0] with
count DWORD [0x1d4]; DWORD [0x1d8] window length.

## Slot 5 (snapshot; session windows, pre-open if BYTE [0x1f8])
P = the snapshot's LAST PRICE (not the mid of the best levels). B.push(clk, P): a bin keeps the last value pushed into
it. If P is finite, > 0 and < 1e20: [0x150] = P.
x = [0x158] is set ONCE (while it is still 0; 0xfb058..0xfb281), to log(rec+0x58) = log(pre close) (finite, > 0,
< 1e20), and not moved after.

## faba0(this, x = [0x158]) -> (V1, V2)
x == 0 or NaN -> both empty. Otherwise take the COMPLETED bins of B (the bin the clock is in is left out; each finite,
> 0, < 1e20); W = those bin prices (0x133ca0). For every bin not yet in the history (index >= [0x1d4]): append
log(W_k) - x to the history and increment [0x1d4]. With x fixed for the day the history is each bin's log return
against the pre close.
Returns V1 = copy of W (raw bin prices) and V2 = copy of the history (same length as W; 0x1348e0 throws otherwise).

## Slot 7 (outputs a, b)
clk = trading clock; clk <= 0 -> (0, 0). (V1, V2) = faba0(this, [0x158]); fewer than 2 completed bins -> (0, 0).
1. Grid (0x134470 on this+0x160 with V1): lo = min V1, hi = max V1 (clamped to [-inf, +inf]); nb = qbt cells.
   For each V1_i: cell_i = min(floor((V1_i - lo) / (hi - lo) * nb) + 1, nb) (1-based); count[cell_i - 1] += 1.
   If hi == lo every value goes to cell 1.
2. D (0x134a10 with V2): S[c] = sum of V2_i over i with cell_i = c + 1 (0x1348e0); D[c] = S[c] / count[c]
   (0 where count is 0). D = mean log return against the pre close per price cell.
3. d_i = |V1_i - [0x150]| (NaN-masked): near = argmin d_i (strict <, first wins), far = argmax d_i (strict >, first wins).
4. zzjx.a = D[cell_near - 1], zzjx.b = D[cell_far - 1].
Reading: over the day's completed bins, the mean return since the pre close of the bins whose price is closest to (a) /
farthest from (b) the current last price.

## Engine note
PM appends to the history inside its output call. The engine appends on every in-session snapshot of the scored-row
window instead: the same moments as long as PM scores exactly those snapshots.

## PM quirks kept
The reference is the pre close, stored once, so the outputs mostly restate the day's return (PM_QUIRKS 7).

## Open
None.
