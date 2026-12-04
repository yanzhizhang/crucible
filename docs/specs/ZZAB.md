# ZZAB (cte::TermZZAB): engine spec decoded from the runtime (outputs)

Sources: relay transcripts of 2026-11-30 (slot 7 0xc3610, 73 rows). State (slot 5) already reproduced in the engine
(STATUS.md: zzab2 at feed level). Status: **spec** for the output. Terms zzab, zzab2 (one output each).

## Slot 7 (one output)
Zero before the open. k = round(clk / w) with w = DWORD [0x130] (bin width) and n = DWORD [0x134] bins; v = B[k] from the
binned series at [0x158] (the slot-5 sampler; last value carried when k is out of range).
- If the reference R = [0x108] is non-zero and finite: out = v / R - 1 (K 17b… = 1.0).
- Else, with R2 = [0x110]: out = v / R2 - 1 when R2 is valid; out = 0 when v <= 0 or no reference.
Reading: return of the binned price (as of the current bin) relative to the day's reference price (R = the slot-5
anchor, e.g. the open / first valid price; R2 a fallback such as the previous close).

## Open
1. Which reference [0x108] / [0x110] holds (check slot 5 / ctor; the engine's existing zzab state should already name it).

## Update 2026-12-04
The binned price is the snapshot LAST price, not the mid (1203 back-solve: PM's implied Ema is smooth with last; commit
5e4716b, probe CRUCIBLE_ZZAB_PX=mid). 1203: zzab exact .00024 -> .720 (close .99995), zzab2 .00001 -> .375; stable over
1202-1204 (~.71 / ~.37) with pearson >= .9999: a formula detail remains (see SCOREBOARD three-day stability).
