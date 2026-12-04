# ZZTS (cte::TermZZTS)

Status: complete for slot 3, slot 7 and the bindings.

Source: slot 3 0x1174e0, slot 7 0x1176f0.
Bindings: cfg key zzts.dump -> BYTE [0x118] (dump mode); table [0x120] = the term's ptdata table (ZZTS samplerS);
field DWORD [0x128] = 0x136230(table, "q") (string ending at 0x17cf38, tail-shared).

## Slot 3 (per trade)
a = price rec+0x38 * qty rec+0x40; skip when a is NaN or a == 0.0 (K 17bd90 = 0).
[0x110] += a for every trade (no time gate: includes the 09:25 auction and post-close prints).
tod = (int(t) + 28800) mod 86400 + frac(t), t = rec+0x18 (local receive time). Inside a session window
[34199.99999, 41550] or [46799.99999, 54150]:
- side BYTE rec+0x50 == 1 -> [0x100] += a (buy-initiated notional)
- side BYTE rec+0x50 == 0xff -> [0x108] += a (sell-initiated notional)
- other side codes: nothing.
Outside the windows: only [0x110].
So [0x100] - [0x108] = buy minus sell notional in session; [0x110] = all traded notional (with auctions).

## Slot 7 (output)
DWORD [0x12c] counts calls.
- Dump mode (BYTE [0x118]): out = ([0x100] - [0x108], [0x100], [0x108], [0x110]); then [0x110] and [0x100..0x108] are
  zeroed (per-interval accumulators).
- Normal: seek table [0x120] to t, read field "q" twice: F1 at the current row, F2 at the reference row.
  out = ([0x100] - F1) / F2, or 0 when F2 is 0 / NaN.

## Open
1. Slot 8 not read.
