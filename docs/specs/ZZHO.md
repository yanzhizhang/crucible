# ZZHO (cte::TermZZHO): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 2 0xedba0, first ~140 of 178 rows, compact). Slots 3 (58), 4 (193),
7 (181) not paged. Status: **partial**. Terms zzho, zzho2 (one output each in the model).

## Slot 2 (per order record; session windows)
side = BYTE rec+0x41 (1 / 0xff), order price p = rec+0x30. For the opposite side of the full-depth book (misc::ob,
[this+0xf8] → impl; 0x86dc0 / 0x86cc0 = best level of each map, 0x86d60 = next level):
- walk levels from the best price while the level price is within [0x158] .. [0x158] + [0x160] of it (cfg tick / band
  parameters) and compare with p; flag BYTE [0x168] = 1 when p reaches such a level (the order is marketable / crosses into
  the band of resting liquidity);
- then push (clk, flag-derived value) into the per-side rolling object: side 1 → [0x120], side 0xff → [0x108]
  (virtual push, as ZZUC's R objects).
Reading: per-side share (or rate) of incoming orders that are aggressive relative to the opposite touch.

## Open
1. Slots 3 / 4 (trade / cancel hooks) and slot 7 (181 rows): how fills and cancels adjust the objects, and the output formula
   (expected: imbalance of the two sides' rates).
2. cfg meaning of [0x158] / [0x160].
