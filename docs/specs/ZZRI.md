# ZZRI (cte::TermZZRI): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 7 0x119c0 filtered rows 1-285 of 337). Status: **complete** (closure 2026-12-03 below; one caveat on 0x86cc0 / 0x86dc0). Two terms;
stateless (slot 7 only). Reads the full-depth price book misc::ob ([this+0x100] -> impl maps, as ZZWA).

## Slot 7
- Before the open: zeroed. Asks walked with the price > 1e-6 guard, bids with price < 1e6 (the misc::ob validity guards).
- 0x1441d0(price) followed by roundsd (mode 9) converts each level price to an integer tick index
  (price / tick size, rounded); best ask / best bid ticks and the level count per side (r13d / edx ints) are derived.
- Results written as small structs {ticks_ask, ticks_bid, ...} at [rax+0x10..0x28]; the first output pair is
  (A - B) / (A + B) style (rows 95-98: (x0 - x2) / (x2 + x3)).
- Map lookups 0x86d60 / 0x86cc0 / 0x86dc0 (misc::ob iterator helpers: next level, lower_bound by price) find the levels at a
  given tick distance; per side the price gap ratio (p_k - p_best) / p_best is computed (rows 196-198, 224-227).
Reading: depth-shape features in tick space: how many price levels / how wide the book is within K ticks on each side, and
their imbalance.

## Helper 0x1441d0 (first rows)
Walks a list of level / order nodes (rsi), accumulating sum  int(node+0x20) * x with x from the node pair +0x28 / +0x30
(string keys "s" 17656f / 17725fd used to pick fields): a count-weighted sum per node list; the result is rounded
(roundsd mode 9) by the caller, i.e. it returns an integer-valued level statistic (e.g. order count or tick distance).

## 97 listings 2026-12-02 (slot 7 0x1119d0, 339 instr; helper 0x1441d0)
- cfg keys: type, dir (zzri, zzri2). Six outputs a..f; clk <= 0 -> all 0 (0x111b88).
- Path at 0x111b21: A = floor(0x1441d0(this, ask-side node)), B = floor(0x1441d0(this, bid-side node)) (roundsd imm 9 =
  floor, then cvttsd2si); out = (0, 0, A, B, 0, f) with **f = (B - A) / (A + B)**.
- 0x1441d0 walks a std::map (Rb-tree increment / decrement), per entry weight w = int [node+0x20]; compares the entry's
  key string with 's' (17656f) / 'ns' (1772fd) (format '%Qns' at 1772fb) and accumulates w * log1p([node+0x48]);
  returns floor(sum w*f / sum w). K 1771c8 = 1.0, 176490 = 1e-6 / 176488 = 1e6 (book price guards).
- Other paths (0x111e18.., 0x111ef2..) walk the book with 0x86d60 (next level) and call 0x1441d0 per level; these feed
  a / b (zzri2.a).

## Open
1. Which map 0x1441d0 walks (the order queue of a level?) and what [node+0x48] is; the selection by cfg dir between
   the paths; the exact a / b formulas (zzri2.a). Model uses zzri.f, zzri2.a, zzri2.f.

## Closure 2026-12-03 (97 listings: 0x1441d0 full, slot 7 0x111c50..0x111e5d)
cfg: dir = "s" | "ns" (std::string at this+0x100; anything else -> error path). zzri / zzri2 differ only in dir.
### 0x1441d0(this, L0) -- weighted mean depth level, 1-based
Walks the price levels of ONE side starting at the touch level L0 and moving away from the touch: bid side (level BYTE
+0x24 == 1) by _Rb_tree_decrement down to the leftmost, ask side by _Rb_tree_increment to the header. Level i = 1, 2, ...
gets weight  w_i = int order count [level+0x20]  if dir == "ns",   w_i = log1p(level qty [level+0x08])  if dir == "s".
Returns floor(sum_i w_i * i / sum_i w_i) (roundsd 9), or 0 when sum w == 0. (Level object: +0x08 qty, +0x20 int count,
+0x24 side byte, +0x28 its map node, +0x30 the map.)
### Slot 7 (clk <= 0 -> all 0)
Find the first VALID ask level and bid level from the touch (skip price <= 1e-6 / >= 1e6, stepping with 0x86d60).
A = floor(0x1441d0(ask L0)), B = floor(0x1441d0(bid L0)) (cvttsd2si to int).
If A > 0: a = (p_ask[A-1] - p_ask_best) / p_ask_best, p_ask[A-1] = the ask level at index A-1 from the best (0x86cc0 on
  the ask map, reference = best ask price); if B > 0: b = (p_bid[B-1] - p_bid_best) / p_bid_best (0x86dc0 on the bid map).
out = (a, b, A, B, 0, f) with f = (B - A) / (A + B) (0 when A + B == 0). If A <= 0 or B <= 0 or the indexed level is
missing, the fallback store block writes a / b as 0 (out[1] = 0, out[4] = 0) with c = A, d = B, f as above.
Model: zzri.f, zzri2.a, zzri2.f. Caveat: 0x86cc0 / 0x86dc0 are read as "level at index k from the best"; if a pre-built
engine check disagrees, try "the level at k ticks from the best" (same call shape with the best price as reference).
CONFIRMED (97 listing 0x86cc0..0x86e52, 2026-12-03, facts): 0x86cc0(ob, k) and 0x86dc0(ob, k) return the level at INDEX k from
the best, counted by tree steps, not by price ticks: k < 0 -> 0 (null); k >= map size ([map+0x28]) -> 0; start = the map's best
node ([map+0x38]); step k times with _Rb_tree_decrement when the level's side byte [+0x24] == 1, _Rb_tree_increment otherwise
(ebp counter vs k). 0x86cc0 uses map [ob+0xf8], 0x86dc0 uses map [ob+0x100]. So p_ask[A-1] / p_bid[B-1] = the (A-1)-th / (B-1)-th
level by count from the best (the "k ticks" alternative is ruled out). The fallback (A <= 0, B <= 0, or k >= size) writes 0.
REFERENCE READ (97, 2026-12-03, slot 7 0x111a59..0x111d7b, facts): ask touch level rbp (map +0xf8), bid touch level r15 (map +0x100,
0x111a59..0x111a70, first valid level). xmm2 = best ASK price [rbp] (0x111af0), xmm1 = best BID price [r15] (0x111afe); compute path only
if both > 0 and ask > bid (0x111b0f ja 0x111ca0), saved [rsp+0x8] = ask, [rsp+0x18] = bid.
  a = (p_ask[A-1] - best_bid) / best_bid   (0x86cc0 ask level by index; 0x111cf8 subsd / 0x111d00 divsd with the saved BID)
  b = (p_bid[B-1] - best_ask) / best_ask   (0x86dc0 bid level by index; 0x111d74 subsd / 0x111d7b divsd with the saved ASK)
i.e. each is referenced to the OTHER side's best (now read, not fitted). Crossed / one-sided -> the fallback block (a = b = 0).
