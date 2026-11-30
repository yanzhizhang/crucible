# ZZTS (cte::TermZZTS): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x1176f0, 52 rows); slots 3 / 8 not paged. Status: **partial**.
Slot 7: DWORD [0x12c] counts calls.
- dump mode (BYTE [0x118]): out = ([0x100] - [0x108], [0x100], [0x108], [0x110]); then [0x110] and [0x100..0x108] are
  zeroed (per-interval accumulators).
- normal: seek table [0x120] to t, read field DWORD [0x128] twice (F1, F2: current row and its reference / previous row);
  out = ([0x100] - F1) / F2, or 0 when F2 is 0 / NaN.
Slot 3 (per trade): a = rec+0x38 · rec+0x40 (price · qty; skipped when NaN / equal to K 17bd90). Always [0x110] += a
(timed: local seconds of day must be inside the session; the 5-s guard bands decide which accumulator):
- trades in the opening auction window (before 09:30 + 5 s): [0x108] += a
- trades in the closing window (from 14:57 / last 4 s band): [0x100] += a
So [0x100] - [0x108] = closing-call minus opening-call notional; normal mode compares [0x100] with a table prior.
Open: the exact window bounds (17a998 / 17a9a0 / 17a9a8 / 17a9b0 as seconds of day) and the table / field names.
