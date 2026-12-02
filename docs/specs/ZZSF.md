# ZZSF (cte::TermZZSF): engine spec decoded from the runtime (complete)

Sources: relay transcripts of 2026-11-30 (slot 4 0x10fdb0 rows 1-140 of 325, compact). Slot 7 (204) not paged.
Status: **complete** (97 listings 2026-12-02: slot 4 0x10fda0, slot 7 0x110ca0, 203 instr). One term; the model uses zzsf.c and zzsf.d.

## Slot 4 (per cancel record; session windows; pre-open only if BYTE [0x228])
Only for cancels whose book-side order record has state BYTE == 2 (r13 = impl+0xf0 -> order status) and a valid order.
side = BYTE rec+0x50; p = the cancelled order's price (order node +0x10).
- Best price of the reference side from misc::ob (full-depth book [this+0xf8]): map impl+0xf8 / +0x100 cached best
  node (+0x40) or 0x86d60 (next level) when the cached level is empty (qty == 0, NaN-guarded).
- side 0xff: d = (p - best) / best via helper 0x89a50 (best of the relevant map), then Ema@0x168.push(clk, d)
  (shared Ema, half-life = cfg hl);
- side 1: the mirrored branch (0x1101f0) with the other map, pushing into the second Ema.
Reading: EMA of how far from the touch (in relative price) cancelled orders were resting, per side.

## Slot 4 push sites (97 listings)
- side BYTE rec+0x50 == 0xff: best = 0x89a50 (best ask of the full-depth book); x = (p - best) / best;
  Ema@0x168.push(clk, x)  -> zzsf.c.
- side == 1: best = 0x89970 (best bid); x = (best - p) / best; Ema@0x198.push(clk, x)  -> zzsf.d.
- other sides: no push. Further pushes in slot 4: Ema@0x1c8 (0x1100b9) and Ema@0x1f8 (0x110169) (out[4] / out[5]).
p = the cancelled order's price (node +0x10); clk = trading clock; Ema half-life = cfg hl.

## Slot 7 (outputs; 0x110ca0)
Clock: u = fmod(t, 86400) (UTC seconds of day), lunch-free with 5400 / 12600 / 18000; clk <= 0 -> all outputs 0.
Ema objects at base B have weight [B+0x10] and sum [B+0x18]; mean = sum / weight (0 when weight == 0; not decayed).
- out[0] a = mean Ema@0x108, out[1] b = mean Ema@0x138,
- **out[2] c = mean Ema@0x168** (sell-side cancel distance above the best ask),
- **out[3] d = mean Ema@0x198** (buy-side cancel distance below the best bid),
- out[4] = sum of Ema@0x1c8 decayed to now (x 2^(-(clk - t)/hl), 0 past 20 half-lives: K 17af98 = 20, 17afa0 = ln 2),
  out[5] = the same for Ema@0x1f8,
- out[7] = (a - b) / (a + b), out[8] = (d - c) / (d + c) (side imbalances; not model columns).
The model's zzsf.c / zzsf.d are the plain means out[2] / out[3], not imbalances.
