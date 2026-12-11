# ZZVX (cte::TermZZVX)

Engine: research/engine/cpp/families/zzvx_pm.hpp (outputs and dumped state); zzvx.hpp holds rule Emas only.
One term zzvx, two outputs: zzvx, zzvx.a. cfg key: zzvx.hl (all six Emas; the engine has a fallback constant when the
private file lacks it).

## Source
Vtable 0x1b4838 (slots 0 / 1 = 0x6b880 / 0x6b8b0, 2-4 and 6 = the shared empty stub 0x8c440, 5 = 0x121700 the
snapshot handler, 7 = 0x121cc0); ctor stores the vtable at 0x12443a. Ema update = 0x1329d0(ema, t, x); an Ema at base X
keeps wgt at X+0x10 and sum at X+0x18, mean = sum / wgt (0 when wgt = 0). Ctor params not read.

## Start-up (loadCp)
From yesterday's .jz: the six Emas (zzvx.trEmaO / trDEmaO / rEmaO / trEmaD / trDEmaD / rEmaD, each .sum / .wgt / .t)
and the running extremes zzvx.high / zzvx.low.

## Slot 5 (per snapshot rec; t = rec+0x18, h = rec+0x78 day high, l = rec+0x80 day low)
1. Gate: seconds of day (t + 28800) mod 86400 inside one of two windows (constants 17a998 / 17a9a0, 17a9a8 / 17a9b0);
   tc = trading clock 0x132aa0(t); tc <= 0 continues only when byte [0x230] is set.
2. Running extremes, carried across days (dump keys zzvx.high / low): H = [0x218], L = [0x220].
   H = h when H == 0, else max(H, h) for h > 0; L = l when L == 0, else min(L, l) for l > 0.
3. Chain O, input r = H - L (skipped when r <= 0):
   A = Ema 0xf8 (trEmaO) <- r;  B = Ema 0x128 (trDEmaO) <- mean(A);  C = Ema 0x158 (rEmaO) <- mean(A) / mean(B).
4. Chain D, only when h > 0 and l > 0, input d = h - l (the snapshot's own day range, not carried):
   D = Ema 0x188 (trEmaD) <- d;  E = Ema 0x1b8 (trDEmaD) <- mean(D);  F = Ema 0x1e8 (rEmaD) <- mean(D) / mean(E).
   Every input is the mean right after the previous Ema's update at this snapshot. All six updates at time tc.

## Slot 7 (outputs)
Zero before the open.
zzvx = mean(F) (rEmaD, [0x200] / [0x1f8]); zzvx.a = mean(C) (rEmaO, [0x170] / [0x168]).
The model column zzvx.a is the chain on the carried running range.

## Open
1. The output order is fixed by PM's values (zzvx.a is exactly 1 on most rows, as a range that does not move gives);
   the listing's out[0] / out[1] order is to be re-read against it.
2. Ctor parameters (which cfg key sets the half-life).
