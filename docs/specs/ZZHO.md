# ZZHO (cte::TermZZHO)

Source: slot 2 0xedba0, slot 3 0xec440, slot 4 0xed860 (band loop 0xed8f9..0xedb99), slot 7 0xedec0..0xee0bf,
ctor 0xf1142 / 0xf1190..0xf11e0.
Engine: families/zzho.hpp.
Terms zzho, zzho2 (one output each in the model). Config key: hl.

## Constants (ctor, not cfg)
[0x160] = K 17c3e8 = 0.1 (stored 0xf11b4); movapd [17c3e0] (1.0, 0.1) -> movups [0x150] at 0xf11e0, so [0x150] = 1.0
and [0x158] = 0.1. [0x168] = flag byte (0 at ctor).

## Per-side objects
R1 = [0x108] (sell, side 0xff), R2 = [0x120] (buy, side 1). Each carries three decayed counters: base +0x30 (hl +0x38,
value +0x48, time +0x50), base +0x60 (hl +0x68, value +0x78, time +0x80), base +0x90 (hl +0x98, value +0xa8, time +0xb0).
+0x30 = new orders, +0x60 = cancels, +0x90 = trades.
Push times are the TRADING CLOCK: slots 2 and 4 call 0x132aa0 on the local receive time rec+0x18 right before the push
(slot 2: 0xedbc0 -> 0xedc37, calls 0xedc3b / 0xedd4f / 0xede84; slot 4: 0xed880 -> 0xed8f9, calls 0xed902 / 0xed970 /
0xed998). Both slots act only inside the session windows of rec+0x18.

## Slots 2 (new order) and 4 (cancel): the pushed value x
p = the record's price (slot 2: rec+0x30, side BYTE rec+0x41; slot 4: the cancelled order's price).
x = 1.0 (K 17c3e0, a code constant; [0x150] is not read). Flag BYTE [0x168] is cleared at the start of each walk
(slot 4: 0xed9d7, 0xeda8f; slot 2: 0xedcae, 0xeddae) and only stops the current walk.
The record walks its OWN side of the book from the best, on the book as it is BEFORE the record is applied:
a buy the bids while bid_px > p, a sell the asks while ask_px < p (helpers 0x86cc0 / 0x86dc0 = best level of a side,
0x86d60 = next level outward). Per level strictly better than p: x -= [0x158] (0.1); x < [0x160] (0.1) sets the flag.
So x = 1.0 - 0.1 * k, k = the number of own-side levels priced strictly better than the record, at most nine:
1.0 = at or through the best, 0.1 = nine or more levels deep.
The NaN default (K 17aa20) applies only when the book / ob pointer is null.
- slot 2: R.push(clk, x) into R+0x30 (R by side).
- slot 4: R.push(clk, x) into R+0x60 (R by side). An SH delete record is a cancel.

## Slot 3 (trade)
Inside the session tod windows: side BYTE rec+0x50 == 1 -> R2, 0xff -> R1; clk = trading clock;
tail call R+0x90 -> push(clk, 1.0) (K 17c3e0): a decayed trade count per side. Not read by slot 7.

## Slot 7 (one output)
Session tod gate on the slot-7 time (fmod 86400 + windows), 0 outside; clk = 0x132aa0(t).
If clk == [0x140]: out = [0x138] (cached).
Else [0x140] = clk and, decaying each counter to clk (v * 2^(-(clk - t_i) / hl), 0 past 20 half-lives, v when
clk <= t_i):
- S_sell = dec(R1+0x48) + dec(R1+0x78) (xmm3, 0xedf85..0xee00a)
- S_buy = dec(R2+0x48) + dec(R2+0x78) (xmm0, 0xee005..0xee072)
- out = (S_buy - S_sell) / (S_buy + S_sell) (0xee092) -> [0x138] and out[0]; NaN (0/0) -> 0.
So zzho = imbalance of decayed depth-weighted order + cancel activity, buy minus sell.

## PM quirks kept
- A cancel whose price is <= 0 (it did not find its order) is not walked: the constant 0.9 (K 0x17c3b0) is pushed
  (PM_QUIRKS 29; CRUCIBLE_ZZHO=cx1 pushes 1.0).
- The trade counters at +0x90 are pushed and never read (PM_QUIRKS 15).

## Open
1. The helper pairing: the first reading of slot 4 had side 1 start at 0x86cc0 (the best ASK in ZZBO.md) and walk the
   opposite side; the own-side count is what PM's pushes show (cancels push for push). Which helper is which side here
   is to be re-read.
2. "At most nine": a tenth level, as "subtract, then test x < 0.1" reads on paper, does not match PM.
3. New orders' pushes are not yet checked push for push against PM (cancels are).
4. Role of [0x150] = 1.0 (not used by slots 4 / 7).
5. Listing anchor for the side question: the side-0xff branch walks the bid map (0x86dc0(ob, 0)) and exits when p >= bid_px
   (0xedad1); the engine counts the record's own side, which matches PM's output. Re-read to reconcile.
