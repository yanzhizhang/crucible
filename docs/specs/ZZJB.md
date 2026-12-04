# ZZJB (cte::TermZZJB)

Status: spec (outputs). State exact in the engine (zzjb / zzjb2 1.000).
Engine: main.cpp writes out[1] = r for both zzjb.b and zzjb2.b (0 when the clock <= 0).
Source: slot 7 0xf5a60.

## Slot 7 (outputs)
Zero before the open. r = [0xf8] / [0x100] - 1 (last trade price over the previous close).
r is coded against four thresholds K 17c9a0 > K 17c9a8 > 0 > K 17c9b0 into c = 0..4 (c = 4 - band index).
With the current bin k = round(clk / w) (w = DWORD [0x14c], k < DWORD [0x148]):
- out[0] = T[k] + 25 * k' + K 17ca20 * c (T = vector [0x170]; 17bd70 = 25): a composite code of time bin and return
  band, like ZZGH's.
- out[1] = r (blen-independent). The model's .b is out[1].

## Open (not needed for the model)
1. The four threshold values and 17ca20.
