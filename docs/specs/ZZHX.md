# ZZHX (cte::TermZZHX): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xee4e0 rows 1-140 of 254, compact). Slot 7 (86) and slot 12 (538)
not paged. Status: **partial**. One term; the model uses zzhx.d only.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x264])
1. Mid P from the best levels (as ZZSA); binned sampler B@0xf8.push(clk, P) (0x133d50), bin width DWORD [0xfc],
   count [0xf8].
2. On a new bin k (k > DWORD [0x260], P finite, |P| < DBL_MAX, P > K, and 0x133790 accepts the bin): [0x260] = k;
   d = B[k] - B[k-1] (bin-to-bin mid change);
   - Ema@0x140.push(clk, max(d, 0))   (up moves)
   - Ema@0x170.push(clk, max(-d, 0))  (down moves)
   (shared Ema, half-life = cfg hl).
3. U = [0x158] / [0x150], D = [0x188] / [0x180] (Ema means; 0 when the weight is 0); RS = U / D, clipped to the window
   [K1, K2] (constants at 17b…), then mapped (rows 140+) — an RSI-type oscillator on binned mid changes.

## Open
1. Rows 141-254 of slot 5 and slot 7 (86 rows): the final RSI mapping (e.g. 100 - 100 / (1 + RS) or U / (U + D)) and which
   output letter d is.
2. Slot 12 (538 rows): end-of-day state (likely carries the Emas / last bin to the next day's checkpoint).
