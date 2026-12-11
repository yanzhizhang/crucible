# ZZOW (cte::TermZZOW)

Engine: research/engine/cpp/families/zzko.hpp (shared with ZZKO). Terms zzow, zzow2; one output each.
cfg keys: 'hl' (-> [0x150]), 'dir', 'ls', 'name'. The engine does not use 'ls'.

## Source
Slot 5 0xff310, slot 7 0xfdd30, ctor 0xfeb9b..0xfed66. PLT 0x1bc20 = log1p (R_X86_64_JUMP_SLOT log1p@GLIBC_2.2.5,
GOT 0x1b7610).

## Constructor
- [this+0xf8] = dynamic_cast<misc::hob::lvlPlain*>(misc::hob::IOb*) (0xfeb9b..0xfebb3; typeinfo 0x1b52c8 =
  N4misc3hob8lvlPlainE, source 0x1b5208 = N4misc3hob3IObE).
- WORD [0x158] = 0 (0xfec1c); then BYTE [0x158] = (cfg 'dir' == "s") (string at 0x17656f = "s", sete;
  0xfed1f..0xfed66). zzow runs mode 1, zzow2 mode 0.

## Book (misc::hob::lvlPlain)
Vtable 0x1b1b68, update method 0x84120. Per book record entry r12 (stride 0x20, from [impl+0xf0]+0xd8..0xe0): side
byte [r12+8] == 1 (BUY) -> 0x84407 -> level vector +0x28 (binary search descending); otherwise (SELL) -> level vector
+0x10 (ascending). So +0x10 = ASK levels, +0x28 = BID levels, best first.
Level element 0x30 bytes: +0x00 price, +0x08 qty, +0x10 int order count.

## Slot 5 (snapshot; session windows, trading clock > 0)
Copies both sides' level vectors into two temporaries. V_A = +0x10 = asks, V_B = +0x28 = bids, in book order (i = 1 is
the best level), all levels.
Mode BYTE [0x158]:
- 0: S = sum_i count_i / i (cvtsi2sd of level+0x10)
- 1: S = sum_i log1p(qty_i) / i (level+8)
x = (S_bid - S_ask) / (S_bid + S_ask); Ema@0x128.push(clk, x) (tail 0x1329d0).
A side with no levels skips its loop (S = 0), so one empty side gives x = +-1.

## Slot 7 (output)
Zero before the open. out = [0x140] / [0x138] (Ema mean; 0 when the weight is 0).

## Open
1. Both sides empty -> x = 0 / 0 = NaN, which 0x1329d0 sends to its NaN branch 0x132a98 (not read). The engine pushes
   the NaN through its ordinary update.
2. Another path (ff905..ff91b) pushes x = 0 into Ema@0x128 (the pre-open / empty-book branch); not in the engine.
