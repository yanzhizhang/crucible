# ZZBA (cte::TermZZBA)

Status: spec for the output. State reproduced in the engine at feed level (SH .67 on the lake, 1.000 on PM's feed).
Source: slot 7 0xc9db0.

## Slot 7 (one output)
With Ema A (weight [0x120], sum [0x128]) and Ema B (weight [0x150], sum [0x158]):
- both weights non-zero: out = (B_sum / B_w) / (A_sum / A_w) when A's mean is > 0, else B's mean alone;
- A weight 0: out = B mean; B weight 0: out = A mean; both 0: out = 0.
A ratio of a short and a long EMA of the same quantity; the engine's lake mismatch is in the state feed, not here.

## State pushes
A = zzba.p (snapshot price), B = zzba.r (range = max(snapshot high, trades' high) - min(snapshot low, trades' low): the
snapshot's own high / low fields widened by the trades seen since, value kind hl_mix), half-life 300 s, pushed by snapshots and
trades ("both" clock). zzba.r sum on the 1204 cuts: trades' range alone .02 exact at 09:31, snapshot high / low alone .977 at
09:31 but .16 at 09:45 (PM wider), hl_mix .993 at 09:31 / 09:45 / 10:00 and .99 at 11:29:57 (1e-6 .997). hl_mix is a match, not
read from the binary: the range's offsets in slots 3 / 5 are still to read. A trade
pushes only after the stock's first snapshot inside the session (the trade-only Emas zzbd.*T / zzqj / zzvm.c.re take trades
from 09:30 on). 1204 cuts: wgt ours - PM was 0..11+ whole pushes per stock at 09:30:03 and 09:31 without this gate, 0 on
299 / 300 and 300 / 300 with it; zzba.p sum / wgt / t .997 / 1.000.
