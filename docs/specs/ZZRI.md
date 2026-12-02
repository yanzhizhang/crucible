# ZZRI (cte::TermZZRI): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 7 0x119c0 filtered rows 1-285 of 337). Status: **partial**. Two terms;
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
