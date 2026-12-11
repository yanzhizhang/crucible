# ZZKP (cte::TermZZKP)

Source: slot 2 0xf6a80, slot 7 0xf73f0. PLT: 0x1b1b0 = exp, 0x1b240 = log, 0x1b4b0 = cbrt.
Engine: zzkp_term in families/outs.hpp.
One term zzkp (one output). Config key: hl.

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x170])
n = rec+0x30 * rec+0x38 (price * qty), side = BYTE rec+0x41:
- side 1: Ema@0x130.push(clk, n)
- side 0xff: Ema@0x100.push(clk, n)
Each order pushes its OWN notional (half-life = hl); the [0x160] / [0x168] fields hold the value pushed, not a
running total.
Engine: only orders with price > 0; an SH delete record is not an order.

## Slot 7 (one output)
A = cbrt(f(Ema@0x130, dt)) (side 1), B = cbrt(f(Ema@0x100, dt)) (side 0xff), where f = the Ema's SUM decayed to
now, with the stale cutoff (dt / hl >= 20 -> 0); not the mean sum / wgt.
out = 2A / (A + B) - 1 = (A - B) / (A + B); 0 when A + B = 0; zeroed before the open.

## Open
None.
