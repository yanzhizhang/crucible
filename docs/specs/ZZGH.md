# ZZGH (cte::TermZZGH): engine spec decoded from the runtime (output path, near-complete)

Sources: relay transcripts of 2026-11-30 (slot 7 0xe5200, rows 1-140 of 218, compact); earlier STATUS.md note
("zzgh.b = 25k + 5b + code, x = imbalance - [+0xf8]"). Trade-set state (slot 3) already ~97% / 93% in the engine.
Status: **partial**. Terms zzgh, zzgh2; the model uses zzgh.b and zzgh2.b.

## Slot 7 (output path)
1. w = DWORD [0x180] (bin width); m = round(clk / w), minus 1 while the current bin is less than half elapsed
   (clk < (w/2)-aligned threshold) — so only completed bins are used. m <= 0 → zero path.
2. Two binned series (samplers at [0x100] and [0x140], filled in slot 3 from trades) → 0x133ca0 extracts their last m bins.
   A = mean of series 1 over those bins, B = mean of series 2 (Σ / count; loops unrolled by 2).
3. Imbalance x = (A - B) / (A + B) (0 when either is 0 / NaN); y = x - [0xf8] (the cfg / prior offset).
4. y is classified against four thresholds: 0.6 (17bd50), 0.2 (17b3c8), -0.2 (17bd58), -0.6 (17bd60) into a code
   0..4 (y > 0.6 → one end, y <= -0.6 → the other; edx = 0..4 per band).
5. Composite (rows 161-215): out = T[code] + 25 · k + 5 · b, with K 17bd70 = 25.0 and 17bd68 = 5.0, where k and b are the
   codes of earlier bins (ebp / eax, kept from previous calls) and T a small table at [rdx] — i.e. a base-5 encoding of
   the last three bin codes ("25k + 5b + code" in STATUS.md), stored at out[0] / out[1].

## Open
1. Exact band → code direction (which end is 0) and table T; how k / b roll forward between bins (likely the previous
   two bins' codes). Check the 3-7% mismatch against code boundaries at exactly ±0.2 / ±0.6 (>= vs > matters).
2. Slot 12 (603 rows, end-of-day carry) — the k / b history may come from there.
