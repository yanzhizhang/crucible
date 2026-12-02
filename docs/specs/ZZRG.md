# ZZRG (cte::TermZZRG): engine spec decoded from the runtime (complete)

Sources: relay 2026-11-30 (slot 7 0x111770, 61 rows); 97 listing 2026-12-02 slot 5 0x10fb70 (128 instr).
Status: **complete**. K 17a9a0 = 41550.0 (11:32:30), K 1790b8 = 1e-10 (read on 97).

Supersedes the earlier reading: there is NO 1 / m^2 scaling. The only divsd in slot 5 is the Ema mean s / w; the
quantity pushed is the plain squared deviation in price units.

## Members
Ema@0x100 (w [0x110], s [0x118]): EMA of the mid P. Ema@0x130 (w [0x140], s [0x148]): EMA of (P - m)^2.
BYTE [0x160]: pre-open flag.

## Slot 5 (snapshot)
1. tod = (int(t) + 28800) mod 86400 + frac(t) (t = rec+0x18; magic 0x1845c8a0ce512957 / imul 86400).
   Run only in tod in [34199.99999, 41550] (K 17a998 / 17a9a0) or [K 17a9a8, K 17a9b0] (afternoon window; the
   same pair other terms use).
2. clk = trading clock (0x132aa0); clk <= 0 -> skip unless BYTE [0x160].
3. P = mid of the best bid / ask from the level block (rec+0x48 ...): 0.5 * (bid + ask) (K 176480); one side when the
   other is invalid (K 1790b8 = 1e-10, NaN checks); P NaN -> skip.
4. Ema@0x100.push(clk, P).
5. m = [0x118] / [0x110] (AFTER the push, so it includes P); m = 0 when [0x110] == 0. d = P - m.
6. Ema@0x130.push(clk, d * d)  (tail call 0x1329d0).

## Slot 7 (output)
Zero before the open. W = [0x140]; out = ssqrt([0x148] / W) (signed square root; the argument is >= 0 here);
W = 0 -> out = 0.
Reading: out = sqrt(EMA((P - EMA(P))^2)), an EMA volatility of the mid around its own EMA, in price units
(yuan, not relative). Cross-sectional use therefore carries the price level unless the model normalises it.
