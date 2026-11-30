# ZZGH (cte::TermZZGH): engine spec decoded from the runtime (output path, partial)

Sources: relay transcripts of 2026-11-30 (slot 7 0xe5200, rows 1-140 of 218, compact); earlier STATUS.md note
("zzgh.b = 25k + 5b + code, x = imbalance - [+0xf8]"). Trade-set state (slot 3) already ~97% / 93% in the engine.
Status: **partial**. Terms zzgh, zzgh2; the model uses zzgh.b and zzgh2.b.

## Slot 7 (output path)
1. w = DWORD [0x180] (bin width); m = round(clk / w), minus 1 while the current bin is less than half elapsed
   (clk < (w/2)-aligned threshold) — so only completed bins are used. m <= 0 → zero path.
2. Two binned series (samplers at [0x100] and [0x140], filled in slot 3 from trades) → 0x133ca0 extracts their last m bins.
   A = mean of series 1 over those bins, B = mean of series 2 (Σ / count; loops unrolled by 2).
3. Imbalance x = (A - B) / (A + B) (0 when either is 0 / NaN); y = x - [0xf8] (the cfg / prior offset).
4. y is classified against four thresholds (K at 0x9690c / 0x95f76 / 0x968f8 / 0x968f2 relative: constants in 17b…/17c…)
   into a code 0..4 (edx = 3 shown for one band), which feeds the "25k + 5b + code" composite of the STATUS note.

## Open
1. Rows 141-218: the threshold values (read the four constants as doubles) and the composite formula, i.e. what k and b are
   (likely codes from earlier bins / the other series), to close the remaining 3-7% mismatch.
2. Slot 12 (603 rows, end-of-day carry) — the k / b history may come from there.
