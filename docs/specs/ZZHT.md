# ZZHT (cte::TermZZHT)

Status: complete. Grade: zzht exact .99984 / .99987 / .99979 (1202 / 1203 / 1204), pearson 1.0000.
Source: slot 3 0xec710, slot 5 0xec560, slot 7 0xec7f0. One term zzht (one output).

## Slot 3 (per trade, session windows)
side = BYTE rec+0x50; n = rec+0x40 * rec+0x38 (qty * price):
- side 0xff: [0x178] += n (sell notional since the last snapshot)
- side 1: [0x170] += n (buy notional since the last snapshot)

## Slot 5 (per snapshot, session windows)
Two fixed-length ring buffers of length N = DWORD [0x100] (cfg):
- ring A at [0x108] (cursor DWORD [0x120], fill count [0x124]) receives x = [0x170] (buy notional); running
  sums [0x128] += x - x_old and [0x130] += x^2 - x_old^2 (vectorised as one 16-byte pair).
- ring B at [0x140] (cursor [0x158], fill [0x15c]) receives y = [0x178]; sums [0x160] / [0x168].
- Then both accumulators are zeroed (ec6cf pxor xmm0; ec6d4 movups [0x170], xmm0: one 16-byte store over [0x170] / [0x178]).
So each ring entry is the notional traded since the previous snapshot; the first entry holds every in-window trade before the
first snapshot. Check: 1204, sid 000001.SZ, N = 3, equals PM's zzht to 1e-6 on 09:30:00 - 09:30:18 (0, 0, -.158328, -.3168,
-.550793, -.432696, -.779079).

## Slot 7 (one output)
Before the open, or while ring A is not yet full (fill [0x124] < N): out = 0.
SA = [0x128], SB = [0x160] (buy / sell notional over the last N snapshot intervals).
If |SA + SB| <= 1e-5 (K 176b00): out = 0; else out = (SA - SB) / (SA + SB).
The sums of squares [0x130] / [0x168] are maintained but unused.

## Open
1. cfg key behind N (DWORD [0x100]).
