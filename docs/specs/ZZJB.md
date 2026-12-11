# ZZJB (cte::TermZZJB)

Source: slot 7 0xf5a60.
Engine: families/zzjb.hpp (day-end codes), runner.hpp (the model column).
Terms zzjb, zzjb2; the model uses zzjb.b and zzjb2.b. Config key: blen.

## Slot 5 (snapshot)
[0xf8] = the SNAPSHOT's last price; [0x100] = the previous close.

## Slot 7 (outputs)
r = [0xf8] / [0x100] - 1.
r is coded against four thresholds K 17c9a0 > K 17c9a8 > 0 > K 17c9b0 into c = 0..4 (c = 4 - band index).
With the current bin k = round(clk / w) (w = DWORD [0x14c], k < DWORD [0x148]):
- out[0] = T[k] + 25 * k' + K 17ca20 * c (T = vector [0x170]; 17bd70 = 25): a composite code of time bin and return
  band, like ZZGH's.
- out[1] = r (blen-independent, so zzjb.b == zzjb2.b). The model's .b is out[1].
out[1] is 0 only while the clock is < 0: the row at clock 0 (09:30:00.000) already carries the value.

## Day-end keys <name>.c.<k>
One code per bin of width blen on the local trading clock: 0 when the FIRST snapshot price at or after the bin's start
is below 0.97 x the previous close, else 4.

## Open (not needed for the model)
1. The four threshold values and 17ca20 are not read. The engine's out[0] uses 5 * (4 if r > -0.03 else 0).
