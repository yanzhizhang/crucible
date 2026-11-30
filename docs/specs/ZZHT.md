# ZZHT (cte::TermZZHT): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 3 0xec710 50 rows, slot 5 0xec560 92 rows, slot 7 0xec7f0 rows 1-30 of 52).
Status: **partial**. One term zzht (one output).

## Slot 3 (per trade, session windows)
side = BYTE rec+0x50; n = rec+0x40 · rec+0x38 (qty · price):
- side 0xff: [0x178] += n (sell notional, cumulative)
- side 1:    [0x170] += n (buy notional, cumulative)

## Slot 5 (per snapshot, session windows)
Two fixed-length ring buffers of length N = DWORD [0x100] (cfg):
- ring A at [0x108] (cursor DWORD [0x120], fill count [0x124]) receives x = [0x170] (cumulative buy notional); running sums
  [0x128] += x - x_old and [0x130] += x² - x_old² are kept (vectorised as one 16-byte pair).
- ring B at [0x140] (cursor [0x158], fill [0x15c]) receives y = [0x178]; sums [0x160] / [0x168].
(The value written is the cumulative notional at each snapshot, so differences of ring entries are N-snapshot flows.)

## Slot 7 (one output; partial)
Before the open: 0. With the rings full (fill == N): reads ΣA = [0x128], ΣB = [0x160]; x = ΣA + ΣB (row ec887), clipped by
an abs test against K [rip+0x8a279]; out is 0 when the rings are not full. The final formula (rows 31-52, third column cut
off) is still to read: likely (ΣA - ΣB) / (ΣA + ΣB) or a z-score using the sums of squares.

## Open
1. Rows 31-52 of slot 7 for the output formula.
2. cfg key behind N (DWORD [0x100]).
