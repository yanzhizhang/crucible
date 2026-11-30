# ZZBA (cte::TermZZBA): output

Sources: relay 2026-11-30 (slot 7 0xc9db0, 32 rows). State at feed level in the engine (STATUS.md: SH .67 on the lake,
1.000 on PM's feed). Status: **spec** for the output.
Slot 7: with Ema A (weight [0x120], sum [0x128]) and Ema B (weight [0x150], sum [0x158]):
- both weights non-zero: out = (B_sum / B_w) / (A_sum / A_w) when A's mean is > 0, else B's mean alone;
- A weight 0: out = B mean; B weight 0: out = A mean; both 0: out = 0.
(A ratio of a short and a long EMA of the same quantity; the engine's lake mismatch is in the state feed, not here.)
