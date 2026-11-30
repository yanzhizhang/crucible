# ZZHT (cte::TermZZHT): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 3 0xec710 50 rows, slot 5 0xec560 92 rows, slot 7 0xec7f0 rows 1-30 of 52).
Status: **spec**. One term zzht (one output).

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

## Slot 7 (one output)
Before the open, or while ring A is not yet full (fill [0x124] < N): out = 0.
ΣA = [0x128], ΣB = [0x160] (window sums of the cumulative buy / sell notional over the last N snapshots).
If |ΣA + ΣB| <= 1e-5 (K 176b00): out = 0; else out = (ΣA - ΣB) / (ΣA + ΣB).
(The sums of squares [0x130] / [0x168] are maintained but unused by the output.)

## Open
1. cfg key behind N (DWORD [0x100]).
