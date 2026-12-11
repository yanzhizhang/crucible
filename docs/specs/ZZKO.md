# ZZKO (cte::TermZZKO)

Source: slot 3 0xf6850, slot 7 0xf6d60.
Engine: families/zzko.hpp.
One term zzko (one output). Config keys: type, fxs (-> [0xf8], seconds into the minute), hl.

## Slot 3 (per trade)
1. Same tod windows as the other terms (K 17a998 / 17a9a0 / 17a9a8 / 17a9b0). clk = lunch-free clock from
   u = fmod(t, 86400) (K 17a980 / 988 / 990). t = the record's local receive time.
2. r = fmod(t, 60.0) (K 17af80 = 60.0). If r > fxs ([0xf8]): [0x108] = [0x110] = 0 (movups of a zero pair) and return.
   The trade is not counted and nothing is pushed.
   So only trades in the first fxs seconds of each minute are counted. The first trade after second fxs of a minute
   clears the sums. If no trade lands after fxs, the sums carry into the next minute.
3. a = rec+0x38 * rec+0x40 (price * qty). BYTE rec+0x50 == 1: S1 = [0x110] += a; == 0xff (-1): S0 = [0x108] += a;
   other: no add.
4. x = (S1 - S0) / (S1 + S0); NaN or |x| > DBL_MAX (K 174a10) -> 0; then clip to [-3, 3] (K 17af70 = -3.0,
   K 17ca10 = 3.0; a no-op for finite x).
5. Ema@0x118.push(clk, x) (tail call 0x1329d0) on every counted trade, including side codes other than +-1.

## Slot 7 (output)
Zero before the open and outside the 5-s guard bands. V = [0x130] (the Ema's SUM), t0 = [0x138], hl = [0x120]:
out = V * exp(-ln2 * (t - t0) / hl) for 0 < (t - t0) / hl < 20; V when t <= t0; 0 beyond 20 half-lives.
Reading: decayed sum of the buy/sell notional imbalance inside the counted part of each minute.

## Open
None.
