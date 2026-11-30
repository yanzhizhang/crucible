# ZZZS (cte::TermZZZS): outputs (state partial)

Sources: relay 2026-11-30 (slot 7 0x1326d0, 40 rows); slot 5 (131) / slot 12 (88) not paged. Status: **partial**.
Slot 7: zero before the open. out[0] = [0x1b0] (last value of a slot-5 quantity); out[1] = [0x1b0] - [0x178] / [0x170]
(the value minus its Ema mean; just [0x1b0] when the Ema weight is 0).
Slot 5 (snapshot; filtered read): keeps the previous values of four snapshot fields rec+0x60 / +0x70 / +0x78 / +0x80
(last price and three cumulative / extreme fields) in [0x190..0x1a8], updating each only when the new value is valid.
Two Emas: Ema@0x100.push(clk, A) and Ema@0x130.push(clk, B) where A / B are formed from those fields (sums of the
current values, and a difference current - previous). Then [0x1b0] = (EMA_1 mean [0x118]/[0x110]) / (EMA_2 mean
[0x148]/[0x140]) when both are valid, and a third Ema@0x160 tracks [0x1b0] (read by slot 7 as [0x178]/[0x170]).
So out[0] = ratio of two EMAs of snapshot quantities, out[1] = that ratio minus its own EMA.
Open: exact A / B (which of the four fields) — one raw page of slot 5 rows 20-60.
