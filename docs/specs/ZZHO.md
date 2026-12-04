# ZZHO (cte::TermZZHO)

Status: spec complete (slot 2's side -> map pairing inferred from slot 4).
Source: slot 2 0xedba0, slot 3 0xec440, slot 4 0xed860 (band loop 0xed8f9..0xedb99), slot 7 0xedec0..0xee0bf,
ctor 0xf1142 / 0xf1190..0xf11e0. Terms zzho, zzho2 (one output each in the model). cfg: zzho.hl only (zzho2.hl).

## Constants (ctor, not cfg)
[0x160] = K 17c3e8 = 0.1 (stored 0xf11b4); movapd [17c3e0] (1.0, 0.1) -> movups [0x150] at 0xf11e0, so [0x150] = 1.0
and [0x158] = 0.1. [0x168] = flag byte (0 at ctor).

## Per-side objects
R1 = [0x108] (sell, side 0xff), R2 = [0x120] (buy, side 1). Each carries three decayed counters: base +0x30 (hl +0x38,
value +0x48, time +0x50), base +0x60 (hl +0x68, value +0x78, time +0x80), base +0x90 (hl +0x98, value +0xa8, time +0xb0).
Push times are the TRADING CLOCK: slots 2 and 4 call 0x132aa0 on the local receive time rec+0x18 right before the push
(slot 2: 0xedbc0 -> 0xedc37, calls 0xedc3b / 0xedd4f / 0xede84; slot 4: 0xed880 -> 0xed8f9, calls 0xed902 / 0xed970 /
0xed998).

## Slot 4 (cancel) band loop
p = the cancel record's price, x = 1.0 (K 17c3e0, a code constant; [0x150] is not read). Flag BYTE [0x168] is cleared
at the start of each walk (0xed9d7, 0xeda8f) and only stops the current walk.
- side 1: level = 0x86cc0(ob, 0) = best ASK; loop: if BYTE [0x168] != 0 -> exit; if ask_px >= p -> exit;
  x -= [0x158] (0.1); if x < [0x160] (0.1): BYTE [0x168] = 1; level = 0x86d60(level) (next level outward); repeat.
- side 0xff: the same on the BID map (0x86dc0(ob, 0)), exit when p >= bid_px (0xedad1).
On exit: R.push(clk, x) into R+0x60 (R by side).
So x = 1.0 - 0.1 * k, k = number of opposite-side levels priced strictly beyond the cancel price (ask < p for a side-1
cancel, bid > p for a side-0xff cancel); the walk stops once x < 0.1 (k >= 10). The NaN default (K 17aa20) applies
only when the book / ob pointer is null.

## Slot 2 (new order)
Mirrors slot 4: p = order price rec+0x30, side BYTE rec+0x41, x = 1.0; per walked opposite level x -= [0x158],
x < [0x160] -> flag; next level 0x86d60; branches use 0x86dc0 (bid map, exit on `comisd xmm4,[rdi]; jae`) and 0x86cc0
(ask map). Flag cleared at 0xedcae, 0xeddae. push(clk, x) into R+0x30. NaN default only without a book.

## Slot 3 (trade)
Inside the session tod windows: side BYTE rec+0x50 == 1 -> R2, 0xff -> R1; clk = trading clock;
tail call R+0x90 -> push(clk, 1.0) (K 17c3e0): a decayed trade count per side. Not read by slot 7.

## Slot 7 (one output)
Session tod gate on the slot-7 time (fmod 86400 + windows); clk = 0x132aa0(t). If clk == [0x140]: out = [0x138].
Else [0x140] = clk and, decaying each counter to clk (v * 2^(-(clk - t_i) / hl), 0 past 20 half-lives, v when
clk <= t_i):
- S_sell = dec(R1+0x48) + dec(R1+0x78) (xmm3, 0xedf85..0xee00a)
- S_buy = dec(R2+0x48) + dec(R2+0x78) (xmm0, 0xee005..0xee072)
- out = (S_buy - S_sell) / (S_buy + S_sell) (0xee092) -> [0x138] and out[0]; NaN (0/0) -> 0.
So zzho = imbalance of decayed band-weighted order + cancel activity, buy minus sell.

## Open
1. Slot 2's side -> map pairing was not re-read instruction by instruction (slot 4: side 1 -> ask map).
2. The 0xff branch of slot 4 was read only at its distinguishing instructions.
3. Role of [0x150] = 1.0 (not used by slots 4 / 7).
