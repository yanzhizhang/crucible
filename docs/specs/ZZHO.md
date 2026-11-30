# ZZHO (cte::TermZZHO): engine spec decoded from the runtime (near-complete)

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

## Slot 7 (rows 1-125, decoded)
Trading clock t (if t changed since [0x140]: stored). Each per-side object (R1 = [0x108] for side 0xff, R2 = [0x120] for
side 1) holds two decayed accumulators (value at +0x48 with time +0x50 / hl +0x38, and +0x78 with time +0x80 /
hl +0x68): each is decayed to now, v · exp(-ln2 · (t - t_i) / hl) (0 past 20 half-lives).
- S_side = decayed(+0x48) + decayed(+0x78) per object (rows 70-95: aggressive-flag sum plus total count, or numerator /
  denominator pair).
- out = (S1 - S2) / (S1 + S2) stored at [0x138] and written as the output (0 / NaN-guarded).
Reading: time-decayed imbalance between the two sides' aggressive-order activity.

## Open
1. Slots 3 / 4 (fills / cancels) effect on the accumulators; whether +0x48 / +0x78 are numerator / denominator (then
   S = ratio) or two activity sums (then S = sum) — rows 70-95 add them.
2. cfg meaning of [0x158] / [0x160].
