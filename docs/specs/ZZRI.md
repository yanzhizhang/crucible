# ZZRI (cte::TermZZRI)

Engine: research/engine/cpp/families/zzri.hpp. Two terms (zzri, zzri2), outputs a..f; stateless (slot 7 only).
Model uses zzri.f, zzri2.a, zzri2.f. Weighted mean depth level of each side of the full-depth book.

## Source
Slot 7 0x1119d0 (0x111a59..0x111e5d), helper 0x1441d0, level-by-index 0x86cc0 / 0x86dc0 (0x86cc0..0x86e52),
next level 0x86d60. Book = misc::ob full-depth price book ([this+0x100] -> impl maps, as ZZWA).
Constants: K 1771c8 = 1.0, 176490 = 1e-6 / 176488 = 1e6 (book price guards).

## Config
cfg keys: type, dir. dir = "s" | "ns" (std::string at this+0x100; string 's' 17656f, 'ns' 1772fd; anything else ->
error path). zzri / zzri2 differ only in dir: zzri weights by log1p(qty) ("s"), zzri2 by order count ("ns").

## 0x1441d0(this, L0): weighted mean depth level, 1-based
Walks the price levels of one side from the touch level L0 away from the touch: bid side (level BYTE +0x24 == 1) by
_Rb_tree_decrement down to the leftmost; ask side by _Rb_tree_increment to the header. Level i = 1, 2, ... gets weight
w_i = int order count [level+0x20] if dir == "ns"; w_i = log1p(level qty [level+0x08]) if dir == "s".
Returns floor(sum_i w_i * i / sum_i w_i) (roundsd 9), or 0 when sum w == 0.
Level object: +0x08 qty, +0x20 int count, +0x24 side byte, +0x28 its map node, +0x30 the map.

## 0x86cc0 / 0x86dc0 (ob, k): level at index k from the best
Counted by tree steps, not by price ticks. k < 0 -> 0 (null); k >= map size ([map+0x28]) -> 0. Start = the map's best
node ([map+0x38]); step k times with _Rb_tree_decrement when the level's side byte [+0x24] == 1, _Rb_tree_increment
otherwise. 0x86cc0 uses map [ob+0xf8] (asks), 0x86dc0 uses map [ob+0x100] (bids).

## Slot 7 (six outputs a..f)
clk <= 0 -> all 0 (0x111b88).
1. Ask touch level rbp (map +0xf8) and bid touch level r15 (map +0x100) = the first valid level from the touch (skip
   price <= 1e-6 / >= 1e6, stepping with 0x86d60; 0x111a59..0x111a70).
2. best ask = [rbp] (0x111af0), best bid = [r15] (0x111afe). a / b are computed only if both > 0 and ask > bid
   (0x111b0f ja 0x111ca0); saved [rsp+0x8] = ask, [rsp+0x18] = bid.
3. A = floor(0x1441d0(ask L0)), B = floor(0x1441d0(bid L0)) (cvttsd2si to int).
4. If A > 0: a = (p_ask[A-1] - best_bid) / best_bid (0x86cc0; subsd 0x111cf8 / divsd 0x111d00 with the saved bid).
   If B > 0: b = (p_bid[B-1] - best_ask) / best_ask (0x86dc0; subsd 0x111d74 / divsd 0x111d7b with the saved ask).
   Each is referenced to the other side's best.
5. out = (a, b, A, B, 0, f) with f = (B - A) / (A + B) (0 when A + B == 0).
Fallback (A <= 0, B <= 0, k >= map size, crossed or one-sided book): a = b = 0, c = A, d = B, f as above.

## Open
None.
