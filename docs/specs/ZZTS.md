# ZZTS (cte::TermZZTS)

Engine: research/engine/cpp/families/zzts.hpp. One term zzts: in-session buy trade notional against yesterday's
profile. One output (four in dump mode).

## Source
Slot 3 0x1174e0, slot 7 0x1176f0.
Bindings: cfg key zzts.dump -> BYTE [0x118] (dump mode); table [0x120] = the term's ptdata table (ZZTS samplerS);
field DWORD [0x128] = 0x136230(table, "q") (string ending at 0x17cf38, tail-shared).

## State
[0x100] BUY, [0x108] SELL, [0x110] TOT: notional accumulators, restarted at every output call.

## Slot 3 (per trade)
a = price rec+0x38 * qty rec+0x40; skip when a is NaN or a == 0.0 (K 17bd90 = 0).
[0x110] += a for every trade (no time gate: includes the 09:25 auction and post-close prints).
tod = (int(t) + 28800) mod 86400 + frac(t), t = rec+0x18 (local receive time). Inside a session window
[34199.99999, 41550] or [46799.99999, 54150]:
- side BYTE rec+0x50 == 1 -> [0x100] += a (buy-initiated notional)
- side BYTE rec+0x50 == 0xff -> [0x108] += a (sell-initiated notional)
- other side codes: nothing.
Outside the windows: only [0x110].

## Slot 7 (output)
Zero before the open. DWORD [0x12c] counts calls.
- Dump mode (BYTE [0x118]): out = ([0x100] - [0x108], [0x100], [0x108], [0x110]).
- Normal: seek table [0x120] to the row's local time, read field "q" (one seek, read twice: 0x117768..0x1177dd, so
  F1 = F2 = q). out = ([0x100] - q) / q, or 0 when q is 0 / NaN.
Both modes then zero [0x110] and [0x100..0x108]: BUY is the buy notional since the previous output call.

## PM quirks kept
PM_QUIRKS 9 (the accumulators are zeroed at every output call).

## Open
1. Slot 8 not read.
