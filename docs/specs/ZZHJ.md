# ZZHJ (cte::TermZZHJ)

Status: spec. State exact in the engine (zzhj.c, zzhj.p).
Source: slot 7 0xe5150.

## State
[0x100] = sum of amount * log(mid / yesterday's same-slot mid).

## Slot 7 (one output)
Zero before the open. m = [0x128] / [0x120] (mean of p: Ema / running mean, weight [0x120]);
out = [0x100] / m when the weight and m are non-zero; else out = 0.
