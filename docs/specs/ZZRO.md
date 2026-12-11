# ZZRO (cte::TermZZRO)

Engine: research/engine/cpp/families/zzro.hpp. Two terms (zzro, zzro2), outputs a..f: a depth micro-price D over the
book's first levels against the best-level mid P. cfg keys: <term>.hl, <term>.lvlId; no ptdata.

## Source
Slot 5 0x112ce0, member 0x1127b0, slot 7 0x112fe0 (vtable relocations at 0x1b4248 / 0x1b4258).
Book = [this+0x100] (the per-level book of ZZYJ / ZZAL: side vectors at book+0x10 and book+0x28, levels 0x30 bytes).
nlvl = DWORD [this+0x1b0] (lvlId; negative = all levels, INT_MAX). Half-life of the three Emas = cfg hl.

## Member 0x1127b0: depth price D
Copy the first nlvl levels of each side (A = book+0x10 side, B = book+0x28 side). With f0 = level [+0], f1 = level [+8]:
SA = sum_A f0, SB = sum_B f0, MA = sum_A f1 * f0 / SA, MB = sum_B f1 * f0 / SB (terms skipped when the sum is <= 0);
D = (SA * MB + SB * MA) / (SA + SB). If SA + SB == 0, D = 0.
Engine: the weight is the level's qty and the averaged field its price, so D = each side's size-weighted price weighted
by the opposite side's size (a micro-price over nlvl levels).

## Slot 5 (snapshot; session windows on the local time, as ZZYJ slot 2; pre-open only if BYTE [0x1e8])
- P = [0x1a0] = mid of the best levels (one side when the other is invalid; NaN K 17aa20 when neither), kept when
  invalid.
- clk = trading clock (0x132aa0).
- Ema@0x110.push(clk, P); then D = 0x1127b0() and Ema@0x140.push(clk, D) (shared Ema 0x1329d0(obj, xmm0 = clk,
  xmm1 = value)).
- If [0x1a8] (previous D) != 0: r = log(D / [0x1a8]); Ema@0x170.push(clk, r); running stats S@0x1b8.push(r)
  (0x135ec0: min / max / mean / n / var / sum x^2). Then [0x1a8] = D.
- One side of the book empty (PM_QUIRKS 28): there is no D; nothing of D or r is pushed and the previous D is kept.
  The push of P goes on.

## Slot 7 (outputs a..f)
Before the open (clk <= 0) the outputs are zeroed (unless the pre-open flag). Else D = 0x1127b0();
Ea = [0x128] / [0x120] = Ema(P), Eb = [0x158] / [0x150] = Ema(D). A zero divisor or non-finite value gives 0.
- a = log(D / P)
- b = log(D / Ea)
- c = log(Eb / P)
- d = log(Eb / Ea)
- e = [0x188] / [0x180] = Ema of the log-changes r (Ema@0x170)
- f = signed sqrt of [0x1d8] (S.var, population variance): the standard deviation of r since the open
log = libm log (plt 0x1b240); signed sqrt as in ZZYJ (negative input -> -sqrt|x|).
One side of the book empty: no output is written; the six columns stand at the values of the last two-sided row
(PM_QUIRKS 28).

## PM quirks kept
PM_QUIRKS 28 (one-sided book). CRUCIBLE_ONE_SIDE=0 selects the engine's old handling.

## Open
1. Which level field is price and which qty in 0x1127b0 (f0 vs f1) is not read; ZZAL reads [+0] as price and [+8] as
   qty. The engine uses qty as the weight.
