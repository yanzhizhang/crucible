# ZZTS (cte::TermZZTS): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x1176f0, 52 rows); slots 3 / 8 not paged. Status: **partial**.
Slot 7: DWORD [0x12c] counts calls.
- dump mode (BYTE [0x118]): out = ([0x100] - [0x108], [0x100], [0x108], [0x110]); then [0x110] and [0x100..0x108] are
  zeroed (per-interval accumulators).
- normal: seek table [0x120] to t, read field DWORD [0x128] twice (F1, F2: current row and its reference / previous row);
  out = ([0x100] - F1) / F2, or 0 when F2 is 0 / NaN.
Open: slot 3 (trade accumulators [0x100] / [0x108] / [0x110]) and the table / field names.
