# ZZHK (cte::TermZZHK): skeleton

Sources: relay 2026-11-30 (slot 7 0xecac0, rows 1-70 of 567). Status: **partial**. One term (one model column).
Slot 7 only (stateless): before the open → 0. Walks the full-depth book (misc::ob, [this+0xf8]) on both sides with
0x89dc0 and three lambdas (invokers 0xed470 / 0xed5b0 / 0xed510) that fill per-side result structs on the stack
(levels, quantities, counts), then combines them (rows 70-567, not read).
Rows 70-532 (arithmetic view):
- Per side, the walk accumulates level sums on the stack: S8 / S10 / S18 / S20 / S28 (qty and count sums of each side
  within the band [best, best ± [0x100]]), tracking the max level qty (maxsd).
- Outputs (each NaN-guarded):
  out[0] = (S8 - S10) / (S8 + S10); out[1] = (S18 - S20) / (S18 + S20);
  out[2] = log(ratio of two level values), out[3] = log(…) (libm log at rows 372 / 395);
  out[4] = (S10 - S18) / (S10 + S18); out[5] = (S20 - S8) / (S20 + S8)  (cross-pair imbalances).
- Then two Emas are pushed with integer counts (Ema@0x108 ← r12d, Ema@0x138 ← ebp: e.g. level counts per side) and
  plt 0x1bd30 is applied to their means ([0x150]/[0x148], [0x120]/[0x118]) for further outputs.
Callbacks 0xed5b0 / 0xed640 (one per side): per walked level, count += 1 and append level+0x08 (qty) and level+0x00
(price) to two per-side vectors; the sums S8..S28 are then taken over those vectors.
Status: **partial** — output shapes known; which sums are qty vs count and the plt 0x1bd30 function open.

## Formula-first block (97 listing 2026-12-03, slot 7 0xecac0 rows 440-567 + store survey)
plt 0x1bd30 = round (symbolised in the 97 listing). cfg: zzhk.hl (both Emas), zzhk.lvlId (band / depth -> [0x100]).
Model column zzhk = out[0] (the term's first output; out[1..5] are stored at out+0x08..+0x28 and unused by the model).
OUTPUT: zzhk = (S8 - S10) / (S8 + S10)  (NaN / DBL_MAX -> 0), S8 / S10 = the bid-side / ask-side level sums (per-level qty,
  level+0x08, appended by callbacks 0xed5b0 / 0xed640; side order bid-first per the book walk -- verify sign).
STATE (stateful despite the "stateless" note above): per call the book walk counts levels per side within the band
  (r12d, ebp); Ema@0x108.push(clk, (double)r12d), Ema@0x138.push(clk, (double)ebp) (0x1329d0); then
  n1 = (int)round([0x150] / [0x148]), n2 = (int)round([0x120] / [0x118]) (EMA means of the level counts, rounded;
  weight 0 -> 0) and the sums S8..S28 are taken over the first n levels of each side (jump back to 0xecdbf / 0xed36b).
  So the depth used adapts to the EMA of the visible level count.
OPEN (not chased): the exact pairing n1 <-> side, S18 / S20 (counts or notional), whether the band test uses [0x100] in
  price ticks or levels, out[0] store row (stored without offset).
INPUTS: runtime-only (full-depth order book; cfg hl, lvlId).
