# ZZFB (cte::TermZZFB): outputs

Sources: relay 2026-11-30 (slot 7 0xde280, 77 rows). State exact on PM's feed (STATUS.md: 1.000; .333 on the lake, which
lacks its index input). Status: **spec** (outputs).
Slot 7: zero before the open. k = round(clk / w), w = DWORD [0x104], k < DWORD [0x100].
- out[0] = [0xf8] · K 17b8f8 / ([0x1c0] + [0x1c8])  (0 / NaN-guarded)
- out[1] = K 17b8f8 · ([0x1a8][k] + [0x168][k]) / ([0x128][k] ...)  — per-bin ratio of the stock's series to the index
  series at bin k (the index input missing from the lake).
Open: read 17b8f8 and the exact out[1] denominator.
