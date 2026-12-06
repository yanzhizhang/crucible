# ZZXT (cte::TermZZXT)

Status: both paths decoded; pearson >= .99 on every term. The lvlId == 0 output (zzxt3) is bit-equal on about .92 of
the rows, the rest differ in the last places (see Open). Six cfg terms (zzxt .. zzxt6), each one output (out[0]);
ptdata = hstats ZZUG.
Model columns: zzxt3, zzxt5.

Source: slot 2 0x12a820, slot 7 0x12aa30, ctor 0x12f05a. Sqrt plt 0x1b6d0.

## Ctor
- DWORD [0x130] = cfg 'lvlId' (string 0x17a38f, len 5). lvlId is the mode: lvlId != 0 -> band-count path (negative =
  all levels); lvlId == 0 -> the ZZUG 'cd' path.
- Other cfg keys read: 'ls', 'hl', 'name'.
- [0x1b0] = ZZUG samplerSS 'cd' (via 0x1367b0; sod hstats, day folder as the other ZZUG users).
- The ctor also reads ZZUG samplerSS 'ab' and seeds the running stats S@0x100 with it as ONE observation: n = 1,
  sum = ab, ssq = ab^2 (ab = the stock's usual order size). Checked on PM's first slot-2 call of the day: n is our order
  count + 1, sum and ssq are ours + ab and + ab^2 to the last bit. A stock without an ab row starts from nothing.
- lvlId sign per term: zzxt, zzxt2 negative; zzxt3, zzxt4 zero; zzxt5, zzxt6 positive. So zzxt3 uses the mode-0
  formula and zzxt5 the band count.

## Slot 2 (per order record; session windows + trading clock, exactly ZZYJ slot 2)
Order SIZE x (> 0 only; clock >= 0; pre-open only if BYTE [0x1b8]). S@0x100 running stats over the prior observation
and today's orders (0x135ec0: mean [0x110] = sum / n, var [0x120] = ssq / n - mean^2). Ema@0x140.push(clk, mean) and Ema@0x170.push(clk, ssqrt(var)) (shared Ema, half-life = cfg hl;
ssqrt = signed sqrt). m = EMA(mean) = [0x158] / [0x150], s = EMA(std) = [0x188] / [0x180].

## Slot 7 (one output)
- lvlId != 0: over the first lvlId levels (negative = all) of each side of the per-order queue book [0xf8], count
  resting orders with remaining shares o[+0x8] > m + s: CA (bids), CB (asks). out = (CA - CB) / (CA + CB); 0 when both
  are 0. Evidence, 1204 zzxt exact / pearson: price band [m - s, m + s] .0002 / .71; size axis inside the band .0002 /
  .816 (sign flipped -.816); rem-weighted inside .0001 / .864; outside the band .905 / .99989; above m + s .911 / .99987.
- lvlId == 0: out = (mean - m) / cd: today's running mean order size (prior included) less its own EMA, in units of
  cd; 0 when cd <= 0 or the value is not finite. No square root is applied to the output; the signed square root in
  this class is only the one that turns var into the std fed to the second Ema.
- m / s come from the Emas when their weights are non-zero, else the raw running stats.
- Clock < 0 -> 0.

## Open
1. zzxt3's remaining rows: the formula and the prior are exact at the first call, so what is left is the timing of the
   inputs (which orders are in the stats when a row is read).
2. The compare in slot 7 (above m + s is matched, not read).
3. What 'ls' sets (likely the pre-open flag BYTE [0x1b8]); low priority.
