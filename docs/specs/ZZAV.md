# ZZAV (cte::TermZZAV): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 2 0xca5a0 118 rows, slot 7 0xcb900 83 rows, compact listing).
Status: **spec**; small open points. Terms zzav, zzav2 (one output each, both model columns).

## Slot 2 (per order record; session windows + trading clock)
- If clk < [0xf8] (a start time from cfg), the accumulators [0x108] / [0x110] are reset to 0.
- side = BYTE rec+0x41; notional n = rec+0x30 · rec+0x38 (qty · price):
  side 1 → [0x110] += n; side 0xff → [0x108] += n; other values ignored.
- x = ([0x110] - [0x108]) / ([0x110] + [0x108])  (cumulative order-notional imbalance since the start time; buy minus sell
  if 0xff = sell). Non-finite → 0; clipped to [lo, hi] (K 17ab90.. constants, minsd/maxsd).
- Ema@0x118.push(clk, x)  (shared Ema; half-life = cfg hl).

## Slot 7 (one output)
dt = clk - [0x138] (time since the Ema's last update), r = dt / [0x120] (hl).
out = [0x130] (the Ema's value) times the decay exp(-ln2 · r) when 0 < r < 20, unchanged when dt <= 0, and 0 before the
open or when r >= 20 (the stale-value cutoff of the shared Ema).

## Open
1. The clip constants and the cfg key behind [0xf8].
2. Confirm out = wgt-normalised mean vs raw [0x130] (the listing multiplies [0x130] by the decay factor only).
