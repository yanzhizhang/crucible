# ZZTS (cte::TermZZTS): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x1176f0, 52 rows); slots 3 / 8 not paged. Status: **complete** for slot 3 / bindings (2026-12-03); slot 7 as decoded above.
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

## Slot 3 exact and bindings (97 listing 2026-12-03, slot 3 0x1174e0, 72 instr) -- supersedes the "opening / closing" reading
a = price rec+0x38 * qty rec+0x40; skip when a is NaN or a == 0.0 (K 17bd90 = 0).
[0x110] += a for EVERY trade (no time gate: includes the 09:25 auction and post-close prints).
tod = (int(t) + 28800) mod 86400 + frac(t), t = rec+0x18 (local receive time). Inside a session window
[34199.99999, 41550] or [46799.99999, 54150]:
  side BYTE rec+0x50 == 1    -> [0x100] += a   (buy-initiated notional)
  side BYTE rec+0x50 == 0xff -> [0x108] += a   (sell-initiated notional)
  other side codes: nothing.  Outside the windows: only [0x110].
So [0x100] - [0x108] = buy minus sell notional in session; [0x110] = all traded notional (with auctions).
Bindings: cfg key zzts.dump -> BYTE [0x118] (dump mode); table [0x120] = the term's ptdata table (ZZTS samplerS);
field DWORD [0x128] = 0x136230(table, "q") (string ending at 0x17cf38, tail-shared).
Slot 7 normal mode reads field "q" at the current row (F1) and the reference row (F2): out = ([0x100] - F1) / F2.
