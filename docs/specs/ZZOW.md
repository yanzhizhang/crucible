# ZZOW (cte::TermZZOW)

Status: complete.

Source: slot 5 0xff310, slot 7 0xfdd30, ctor 0xfeb9b..0xfed66. PLT 0x1bc20 = log1p (R_X86_64_JUMP_SLOT
log1p@GLIBC_2.2.5, GOT 0x1b7610). cfg keys: 'ls', 'hl' (-> [0x150]), 'dir', 'name'.

## Constructor
- [this+0xf8] = dynamic_cast<misc::hob::lvlPlain*>(misc::hob::IOb*) (0xfeb9b..0xfebb3; typeinfo 0x1b52c8 =
  N4misc3hob8lvlPlainE, source 0x1b5208 = N4misc3hob3IObE).
- WORD [0x158] = 0 (0xfec1c); then BYTE [0x158] = (cfg 'dir' == "s") (string at 0x17656f = "s", sete).
  so the two terms run in different modes, set by their cfg 'dir' (values on 97).

## Book (misc::hob::lvlPlain)
Vtable 0x1b1b68, update method 0x84120. Per book record entry r12 (stride 0x20, from [impl+0xf0]+0xd8..0xe0): side
byte [r12+8] == 1 (BUY) -> 0x84407 -> level vector +0x28 (binary search descending); otherwise (SELL) -> level vector
+0x10 (ascending). So +0x10 = ASK levels, +0x28 = BID levels, best first.
Level element 0x30 bytes: +0x00 price, +0x08 qty, +0x10 int order count.

## Slot 5 (snapshot)
Copies both sides' level vectors into two temporaries. V_A = +0x10 = asks, V_B = +0x28 = bids, in book order (i = 1 is
the best level).
Mode BYTE [0x158]:
- 0: S = sum_{i=1..n} count_i / i (cvtsi2sd of level+0x10)
- 1: S = sum_{i=1..n} log1p(qty_i) / i (level+8)
x = (S_B - S_A) / (S_A + S_B) = (S_bid - S_ask) / (S_bid + S_ask); Ema@0x128.push(clk, x) (tail 0x1329d0).
A side with no levels skips its loop (S = 0), so one empty side gives x = +-1. Both empty -> 0/0 = NaN, which 0x1329d0
sends to its NaN branch 0x132a98.
Another path (ff905..ff91b) pushes x = 0 into Ema@0x128 (the pre-open / empty-book branch).

## Slot 7 (output)
Zero before the open. out = [0x140] / [0x138] (Ema mean; 0 when the weight is 0).
Reading: EMA of a depth-weighted (1 / level) order-count or log-qty imbalance, positive when the bid side is heavier.

## Open
1. What the Ema does with a NaN push (branch 0x132a98, not read).
