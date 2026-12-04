# ZZXO (cte::TermZZXO)

Status: complete. State exact in the engine (STATUS.md: 1.000 both days).

Source: slot 7 0x12a1d0; bins 0x133d50; window copy 0x133ca0.

## Bins (0x133d50)
k = floor(t / w); a bin holds the last value pushed into it; skipped bins are forward-filled with the previous value.

## Slot 7 (output)
- Clock: u = fmod(t, 86400) (UTC seconds of day), lunch-free with 5400 / 12600 / 18000; clk <= 0 -> out = 0.
- n = DWORD [0xf8] (cfg blen bins), k = DWORD [0x160] (current bin).
- If k + 1 < n: dump flag BYTE [0x108] set -> sentinel -(n / 2) (integer division, negated with the sign mask
  17aa30); else the window is completed with yesterday's tail ([0x110], carried across days) followed by today's bins
  ([0x168]).
- Otherwise W = bins [k + 1 - n, k + 1) of the series at [0x140] (0x133ca0(dst, B, end, start) copies bins
  [start, end) by index).
- S0 = sum x_i, S1 = sum i * x_i for i = 1..n; out = -(S1 / S0): minus the x-weighted mean bin index of the window
  (the "centre of mass" in time of the binned quantity).
- S0 == 0: out = -0.0 (the low 8 bytes of the sign mask 17aa30), not +0.0.

## Open
None.
