# ZZRI (cte::TermZZRI): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 7 0x119c0 filtered rows 1-285 of 337). Status: **partial**. Two terms;
stateless (slot 7 only). Reads the full-depth price book misc::ob ([this+0x100] → impl maps, as ZZWA).

## Slot 7
- Before the open: zeroed. Asks walked with the price > 1e-6 guard, bids with price < 1e6 (the misc::ob validity guards).
- 0x1441d0(price) followed by roundsd (mode 9) converts each level price to an integer tick index
  (price / tick size, rounded); best ask / best bid ticks and the level count per side (r13d / edx ints) are derived.
- Results written as small structs {ticks_ask, ticks_bid, …} at [rax+0x10..0x28]; the first output pair is
  (A - B) / (A + B) style (rows 95-98: (x0 - x2) / (x2 + x3)).
- Map lookups 0x86d60 / 0x86cc0 / 0x86dc0 (misc::ob iterator helpers: next level, lower_bound by price) find the levels at a
  given tick distance; per side the price gap ratio (p_k - p_best) / p_best is computed (rows 196-198, 224-227).
Reading: depth-shape features in tick space: how many price levels / how wide the book is within K ticks on each side, and
their imbalance.

## Helper 0x1441d0 (first rows)
Walks a list of level / order nodes (rsi), accumulating Σ int(node+0x20) · x with x from the node pair +0x28 / +0x30
(string keys "s" 17656f / 17725fd used to pick fields): a count-weighted sum per node list; the result is rounded
(roundsd mode 9) by the caller, i.e. it returns an integer-valued level statistic (e.g. order count or tick distance).

## Open
1. 0x1441d0 in full (which field "s" selects), the K tick distances (code constants vs cfg), and the exact output list
   (rows 285-337).
2. Which output letters the model uses (zzri*.?) to prioritise the remaining rows.
