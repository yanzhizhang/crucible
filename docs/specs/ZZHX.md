# ZZHX (cte::TermZZHX)

Source: slot 5 0xee4e0 (bin gate 0xee647..0xee768), slot 7, slot 12 (checkpoint), ctor around 0xf31bc.
Engine: families/zzuc.hpp (zzhx.d only; outputs a..c are not produced).
One term; the model uses zzhx.d only.
Config keys: type, hl, hlf, hlr, factor, blen, loadCp. Ctor bindings (key -> member -> Ema half-life field at base + 0x28):
- blen -> sampler bin width; hl -> [0x238] -> Ema@0x140 (U) and Ema@0x170 (D);
- hlf -> [0x240] -> Ema@0x1a0 (RSI): zzhx.d = EMA_hlf(RSI);
- hlr -> [0x248] -> Ema@0x1d0 and Ema@0x200 (|RSI - EMA(RSI)| and its fallback);
- factor -> [0x250] (scale of a); dumpCp / loadCp -> checkpoint flags.

## Carry
loadCp would restore the U / D / RSI Emas from yesterday's .jz (zzhx.uEma / zzhx.dEma / zzhx.rEma .sum / .wgt / .t;
time = saved - 14220, PM_QUIRKS 12), but 224's production .jz holds no zzhx key (start-of-day seed and end of day, 1208,
300 stocks): in production the three Emas start empty every day. Slot 12 (end of day) is the checkpoint only.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x264])
1. Mid P from the best levels (as ZZSA); binned sampler B@0xf8.push(clk, P) (0x133d50), bin width DWORD [0xfc],
   count [0xf8]. The mid bins only set the bin clock and the gate.
2. On a new bin index from B.push the term stores it in [0x260] first, then requires P finite, |P| <= DBL_MAX, P > 0 and
   P < 1e20 (K 17afa8). It calls 0x133790(B, clk) -> (k, valid) (k = floor(clk / w) clamped to [0, n-1], valid = 0 when
   clamped) and continues only if valid == 1 AND k >= 2.
3. d = L[k-1] - L[k-2], L = the snapshot LAST PRICE binned the same way (last value of each of the two most recent
   COMPLETED bins; not the mid).
   Ema@0x140.push(clk, max(d, 0)) (up moves); Ema@0x170.push(clk, max(-d, 0)) (down moves).
4. U = [0x158] / [0x150], D = [0x188] / [0x180] (Ema means; 0 when the weight is 0); RS = U / D;
   RSI = 100 - 100 / (1 + RS) (K1 = 17b3d0 = 100.0, K2 = 17c3e0 = 1.0); D < 1e-7 (K 17c3b8) -> RSI = 100.
5. Ema@0x1a0.push(clk, RSI). Then |RSI - EMA(RSI)| (NaN / DBL_MAX masked) is pushed into Ema@0x1d0.

## Slot 7 (outputs a..d)
Zero before the open. Each output is an Ema mean (sum / weight; 0 when the weight is 0):
- a = [0x250] * m(0x1e0) (factor times the Ema at 0x1d0, falling back to the second hlr Ema (0x200 / 0x208) when its
  weight is 0)
- b = [0x158] / [0x150] (Ema@0x140 mean: up moves U)
- c = [0x188] / [0x180] (Ema@0x170 mean: down moves D)
- d = [0x1b8] / [0x1b0] (Ema@0x1a0 mean: EMA_hlf(RSI)) <- the model column zzhx.d

## Open
1. The end of the window is not read: PM's snapshot-driven keys (zzhx.dEma.t, zzhx.rEma.t, also zzhj.p.t) stop at about
   14:56:30-33 local while other families run to 15:02:30.
