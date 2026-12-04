# ZZHJ (cte::TermZZHJ)

Status: spec. State exact in the engine (zzhj.c, zzhj.p).
Source: slot 7 0xe5150.

End of the window (observed, constant not read): in PM's 1204 replay dump the snapshot keys (zzhj.p.t, zzhx.dEma.t, zzhx.rEma.t) stop
at 14:56:30.17 (000001) / 14:56:31.65 (300750) / 14:56:32.52 (600000) local, while other families run to 15:02:30; 000001's next
snapshot (~14:56:33.17) is not taken. So the end bound lies in (14:56:32.52, 14:56:33.17].

## State
[0x100] = sum of amount * log(mid / yesterday's same-slot mid).

## Slot 7 (one output)
Zero before the open. m = [0x128] / [0x120] (mean of p: Ema / running mean, weight [0x120]);
out = [0x100] / m when the weight and m are non-zero; else out = 0.
