# ZZHJ (cte::TermZZHJ)

Source: slot 5 0xe71e0, slot 7 0xe5150.
Engine: zzhj.p, the accumulator and hj_model in families/decoded.hpp; the day-end key zzhj.c.<k> in families/zzhj.hpp.

## State
- Ema zzhj.p (weight [0x120], sum [0x128]); carried from yesterday's .jz (zzhj.p.sum / .wgt / .t, PM_QUIRKS 12).
- v = vector [0x170]: yesterday's zzhj.c.<k>, loaded from the .jz.
- [0x100] = accumulator.

## Slot 5 (snapshot; session windows, clk > 0)
At the first snapshot of each slot of a fixed grid (no update past the last slot), with k = the slot index:
- d = cumulative amount - the amount at the previous update;
- if px > 0, d > 0 and v[k] > 1e-10: [0x100] += d * log(px / v[k]);
- Ema.push(clk, d).

## Slot 7 (one output)
clk <= 0 -> 0.
Ema weight [0x120] == 0 or mean == 0 -> the output is NOT written (keeps its previous value).
Else out = [0x100] / ([0x128] / [0x120]).

## Day-end key zzhj.c.<k>
474 slots in PM's .jz. The first 16 are the mid of the FIRST snapshot at or after each sample time (30 s before each
quarter-hour end, the last at 14:56:30) on the local trading clock; the remaining slots are 0.

## Open
1. px: PM reads rec+0x60, else the book mid, else rec+0x58; the engine uses the mid, else the quoting side, else the
   snapshot price.
2. The end of the window is not read: PM's snapshot-driven keys of this family (zzhj.p.t) stop at about 14:56:30-33
   local while other families run to 15:02:30.
