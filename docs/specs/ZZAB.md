# ZZAB (cte::TermZZAB)

Status: spec for the output; state (slot 5) reproduced in the engine at feed level. Latest grade 1203 (commit 5e4716b):
zzab exact .720 (close .99995), zzab2 .375; stable over 1202-1204 (~.71 / ~.37) with pearson >= .9999.
Engine: families/zzab_pm.hpp; px = the snapshot last price.
Source: slot 7 0xc3610. Terms zzab, zzab2 (one output each).

## Slot 5 (state)
Binned sampler at [0x158] of the snapshot LAST price (not the mid).

## Slot 7 (one output)
Zero before the open. k = round(clk / w) with w = DWORD [0x130] (bin width) and n = DWORD [0x134] bins.
v = B[k] from the binned series at [0x158] (last value carried when k is out of range).
- If the reference R = [0x108] is non-zero and finite: out = v / R - 1 (K 17b... = 1.0).
- Else, with R2 = [0x110]: out = v / R2 - 1 when R2 is valid; out = 0 when v <= 0 or there is no reference.
Reading: return of the binned price (current bin) relative to the day's reference price (R = the slot-5 anchor,
e.g. the open / first valid price; R2 a fallback such as the previous close).

## Open
1. Which reference [0x108] / [0x110] holds (check slot 5 / ctor).
2. A formula detail remains (exact ~.71 / ~.37 with pearson >= .9999).
