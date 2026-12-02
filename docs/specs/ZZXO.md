# ZZXO (cte::TermZZXO): output (partial)

Sources: relay 2026-11-30 (slot 7 0x12a1d0, rows 1-60 of 174). State exact in the engine (STATUS.md: 1.000 both days).
Status: **complete** (97 listings 2026-12-02, slot 7 0x12a1d0, 175 instr).
Slot 7: zero before the open. n = DWORD [0xf8] bins; the current bin index k = DWORD [0x160] (+1). If fewer than n bins
exist: dump flag BYTE [0x108] -> out = -(n / 2) (a sentinel), else 0. Otherwise extract the last n bins of the binned
series at [0x140] (0x133ca0) and accumulate sum  x_i and sum  i * x_i (i = 1..n) -- an OLS slope / trend of the binned series
over the last n bins.
Rows 61-174: out = -(sum _i i * x_i) / (sum _i x_i) -- minus the x-weighted mean bin index of the window (the "centre of
mass" in time of the binned quantity; NaN / zero sum -> 0). When today has fewer than n bins, the window is completed with
the tail of yesterday's series ([0x110], carried across days) followed by today's bins ([0x168]); the sentinel -(n/2)
is the value for an empty / flat window. Status: **spec** for the output.

## Confirmed 2026-12-02 (97 listings)
- Clock: u = fmod(t, 86400) (UTC seconds of day), lunch-free with 5400 / 12600 / 18000; clk <= 0 -> out = 0.
- n = DWORD [0xf8] (cfg blen bins), k = DWORD [0x160] (current bin); if k + 1 < n: BYTE [0x108] set -> sentinel
  -(n / 2) (n / 2 by integer division, negated with the sign mask 17aa30); else the window is completed with
  yesterday's tail ([0x110]) followed by today's bins ([0x168]).
- Otherwise W = bins [k + 1 - n, k + 1) of the series at [0x140] (0x133ca0(dst, B, end, start) copies bins
  [start, end) by index); S0 = sum x_i, S1 = sum i * x_i for i = 1..n; out = -(S1 / S0).
- S0 == 0: out = -0.0 (the low 8 bytes of the sign mask 17aa30), not +0.0.
- Bins (0x133d50): k = floor(t / w); a bin holds the LAST value pushed into it; skipped bins are forward-filled with
  the previous value.
No open items.
