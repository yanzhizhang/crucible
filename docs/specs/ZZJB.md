# ZZJB (cte::TermZZJB): outputs

Sources: relay 2026-11-30 (slot 7 0xf5a60, 92 rows). State exact in the engine (STATUS.md: zzjb / zzjb2 1.000).
Status: **spec** (outputs).
Slot 7: zero before the open. r = [0xf8] / [0x100] - 1 (price / pre_close - 1; = zzjb.b, already exact).
r is coded against four thresholds K 17c9a0 > K 17c9a8 > 0 > K 17c9b0 into c = 0..4 (c = 4 - band index).
With the current 5-min-type bin k = round(clk / w) (w = DWORD [0x14c], k < DWORD [0x148]):
  out[0] = T[k] + 25 · k' + K 17ca20 · c   (T = vector [0x170]; 17bd70 = 25)
  out[1] = r
(A composite code of time bin and return band, like ZZGH's base-5 code.) Open: the four threshold values and 17ca20.

2026-12-03: the engine had been emitting out[0] (the 25 idx + 5 b + code composite) as the model column zzjb.b / zzjb2.b; the
model's .b is out[1] = r = [0xf8] / [0x100] - 1 (last trade price over the previous close; PM 0.010487353 for both blen variants
at sid 601872 09:30:00, i.e. blen-independent). main.cpp now writes r for both (0 when the clock <= 0).
