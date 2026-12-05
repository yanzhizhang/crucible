# ZZXT (cte::TermZZXT)

Status: band path matched (zzxt .911 / pearson .99987 on 1204); the lvlId == 0 formula is open (best pearson .979). Six cfg terms (zzxt .. zzxt6), each one output (out[0]); ptdata = hstats ZZUG.
Model columns: zzxt3, zzxt5.

Source: slot 2 0x12a820, slot 7 0x12aa30, ctor 0x12f05a. Sqrt plt 0x1b6d0.

## Ctor
- DWORD [0x130] = cfg 'lvlId' (string 0x17a38f, len 5). lvlId is the mode: lvlId != 0 -> band-count path (negative =
  all levels); lvlId == 0 -> the signed-sqrt / ZZUG 'cd' path.
- Other cfg keys read: 'ls', 'hl', 'name'.
- [0x1b0] = ZZUG samplerS 'cd' (via 0x1367b0; sod hstats, day folder as the other ZZUG users).
- lvlId sign per term: zzxt, zzxt2 negative; zzxt3, zzxt4 zero; zzxt5, zzxt6 positive. So zzxt3 uses the mode-0
  formula and zzxt5 the band count.

## Slot 2 (per order record; session windows + trading clock, exactly ZZYJ slot 2)
Order SIZE x (> 0 only; pre-open only if BYTE [0x1b8]); matched, the field was read as the price rec+0x38. S@0x100 running stats (0x135ec0: mean [0x110],
var [0x120]). Ema@0x140.push(clk, mean) and Ema@0x170.push(clk, ssqrt(var)) (shared Ema, half-life = cfg hl;
ssqrt = signed sqrt). m = EMA(mean) = [0x158] / [0x150], s = EMA(std) = [0x188] / [0x180].

## Slot 7 (one output)
- lvlId != 0: over the first lvlId levels (negative = all) of each side of the per-order queue book [0xf8], count
  resting orders with remaining shares o[+0x8] > m + s: CA (bids), CB (asks). out = (CA - CB) / (CA + CB); 0 when both
  are 0. Evidence, 1204 zzxt exact / pearson: price band [m - s, m + s] .0002 / .71; size axis inside the band .0002 /
  .816 (sign flipped -.816); rem-weighted inside .0001 / .864; outside the band .905 / .99989; above m + s .911 / .99987.
- lvlId == 0: r = (a - b) / c with c = [0x1b0] (cd) or the EMA std, then a signed square root (sqrt on |r|, sign
  restored; NaN -> libm path). The engine uses out = (mean - m) / cd on the size stats, the best match so far. 1204
  zzxt3 exact / pearson / spearman: price stats ssqrt((m - mean) / cd) .00002 / -.10 / -.06; size stats
  ssqrt((m - mean) / cd) -.707 / -.9998; ssqrt((mean - m) / cd) .707 / .9998; (mean - m) / cd .0005 / .979 / .9998;
  (mean - m) / s .767; (mean - m) / ZZUG m .935; mean - m .41. m / s come from the Emas when their weights are
  non-zero, else the raw running stats.

## Open
1. Exact a / b / c in the lvlId == 0 formula: the order is right (spearman .9998), the scale is not.
2. The compare in slot 7 (above m + s is matched, not read).
3. What 'ls' sets (likely the pre-open flag BYTE [0x1b8]); low priority.
