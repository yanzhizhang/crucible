# ZZJA (cte::TermZZJA): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xf0e10, 75 rows); slot 5 (69 rows) not paged. Status: **partial** (output decoded).
Slot 7: zero before the open (unless BYTE [0x144]). k = round(clk / 6) + 15 (6-second bins, K 17af80 = 6; offset 15);
k must be <= 256. v = H[k] from the vector [0x110] (a per-6-s-bin reference profile, e.g. yesterday's cumulative volume
curve; NaN / 0 → output skipped). out = ssqrt([0x128] / v · [0x130]) — signed square root (negative → -sqrt|x|, NaN
→ libm sqrt path) of today's running value [0x128] relative to the profile at the bin 90 s ahead, times a scale [0x130].
Slot 5 (snapshot): inside the session (5-s guard bands; pre-open if BYTE [0x144], post if [0x145]) it only stores
[0x128] = rec+0x30 (a cumulative snapshot field: day-to-date volume or turnover). So out = ssqrt(cum_now / H[k+15] ·
[0x130]): today's cumulative volume vs a 6-second-bin reference curve H, 90 s ahead.
Open: H (vector [0x110], from the ctor / ptdata: yesterday's or an average day's cumulative curve) and scale [0x130].
