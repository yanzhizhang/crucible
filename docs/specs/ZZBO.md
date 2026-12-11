# ZZBO (cte::TermZZBO)

Source: slot 2, slot 3, slot 4 0xc9f50, slot 5 0xcc180, slot 7 0xcb0b0.
Engine: families/zzbo.hpp.
One term; the model uses zzbo.a and zzbo.c. Config keys: hl (both Emas), lvlId (nlvl = DWORD [0x1c8]), blen (bin width).
No zzbo keys in the seed .jz: the Emas start empty each day.

## State: net added order quantity per side (accumulators on this)
All hooks act only inside the session tod windows.
- slot 2 (new order, side BYTE rec+0x41): side 1 -> [0x1d8] += rec+0x38; side 0xff -> [0x1d0] += rec+0x38.
- slot 3 (trade, side BYTE rec+0x50): side 1 -> [0x1d0] -= rec+0x40; side 0xff -> [0x1d8] -= rec+0x40
  (an aggressive buy consumes resting sell quantity and vice versa).
- slot 4 (cancel, side BYTE rec+0x50): side 1 AND side 0xff both jump to the same store: [0x1d8] -= rec+0x48. Other
  side codes: return. (An SH delete record is a cancel.)
So [0x1d0] = SELL-side net added qty in the bin, [0x1d8] = BUY-side.

## Slot 5 (snapshot, 0xcc180)
Gate: session tod windows; clk = trading clock; clk <= 0 -> skip unless BYTE [0x228].
B@0x1e8.push(clk, .) (0x133d50); the body runs only when the bin index ([0x208]) advanced past [0x1e0] (once per bin).
- nlvl > 0 (normal path):
  D_ask = sum of qty over the first nlvl ASK levels from the best (0x86cc0 = best ask level of misc::ob, 0x86d60 next);
  D_bid = the same over the first nlvl BID levels (0x86dc0).
  x1 = cbrt([0x1d0] / D_ask) if D_ask > 0 else 0; x2 = cbrt([0x1d8] / D_bid) if D_bid > 0 else 0 (cbrt plt 0x1b4b0).
  Ema1@0x108.push(t', x1); Ema2@0x138.push(t', x2); then [0x1d0] = [0x1d8] = 0.
- nlvl == 0: the raw sums are pushed (no depth normalisation, no cbrt).

## Slot 7 (outputs a..c)
Zero before the open (memset). Ema1 at 0x108 (weight [0x118], sum [0x120]), Ema2 at 0x138 (weight [0x148], sum [0x150]):
- a = [0x120] / [0x118] = EMA of cbrt(sell net added / ask depth(nlvl)) (0 when the weight is 0)
- b = [0x150] / [0x148] = EMA of cbrt(buy net added / bid depth(nlvl))
- c = b - a

## PM quirks kept
- Cancels of both sides reduce the BUY-side sum; [0x1d0] is never reduced by cancels.
- The push time is the trading clock applied twice. cc204 calls 0x132aa0(ts) -> clk (saved at [rsp]); after the sampler
  push, cc28b calls 0x132aa0([rsp]) again; that result (r15) is the push time of both Emas:
  t' = clk - 5400 while clk < 12600, then 7200.
  The Ema push (0x1329d0) keeps t = max(t, stored t) and the stored time starts at 0, so before 11:00 local every push
  lands at time 0 with no decay (a running mean since the open); normal decay from 11:00; frozen time from 14:30.

## Open
1. nlvl == 0 path: the target of the second push (0x198 vs 0x138) is not confirmed; the engine resets both sums
   after the pushes and pushes zeros too, the listing was read as "when nonzero, each reset after its push".
2. The Ema start time 0 is assumed (ctor value not read).
