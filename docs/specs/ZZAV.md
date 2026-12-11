# ZZAV (cte::TermZZAV)

Source: slot 2 0xca5a0 (0xca5be..0xca790), slot 7 0xcb900.
Engine: zzav_term in families/outs.hpp.
Terms zzav, zzav2 (one output each, both model columns). Config keys: fxs (-> [0xf8]), hl.

## Slot 2 (per order record)
t = rec+0x18 (the local receive time). Session tod windows [34199.99999, 41550] and [46799.99999, 54150]
(K 17a998 / 9a0 / 9a8 / 9b0); clk = lunch-free trading clock.
r = fmod(t, 60.0) (K 17af80). If fxs ([0xf8]) < r: [0x108] = [0x110] = 0 and return (nothing pushed): only the
first fxs seconds of each minute count.
Else by order side BYTE rec+0x41: 0xff -> S_sell [0x108] += price rec+0x30 * qty rec+0x38; 1 -> S_buy [0x110] += same;
other side codes: no add.
x = (S_buy - S_sell) / (S_sell + S_buy); NaN or |x| > DBL_MAX -> 0; clipped to [-3, 3] (K 17af70 / 17af78).
Ema@0x118.push(clk, x) (shared Ema, half-life = hl).
An order with price <= 0 (SZ market / best-own) is taken too: it adds no notional, but the push and the window clear happen.
An SH delete record is not an order here.

## Slot 7 (one output)
dt = clk - [0x138] (time since the Ema's last update), r = dt / [0x120] (hl).
out = [0x130] (the Ema's SUM, not the mean) * exp(-ln2 * r) when 0 < r < 20, unchanged when dt <= 0, and 0 before the
open or when r >= 20 (the stale-value cutoff of the shared Ema).

## Open
1. The time the read-out decays to (the row clock vs a whole second; probe CRUCIBLE_DECAY_T) is not settled.
