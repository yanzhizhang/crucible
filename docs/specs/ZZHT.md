# ZZHT (cte::TermZZHT)

Source: slot 3 0xec710, slot 5 0xec560, slot 7 0xec7f0.
Engine: zzht_term in families/outs.hpp.
One term zzht (one output). Config key: bts (ring length N = DWORD [0x100]).

## Slot 3 (per trade, session windows)
side = BYTE rec+0x50; n = rec+0x40 * rec+0x38 (qty * price):
- side 0xff: [0x178] += n (sell notional since the last snapshot)
- side 1: [0x170] += n (buy notional since the last snapshot)

## Slot 5 (per snapshot, session windows)
Two fixed-length ring buffers of length N:
- ring A at [0x108] (cursor DWORD [0x120], fill count [0x124]) receives x = [0x170] (buy notional); running
  sums [0x128] += x - x_old and [0x130] += x^2 - x_old^2 (vectorised as one 16-byte pair).
- ring B at [0x140] (cursor [0x158], fill [0x15c]) receives y = [0x178]; sums [0x160] / [0x168].
- Then both accumulators are zeroed (ec6cf pxor xmm0; ec6d4 movups [0x170], xmm0: one 16-byte store over [0x170] / [0x178]).
So each ring entry is the notional traded since the previous snapshot; the first entry holds every in-window trade before
the first snapshot.

## Slot 7 (one output)
Before the open, or while ring A is not yet full (fill [0x124] < N): out = 0.
SA = [0x128], SB = [0x160] (buy / sell notional over the last N snapshot intervals).
If |SA + SB| <= 1e-5 (K 176b00): out = 0; else out = (SA - SB) / (SA + SB).
The sums of squares [0x130] / [0x168] are maintained but unused.

## Open
None.
