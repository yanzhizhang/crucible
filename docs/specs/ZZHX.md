# ZZHX (cte::TermZZHX): engine spec decoded from the runtime (near-complete)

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

## Slot 7 (outputs a..d; decoded)
Zero before the open. Each output is an Ema mean (sum / weight; 0 when the weight is 0):
- a = [0x250] · m(0x1e0) (a scale times the Ema at 0x1d0, falling back to the Ema at 0x208 when its weight is 0)
- b = [0x158] / [0x150]  (Ema@0x140 mean: up moves U)
- c = [0x188] / [0x180]  (Ema@0x170 mean: down moves D)
- d = [0x1b8] / [0x1b0]  (Ema@0x1a0 mean)  ← the model column zzhx.d
## Slot 5 rows 141-206 (decoded)
RS = U / D; RSI = K1 - K1 / (K2 + RS) with K1 = 17b3d0 (100) and K2 = 17c3e0 (1): the classic RSI = 100 - 100 / (1 + RS)
(the D == 0 case takes the K 17c3b8 branch → RSI = 100). Ema@0x1a0.push(clk, RSI) → d = EMA(RSI).
Then the deviation |RSI - EMA(RSI)| (NaN / DBL_MAX masked) is pushed into Ema@0x1d0 and its last value kept at [0x258]
(a = [0x250] · EMA(|dev|) — a scaled mean absolute deviation).

## Open
1. Confirm K1 = 100 / K2 = 1 by reading 17b3d0 / 17c3e0 as doubles, and [0x250] (scale).
2. Slot 12 (538 rows): end-of-day state (likely carries the Emas / last bin to the next day's checkpoint).
