# ZZSF (cte::TermZZSF)

Engine: research/engine/cpp/families/zzjx.hpp (zzsf part; hook on_cancel_hit, fed by hob::cancel). One term zzsf; the
engine outputs zzsf.c and zzsf.d (the model's columns). cfg key: zzsf.hl.

## Source
Slot 4 0x10fda0, slot 7 0x110ca0. Best-price helpers 0x89a50 / 0x89970; next level 0x86d60.

## Slot 4 (per cancel record; session windows; trading clock > 0, pre-open only if BYTE [0x228])
Only for cancels whose book-side order record has state BYTE == 2 (r13 = impl+0xf0 -> order status) and a valid order,
i.e. a cancel that hit a live order.
p = the cancelled order's price (order node +0x10); clk = trading clock.
Best prices come from misc::ob (full-depth book [this+0xf8]): map impl+0xf8 / +0x100 cached best node (+0x40), or
0x86d60 (next level) when the cached level is empty (qty == 0, NaN-guarded).
The distance is measured from the OPPOSITE side's best and floored at 0:
- side BYTE rec+0x50 == 0xff (cancelled sell), helper 0x89a50: x = max(0, (p - best bid) / best bid);
  Ema@0x168.push(clk, x) -> zzsf.c.
- side == 1 (cancelled buy), helper 0x89970: x = max(0, (best ask - p) / best ask); Ema@0x198.push(clk, x) -> zzsf.d.
- other sides, or no valid best: no push.
Further pushes in slot 4: Ema@0x1c8 (0x1100b9) and Ema@0x1f8 (0x110169) (out[4] / out[5]).

## Slot 7 (outputs)
Clock: u = fmod(t, 86400) (UTC seconds of day), lunch-free with 5400 / 12600 / 18000; clk <= 0 -> all outputs 0.
Ema objects at base B have weight [B+0x10] and sum [B+0x18]; mean = sum / weight (0 when weight == 0; not decayed).
- out[0] a = mean Ema@0x108, out[1] b = mean Ema@0x138;
- out[2] c = mean Ema@0x168;
- out[3] d = mean Ema@0x198;
- out[4] = sum of Ema@0x1c8 decayed to now (x 2^(-(clk - t)/hl), 0 past 20 half-lives: K 17af98 = 20,
  17afa0 = ln 2); out[5] = the same for Ema@0x1f8;
- out[7] = (a - b) / (a + b), out[8] = (d - c) / (d + c) (side imbalances; not model columns).

## Open
1. The opposite-side reference and the floor at 0 are fixed by PM's output; which best 0x89a50 / 0x89970 return and
   where the floor sits are to be re-read in the listing.
2. What feeds Ema@0x108 / 0x138 / 0x1c8 / 0x1f8 (out[0], [1], [4], [5]); not built in the engine.
