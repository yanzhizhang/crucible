# ZZXO (cte::TermZZXO): output (partial)

Sources: relay 2026-11-30 (slot 7 0x12a1d0, rows 1-60 of 174). State exact in the engine (STATUS.md: 1.000 both days).
Status: **partial** for the output.
Slot 7: zero before the open. n = DWORD [0xf8] bins; the current bin index k = DWORD [0x160] (+1). If fewer than n bins
exist: dump flag BYTE [0x108] → out = -(n / 2) (a sentinel), else 0. Otherwise extract the last n bins of the binned
series at [0x140] (0x133ca0) and accumulate Σ x_i and Σ i · x_i (i = 1..n) — an OLS slope / trend of the binned series
over the last n bins.
Open: rows 61-174 (slope normalisation: by mean, by sd of residuals, or a t-stat).
