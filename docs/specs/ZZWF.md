# ZZWF (cte::TermZZWF): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x123b50, 90 rows); slot 3 (486 rows, trades) not paged. Status: **partial**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x138], t0 = [0x130], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives, V when t <= t0); out = min(V_now, 5.0) when
V_now > K 17cee0 (the same capped decayed-EMA output as ZZRB / ZZOE).
Slot 3 (per trade; filtered read): an order-id-keyed hash map ([0x160..0x188], rehash policy, FIFO eviction via
0x15b580 sweep and window K 17e320) counts trades per aggressive order (key from rec+0x40-area ids); when an order's
fill count / notional crosses the threshold [0x148] / [0x150] (cfg), its age (clk - first fill time, K 17bd68 cap 5)
is pushed into Ema@0x118 (twice per event: value and 1.0 weight). Same mechanism family as ZZRB (time to N fills).
Open: the exact key (buy vs sell order id) and thresholds [0x148] / [0x150].

K 17cee0 = -5.0 (97 rodata, 2026-12-02): out = min(V_now, 5.0) when V_now > -5.0, i.e. effectively clip to [-5, 5].
