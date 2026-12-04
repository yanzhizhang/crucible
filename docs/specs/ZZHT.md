# ZZHT (cte::TermZZHT)

Status: spec.
Source: slot 3 0xec710, slot 5 0xec560, slot 7 0xec7f0. One term zzht (one output).

## Slot 3 (per trade, session windows)
side = BYTE rec+0x50; n = rec+0x40 * rec+0x38 (qty * price):
- side 0xff: [0x178] += n (sell notional, cumulative)
- side 1: [0x170] += n (buy notional, cumulative)

## Slot 5 (per snapshot, session windows)
Two fixed-length ring buffers of length N = DWORD [0x100] (cfg):
- ring A at [0x108] (cursor DWORD [0x120], fill count [0x124]) receives x = [0x170] (cumulative buy notional); running
  sums [0x128] += x - x_old and [0x130] += x^2 - x_old^2 (vectorised as one 16-byte pair).
- ring B at [0x140] (cursor [0x158], fill [0x15c]) receives y = [0x178]; sums [0x160] / [0x168].
The value written is the cumulative notional at each snapshot.

## Slot 7 (one output)
Before the open, or while ring A is not yet full (fill [0x124] < N): out = 0.
SA = [0x128], SB = [0x160] (window sums of the cumulative buy / sell notional over the last N snapshots).
If |SA + SB| <= 1e-5 (K 176b00): out = 0; else out = (SA - SB) / (SA + SB).
The sums of squares [0x130] / [0x168] are maintained but unused.

## Open
1. cfg key behind N (DWORD [0x100]).
