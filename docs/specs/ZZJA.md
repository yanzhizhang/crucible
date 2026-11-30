# ZZJA (cte::TermZZJA): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xf0e10, 75 rows); slot 5 (69 rows) not paged. Status: **partial** (output decoded).
Slot 7: zero before the open (unless BYTE [0x144]). k = round(clk / 6) + 15 (6-second bins, K 17af80 = 6; offset 15);
k must be <= 256. v = H[k] from the vector [0x110] (a per-6-s-bin reference profile, e.g. yesterday's cumulative volume
curve; NaN / 0 → output skipped). out = ssqrt([0x128] / v · [0x130]) — signed square root (negative → -sqrt|x|, NaN
→ libm sqrt path) of today's running value [0x128] relative to the profile at the bin 90 s ahead, times a scale [0x130].
Open: what H holds (slot 5 / ctor; ptdata?) and [0x128] / [0x130].
