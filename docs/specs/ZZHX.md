# ZZHX (cte::TermZZHX): engine spec decoded from the runtime (complete for zzhx.d)

Sources: relay transcripts of 2026-11-30 (slot 5 0xee4e0 rows 1-140 of 254, compact). Slot 7 (86) and slot 12 (538)
not paged. Status: **complete for the model column zzhx.d** (97 listings 2026-12-02, ctor around 0xf31bc). One term; the model uses zzhx.d only.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x264])
1. Mid P from the best levels (as ZZSA); binned sampler B@0xf8.push(clk, P) (0x133d50), bin width DWORD [0xfc],
   count [0xf8].
2. On a new bin k (k > DWORD [0x260], P finite, |P| < DBL_MAX, P > K, and 0x133790 accepts the bin): [0x260] = k;
   d = B[k] - B[k-1] (bin-to-bin mid change);
   - Ema@0x140.push(clk, max(d, 0))   (up moves)
   - Ema@0x170.push(clk, max(-d, 0))  (down moves)
   (shared Ema, half-life = cfg hl).
3. U = [0x158] / [0x150], D = [0x188] / [0x180] (Ema means; 0 when the weight is 0); RS = U / D, clipped to the window
   [K1, K2] (constants at 17b...), then mapped (rows 140+) -- an RSI-type oscillator on binned mid changes.

## Slot 7 (outputs a..d; decoded)
Zero before the open. Each output is an Ema mean (sum / weight; 0 when the weight is 0):
- a = [0x250] * m(0x1e0) (a scale times the Ema at 0x1d0, falling back to the Ema at 0x208 when its weight is 0)
- b = [0x158] / [0x150]  (Ema@0x140 mean: up moves U)
- c = [0x188] / [0x180]  (Ema@0x170 mean: down moves D)
- d = [0x1b8] / [0x1b0]  (Ema@0x1a0 mean)  <- the model column zzhx.d
## Slot 5 rows 141-206 (decoded)
RS = U / D; RSI = K1 - K1 / (K2 + RS) with K1 = 17b3d0 (100) and K2 = 17c3e0 (1): the classic RSI = 100 - 100 / (1 + RS)
(the D == 0 case takes the K 17c3b8 branch -> RSI = 100). Ema@0x1a0.push(clk, RSI) -> d = EMA(RSI).
Then the deviation |RSI - EMA(RSI)| (NaN / DBL_MAX masked) is pushed into Ema@0x1d0 and its last value ## Closed 2026-12-02 (97 rodata + ctor)
K1 = 17b3d0 = 100.0, K2 = 17c3e0 = 1.0: RSI = 100 - 100 / (1 + RS). K 17c3b8 = 1e-07 is a threshold, not 100: the
D < 1e-7 branch gives RSI = 100.
cfg keys: type, hl, hlf, hlr, factor, blen, loadCp. Ctor bindings (key -> member -> Ema half-life field at base + 0x28):
- blen -> sampler bin width; hl -> [0x238] -> Ema@0x140 (U) and Ema@0x170 (D);
- **hlf -> [0x240] -> Ema@0x1a0 (RSI): zzhx.d = EMA_hlf(RSI)**;
- hlr -> [0x248] -> Ema@0x1d0 and Ema@0x200 (|RSI - EMA(RSI)| and its fallback);
- factor -> [0x250] (scale of a); dumpCp / loadCp -> checkpoint flags.
Slot 12 (end-of-day save) is the checkpoint only; seed from PM's .jz. No open items for zzhx.d.

## Slot 5 bin gate exact (97 listing 2026-12-03, 0xee647..0xee768) -- supersedes step 2's "d = B[k] - B[k-1]"
On a new bin index from B.push (0x133d50) the term stores it in [0x260] first, then requires P finite, |P| <= DBL_MAX,
P > 0 and P < 1e20 (K 17afa8). It then calls 0x133790(B, clk) -> (k, valid) (k = floor(clk / w) clamped to [0, n-1],
valid = 0 when clamped) and continues only if valid == 1 AND k >= 2 (cmp eax,1; jle -> skip).
d = B[k-1] - B[k-2]  (the two most recent COMPLETED bins; the bin in progress is not used)
Ema@0x140.push(clk, max(d, 0)); Ema@0x170.push(clk, max(-d, 0)); then U, D, RSI and Ema@0x1a0 as above.
Consequence: no RSI is pushed until clk reaches bin 2, so zzhx.d = 0 (Ema weight 0) at the open; PM's captured zzhx.d is
0 on every 09:30 sample row, where an engine pushing from bin 1 with B[k] - B[k-1] gives 100.
