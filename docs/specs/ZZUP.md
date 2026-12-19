# ZZUP (cte::TermZZUP)

Engine: state rules in research/engine/cpp/families/zzup.hpp (two snapshot-price Emas, keys zzup.pf fast and zzup.ps
slow); output zzup_out in research/engine/cpp/runner.hpp. One term zzup, one output.

## Source
Slot 7 0x117ae0.

## Slot 7 (output)
Zero before the open. m = [0x110] / [0x108] (Ema mean; weight [0x108]); r = [0x140] / [0x138] (a second Ema mean).
out = r / m when both weights and m are non-zero, 0 otherwise.
Engine: out = mean(zzup.pf) / mean(zzup.ps), the fast average over the slow one.

## Constructor
0x11aec0. Reads the term's cfg keys hls and hlf through the config getter, each with a built-in default equal to its
cfg value; hls is the half-life of the Ema at [0x100] ([0x108] weight, [0x110] sum), hlf of the Ema at [0x130]
([0x138] weight, [0x140] sum). State keys ps.wgt / ps.sum / ps.t and pf.wgt / pf.sum / pf.t. So slot 7's r / m is
mean(hlf) / mean(hls): the fast average over the slow one, which is the engine's orientation.
