# ZZXU (cte::TermZZXU): engine spec decoded from the runtime (outputs, partial)

Sources: relay transcripts of 2026-11-30 (slot 7 0x12adc0, 84 rows; compact). Snapshot state (slot 5, 153 rows) is
already in the engine (STATUS.md: zzxu at .75 match). Slot 12 (353) not paged. Status: **partial**.
One term; the model uses zzxu.a and zzxu.b.

## Slot 7 (outputs a, b)
Zero before the open. With S2 = [0x170], W = [0x140] (a weight / count), M = [0x120], and the pair [0x110] / [0x118]:
- if S2 == 0 or W == 0: outputs (0, 0) (or the NaN path);
- x = S2 / W, y = ([0x118] if M <= 0 … else [0x110]) / W (the second accumulator chosen by the sign of M);
- a = sqrt(x) (x < 0 → libm sqrt path; NaN → 0), b = y.
Reading: a = root-mean-square of a slot-5 quantity (volatility-like), b = a signed mean (direction), both per unit weight W.

## Slot 5 (snapshot; rows 1-96 filtered)
- Ema@0x130.push(clk, rec+0x60) (last price); [0xf8] = rec+0x78 (a cumulative snapshot field), [0x100] / [0x108]
  previous values; Ema@0x160.push(clk, increment of rec+0x78 / rec+0x80) when it changed.
- [0x128] tracks a count with a K 17af80 (= 6) threshold; mid-type value 0.5 · (a + b) and a ratio
  [0x198] · ([0x178] / [0x170]) feed the accumulators the outputs read ([0x110] / [0x118] / [0x120] / [0x140] / [0x170]).

## Slot 5 detail (filtered read, rows 1-153)
Ema@0x130.push(clk, last price rec+0x60). Previous cumulative fields [0xf8] = rec+0x78, [0x100] = rec+0x80 (volume /
turnover), increments dV / dA per snapshot; mid m = 0.5 · (bid + ask) ([0x198], 176480 = 0.5); a snapshot-interval
VWAP-type price p = dA / dV ([0x178] / [0x170]). Tick-rule direction [0x120] = +1 (K 17aa40) when p > m, -1 (K 17a9c8)
when p < m, unchanged otherwise. Signed sums [0x110] / [0x118] (per direction) and a count [0x128] (clipped at 6,
K 17af80) feed Ema@0x160 and the outputs: a = sqrt(S2 / W) (RMS of the signed flow), b = the side sum picked by the
current direction / W.

## Open
1. Slot 5 members [0x110] / [0x118] / [0x120] / [0x140] / [0x170]: already modelled in the engine — use those names to
   label a / b, and compare the .75 mismatch against this output path (the M-sign selection is a likely culprit).
2. Slot 12 (end-of-day carry).
