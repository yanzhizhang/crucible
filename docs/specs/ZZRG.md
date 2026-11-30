# ZZRG (cte::TermZZRG): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x111770, 61 rows); slot 5 (126 rows) not paged. Status: **partial**.
Slot 7: zero before the open. W = [0x140] (Ema weight); out = ssqrt([0x148] / W) — signed square root of the Ema mean
(negative → -sqrt|x|; NaN → libm sqrt path); W = 0 → out = 0. Reading: an RMS-type quantity (Ema of squared values) or a
signed root of an Ema of signed values.
Open: what slot 5 pushes (e.g. squared snapshot returns → an EMA volatility).
