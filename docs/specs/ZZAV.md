# ZZAV (cte::TermZZAV)

Status: spec.
Source: slot 2 0xca5a0 (0xca5be..0xca790), slot 7 0xcb900. Terms zzav, zzav2 (one output each, both model columns).
cfg keys: zzav.fxs (-> [0xf8]), zzav.hl (zzav2 the same).

## Slot 2 (per order record)
t = rec+0x18 (the local receive time). Session tod windows [34199.99999, 41550] and [46799.99999, 54150]
(K 17a998 / 9a0 / 9a8 / 9b0); clk = lunch-free trading clock.
r = fmod(t, 60.0) (K 17af80). If fxs ([0xf8]) < r: [0x108] = [0x110] = 0 and return (nothing pushed): the
"first fxs seconds of each minute" rule, as ZZKO, here on order records.
Else by order side BYTE rec+0x41: 0xff -> S_sell [0x108] += price rec+0x30 * qty rec+0x38; 1 -> S_buy [0x110] += same;
other side codes: no add.
x = (S_buy - S_sell) / (S_sell + S_buy); NaN or |x| > DBL_MAX -> 0; clipped to [-3, 3] (K 17af70 / 17af78).
Ema@0x118.push(clk, x) (shared Ema, half-life = cfg hl).

## Slot 7 (one output)
dt = clk - [0x138] (time since the Ema's last update), r = dt / [0x120] (hl).
out = [0x130] (the Ema's value) * exp(-ln2 * r) when 0 < r < 20, unchanged when dt <= 0, and 0 before the open or when
r >= 20 (the stale-value cutoff of the shared Ema).

## Open
1. Confirm out = weight-normalised mean vs raw [0x130] (the listing multiplies [0x130] by the decay factor only).
