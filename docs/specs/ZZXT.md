# ZZXT (cte::TermZZXT)

Engine: research/engine/cpp/families/zzxt.hpp. Six terms (zzxt, zzxt2 .. zzxt6), one output each (out[0]).
Model columns: zzxt3, zzxt5. ptdata = hstats ZZUG samplerSS (fields ab, cd; one row per stock).
cfg keys: 'lvlId' (string 0x17a38f, len 5) -> DWORD [0x130], 'hl', 'ls', 'name'. The engine does not use 'ls'.

## Source
Slot 2 0x12a820, slot 7 0x12aa30, ctor 0x12f05a. Sqrt plt 0x1b6d0. Running stats 0x135ec0.

## Ctor
- lvlId is the mode: lvlId != 0 -> band-count path (negative = all levels); lvlId == 0 -> the ZZUG 'cd' path.
- [0x1b0] = ZZUG samplerSS 'cd' (via 0x1367b0; sod hstats, day folder as the other ZZUG users).
- The ctor also reads ZZUG samplerSS 'ab' (the stock's usual order size) and seeds the running stats S@0x100 with it
  as ONE observation: n = 1, sum = ab, ssq = ab^2. A stock without an ab row starts from nothing.
- The two Emas start with the prior as ONE push of weight 1 at session time 0: ab into the mean's Ema (Ema@0x140),
  cd into the sd's Ema (Ema@0x170).
- lvlId sign per term: zzxt, zzxt2 negative; zzxt3, zzxt4 zero; zzxt5, zzxt6 positive.

## Slot 2 (per new order; session windows on the local time + trading clock, as ZZYJ slot 2)
Order SIZE x (> 0 only; clock >= 0; pre-open only if BYTE [0x1b8]); deletes excluded.
S@0x100 running stats over the prior observation and today's orders (0x135ec0: mean [0x110], var [0x120]):
n += 1; a = 1 / n; mean = mean * (1 - a) + x * a (in doubles, in this order; PM keeps no sum);
ssq += x^2; var = ssq / n - mean^2.
Ema@0x140.push(clk, mean) and Ema@0x170.push(clk, ssqrt(var)) (shared Ema, half-life = cfg hl; ssqrt = signed sqrt).
m = Ema(mean) = [0x158] / [0x150], s = Ema(std) = [0x188] / [0x180].

## Slot 7 (one output)
- Clock < 0 -> 0.
- m / s come from the Emas when their weights are non-zero, else the raw running stats.
- lvlId != 0: over the first lvlId levels (negative = all) of each side of the per-order queue book [0xf8], count
  resting orders with remaining shares o[+0x8] > m + s: CA (bids), CB (asks). out = (CA - CB) / (CA + CB); 0 when both
  are 0.
- lvlId == 0: out = (mean - m) / cd: today's running mean order size (prior included) less its own Ema, in units of
  cd; 0 when cd <= 0 or the value is not finite. No square root is applied to the output; the signed square root in
  this class is only the one that turns var into the std fed to the second Ema.

## Open
1. The compare in slot 7's band-count path ("above m + s") is fixed by PM's output, not read.
2. What 'ls' sets (likely the pre-open flag BYTE [0x1b8]).
3. The lvlId == 0 output is not bit-equal on every row.
