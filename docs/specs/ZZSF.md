# ZZSF (cte::TermZZSF): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 4 0x10fdb0 rows 1-140 of 325, compact). Slot 7 (204) not paged.
Status: **partial**. One term; the model uses zzsf.c and zzsf.d.

## Slot 4 (per cancel record; session windows; pre-open only if BYTE [0x228])
Only for cancels whose book-side order record has state BYTE == 2 (r13 = impl+0xf0 → order status) and a valid order.
side = BYTE rec+0x50; p = the cancelled order's price (order node +0x10).
- Best price of the reference side from misc::ob (full-depth book [this+0xf8]): map impl+0xf8 / +0x100 cached best
  node (+0x40) or 0x86d60 (next level) when the cached level is empty (qty == 0, NaN-guarded).
- side 0xff: d = (p - best) / best via helper 0x89a50 (best of the relevant map), then Ema@0x168.push(clk, d)
  (shared Ema, half-life = cfg hl);
- side 1: the mirrored branch (0x1101f0) with the other map, pushing into the second Ema.
Reading: EMA of how far from the touch (in relative price) cancelled orders were resting, per side.

## Slot 7 (outputs; rows 1-201 filtered)
Four Ema objects (means [0x150]/[0x148], [0x180]/[0x178], [0x1b0]/[0x1a8], [0x1e8]/[0x1e0] …), each read as
value / weight and decayed to now (exp(-ln2 · dt / hl), 0 past 20 half-lives):
- out[0] = A1 (side 0xff cancel distance), out[1] = B1 (side 1), out[2]..: further per-side Emas (e.g. cancel counts /
  sizes),
- out[c] = (A - B) / (A + B) of a side pair (rows 115-126), out[d] = the same for the second pair; NaN → 0.
Model columns c / d are thus side imbalances of the cancel-distance EMAs (and of the second pair).

## Open
1. Which Ema pair feeds c vs d (rows 26-71 register mapping) and slot 4 rows 141-325 (side-1 branch).
