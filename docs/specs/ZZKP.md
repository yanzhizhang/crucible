# ZZKP (cte::TermZZKP)

Status: spec. One term zzkp (one output).

Source: slot 2 0xf6a80, slot 7 0xf73f0. PLT: 0x1b1b0 = exp, 0x1b240 = log, 0x1b4b0 = cbrt.

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x170])
n = rec+0x30 * rec+0x38 (qty * price), side = BYTE rec+0x41:
- side 1: [0x168] += n; Ema@0x130.push(clk, [0x168])
- side 0xff: [0x160] += n; Ema@0x100.push(clk, [0x160])
These are EMAs of the cumulative order notional per side (shared Ema, half-life = cfg hl).

## Slot 7 (one output)
A = cbrt(f(Ema@0x130, dt)) (side 1), B = cbrt(f(Ema@0x100, dt)) (side 0xff), where f applies the stale cutoff
(dt / hl >= 20 -> 0).
out = 2A / (A + B) - 1 = (A - B) / (A + B); 0 when A + B = 0; zeroed before the open.

## Open
1. The exact argument of cbrt (value * decay factor vs value alone).
