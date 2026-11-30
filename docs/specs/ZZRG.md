# ZZRG (cte::TermZZRG): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x111770, 61 rows); slot 5 (126 rows) not paged. Status: **partial**.
Slot 7: zero before the open. W = [0x140] (Ema weight); out = ssqrt([0x148] / W) — signed square root of the Ema mean
(negative → -sqrt|x|; NaN → libm sqrt path); W = 0 → out = 0. Reading: an RMS-type quantity (Ema of squared values) or a
signed root of an Ema of signed values.
Slot 5 (snapshot; session windows; filtered read): P = mid of the best levels from the level block (ask < 1e-10 /
NaN guards; one side when the other is missing). Ema@0x100.push(clk, P); then with m = [0x110] / Ema weight (the EMA of
P) the squared deviation (P - m)² (scaled by 1 / m², i.e. a relative squared deviation) is pushed into Ema@0x130
(weight [0x140], sum [0x148]). So out = sqrt(EMA of ((P - EMA(P)) / EMA(P))²): an EMA relative volatility of the mid
around its own EMA. Pre-open only if BYTE [0x160]. Open: confirm the 1 / m² scaling (rows with divsd xmm1,xmm2).
