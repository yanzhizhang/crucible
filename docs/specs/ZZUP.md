# ZZUP (cte::TermZZUP)

Engine: state rules in research/engine/cpp/families/zzup.hpp (two snapshot-price Emas, keys zzup.pf fast and zzup.ps
slow); output zzup_out in research/engine/cpp/runner.hpp. One term zzup, one output.

## Source
Slot 7 0x117ae0.

## Slot 7 (output)
Zero before the open. m = [0x110] / [0x108] (Ema mean; weight [0x108]); r = [0x140] / [0x138] (a second Ema mean).
out = r / m when both weights and m are non-zero, 0 otherwise.
Engine: out = mean(zzup.pf) / mean(zzup.ps), the fast average over the slow one.

## Open
1. Which of the two members ([0x108] / [0x138]) is the fast and which the slow Ema is not mapped; the engine's
   orientation (fast over slow) is fitted to PM's output.
