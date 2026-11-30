# ZZHJ (cte::TermZZHJ): output

Sources: relay 2026-11-30 (slot 7 0xe5150, 43 rows). State already exact in the engine (zzhj.c, zzhj.p). Status: **spec**.
Slot 7: zero before the open. m = [0x128] / [0x120] (mean of p: Ema / running mean, weight [0x120]);
out = [0x100] / m when the weight and m are non-zero; else out = 0.
([0x100] = Σ amount · log(mid / yesterday's same-slot mid), per STATUS.md.)
