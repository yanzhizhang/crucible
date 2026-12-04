# ZZBO (cte::TermZZBO)

Status: complete.
Engine: c = b - a (commit 1b621b7, probe CRUCIBLE_ZZBO_C=ab for a - b); Emas pushed at clock(clk) with Ema start time 0
(probe CRUCIBLE_ZZBO_CLK=raw).
Source: slot 2, slot 3, slot 4 0xc9f50, slot 5 0xcc180, slot 7 0xcb0b0. One term; the model uses zzbo.a and zzbo.c.
cfg keys: zzbo.hl (both Emas), zzbo.lvlId (nlvl = DWORD [0x1c8]), zzbo.blen (bin width). No zzbo keys in the seed .jz:
the Emas start empty each day.

## State: net added order quantity per side (accumulators on this)
All hooks act only inside the session tod windows.
- slot 2 (new order, side BYTE rec+0x41): side 1 -> [0x1d8] += rec+0x38; side 0xff -> [0x1d0] += rec+0x38.
- slot 3 (trade, side BYTE rec+0x50): side 1 -> [0x1d0] -= rec+0x40; side 0xff -> [0x1d8] -= rec+0x40
  (an aggressive buy consumes resting sell quantity and vice versa).
- slot 4 (cancel, side BYTE rec+0x50): side 1 AND side 0xff both jump to the same store: [0x1d8] -= rec+0x48. Sell
  cancels therefore reduce the BUY-side sum and [0x1d0] is never reduced by cancels (a PM quirk; reproduce it). Other
  side codes: return.
So [0x1d0] = SELL-side net added qty in the bin, [0x1d8] = BUY-side.

## Slot 5 (snapshot, 0xcc180)
Gate: session tod windows; clk = trading clock; clk <= 0 -> skip unless BYTE [0x228].
B@0x1e8.push(clk, .) (0x133d50); the body runs only when the bin index ([0x208]) advanced past [0x1e0] (once per bin).
Push time: slot 5 converts the time to the trading clock TWICE. cc204 calls 0x132aa0(ts) -> clk (saved at [rsp]); after
the sampler push, cc28b calls 0x132aa0([rsp]) again; that result (r15) is the push time of both Emas. So
t' = clock(clk) = clk - 5400 while clk < 12600, then frozen at 7200. The Ema push (0x1329d0) keeps t = max(t, stored t),
so before 11:00 local every push lands at the stored start time with no decay (a running mean since the open); normal
decay from 11:00; frozen time from 14:30.
- nlvl > 0 (normal path):
  D_ask = sum of qty over the first nlvl ASK levels from the best (0x86cc0 = best ask level of misc::ob, 0x86d60 next);
  D_bid = the same over the first nlvl BID levels (0x86dc0).
  x1 = cbrt([0x1d0] / D_ask) if D_ask > 0 else 0; x2 = cbrt([0x1d8] / D_bid) if D_bid > 0 else 0 (cbrt plt 0x1b4b0).
  Ema1@0x108.push(t', x1); Ema2@0x138.push(t', x2); then [0x1d0] = [0x1d8] = 0.
- nlvl == 0: the raw sums are pushed (no depth normalisation, no cbrt) when nonzero, each reset after its push.

## Slot 7 (outputs a..c)
Zero before the open (memset). Ema1 at 0x108 (weight [0x118], sum [0x120]), Ema2 at 0x138 (weight [0x148], sum [0x150]):
- a = [0x120] / [0x118] = EMA of cbrt(sell net added / ask depth(nlvl)) (0 when the weight is 0)
- b = [0x150] / [0x148] = EMA of cbrt(buy net added / bid depth(nlvl))
- c = b - a
Model columns: a and c.

## Open
1. nlvl == 0 path: the target of the second push (0x198 vs 0x138) is not confirmed.
2. The Ema start time 0 is assumed (ctor value not read).
