# ZZSF (cte::TermZZSF): engine spec decoded from the runtime (partial)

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

## Open
1. Rows 141-325 (the side-1 branch, empty-book paths) and slot 7 (204 rows): outputs c / d (expected: the two side EMAs and
   their difference / ratio).
