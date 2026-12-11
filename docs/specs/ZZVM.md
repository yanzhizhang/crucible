# ZZVM (cte::TermZZVM)

Engine: zzvm_term in research/engine/cpp/families/outs.hpp (outputs, carry); state rule zzvm.c.re and the dump of
zzvm.c.v / zzvm.c.tpv in research/engine/cpp/families/zzvm.hpp. Terms zzvm, zzvm2 (one output each; zzvm2 is held).
cfg keys: <term>.hl, loadCp.

## Source
Slot 3 0x121a70, slot 7 0x121bf0.

## State
(A, Q) = ([0xf8], [0x100]): cumulative amount (price * qty) and qty. Ema@0x108 (weight [0x118], sum [0x120]).
BYTE [0x141]: pre-open flag.

## Start-up (loadCp)
The cumulative pair and the VWAP Ema carry in from yesterday's .jz: dumpCp keys <term>.c.v, <term>.c.tpv,
<term>.c.re.sum / .wgt / .t. So (A, Q) is not a since-the-open sum.

## Slot 3 (per trade; session windows; pre-open only if BYTE [0x141])
(A, Q) += (rec+0x38 * rec+0x40, rec+0x40), added as one 16-byte pair.
If Q > 0: V = A / Q (running VWAP); Ema@0x108.push(clk, V) (shared Ema, half-life = cfg hl), on every trade, with the
trade's trading-clock time (rec+0x18 through 0x132aa0 / 1bcc0).

## Slot 7 (one output)
Zero before the open or when Q <= 0. V = [0xf8] / [0x100]; E = [0x120] / [0x118] (Ema mean).
out = V / E when the Ema weight [0x118] != 0. With a zero weight the code divides by 0 (V / 0.0 -> +-inf); the engine
writes 0 there.
Reading: running VWAP relative to its own time-Ema, a VWAP momentum ratio around 1.

## Open
1. The output is not exact. The push time is the trade's receive-time clock (rec+0x18); whether the engine's trade
   hook passes that clock is to check.
2. zzvm2 is held in the engine.
