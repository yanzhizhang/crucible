# ZZRG (cte::TermZZRG)

Status: complete.

Source: slot 5 0x10fb70, slot 7 0x111770. K 17a9a0 = 41550.0 (11:32:30), K 1790b8 = 1e-10.

## Members
Ema@0x100 (w [0x110], s [0x118]): EMA of the mid P. Ema@0x130 (w [0x140], s [0x148]): EMA of (P - m)^2.
BYTE [0x160]: pre-open flag.

## Slot 5 (snapshot)
1. tod = (int(t) + 28800) mod 86400 + frac(t) (t = rec+0x18; magic 0x1845c8a0ce512957 / imul 86400).
   Run only for tod in [34199.99999, 41550] (K 17a998 / 17a9a0) or [K 17a9a8, K 17a9b0] (afternoon window; the same
   pair other terms use).
2. clk = trading clock (0x132aa0); clk <= 0 -> skip unless BYTE [0x160].
3. P = mid of the best bid / ask from the level block (rec+0x48 ...): 0.5 * (bid + ask) (K 176480); one side when the
   other is invalid (K 1790b8 = 1e-10, NaN checks); P NaN -> skip.
4. Ema@0x100.push(clk, P).
5. m = [0x118] / [0x110] (after the push, so it includes P); m = 0 when [0x110] == 0. d = P - m.
6. Ema@0x130.push(clk, d * d / m) (tail call 0x1329d0): the squared deviation divided once by the level m. Matched, not
   yet located in the binary (the second divsd in slot 5 is still to read). Evidence, 1204: with d * d pushed, PM / ours
   = price^-0.4999 over 300 stocks (corr -1.0000); pushing d * d / m gives exact .9999, pearson 1.000. d * d / P gives
   exact .014, and dividing the output's variance by m gives .013.

## Slot 7 (output)
Zero before the open. W = [0x140]; out = ssqrt([0x148] / W) (signed square root; the argument is >= 0 here);
W = 0 -> out = 0.
Reading: out = sqrt(EMA((P - EMA(P))^2 / EMA(P))): an EMA volatility of the mid around its own EMA, scaled by
1 / sqrt(price level).

## Open
Where the division by m sits in slot 5 (the push matches; the instruction is not yet read).
