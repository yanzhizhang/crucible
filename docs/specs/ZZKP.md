# ZZKP (cte::TermZZKP)

Status: complete (1204 pearson 1.0000). One term zzkp (one output).

Source: slot 2 0xf6a80, slot 7 0xf73f0. PLT: 0x1b1b0 = exp, 0x1b240 = log, 0x1b4b0 = cbrt.

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x170])
n = rec+0x30 * rec+0x38 (qty * price), side = BYTE rec+0x41:
- side 1: Ema@0x130.push(clk, n)
- side 0xff: Ema@0x100.push(clk, n)
Each order pushes its own notional (half-life = cfg hl); the [0x160] / [0x168] fields hold the value pushed, not a
running total (1204: pushing a running total grades .58, the order's own n 1.0000).

## Slot 7 (one output)
A = cbrt(f(Ema@0x130, dt)) (side 1), B = cbrt(f(Ema@0x100, dt)) (side 0xff), where f = the Ema's SUM decayed to
now, with the stale cutoff (dt / hl >= 20 -> 0); not the mean sum / wgt (1204: mean .24).
out = 2A / (A + B) - 1 = (A - B) / (A + B); 0 when A + B = 0; zeroed before the open.

## Open
None.
