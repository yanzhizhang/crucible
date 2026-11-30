# ZZRO (cte::TermZZRO): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 5 0x12ce0 unfiltered 1-168, member 0x1127b0 rows 1-229, slot 7 0x12fe0
unfiltered 1-240). Status: **spec** (outputs decoded); open points at the end.

## Config
Two terms (cfg keys as in the dossier: hl / lvlId; no ptdata). Own slots: 5 (snapshot, 170 rows), 7 (outputs, 251).
Book = [this+0x100] (the per-level book of ZZYJ / ZZAL: side vectors at book+0x10 and book+0x28, levels 0x30 bytes);
nlvl = DWORD [this+0x1b0] (lvlId; negative = all levels, INT_MAX).

## Member 0x1127b0: depth price D
Copy the first nlvl levels of each side (A = book+0x10 side, B = book+0x28 side). With f0 = level [+0], f1 = level [+8]:
SA = Σ_A f0, SB = Σ_B f0, MA = Σ_A f1 · f0 / SA, MB = Σ_B f1 · f0 / SB (terms skipped when the sum is <= 0);
D = (SA · MB + SB · MA) / (SA + SB), i.e. each side's level average weighted by the opposite side's size (a micro-price
over nlvl levels). If SA + SB == 0, D = 0.

## Slot 5 (snapshot; inside the trading-session windows only, as in ZZYJ slot 2; pre-open only if BYTE [0x1e8])
- P = [0x1a0] = mid of the best levels (one side when the other is invalid; NaN K 17aa20 when neither), kept when invalid.
- clk = trading clock (132aa0). D = 0x1127b0().
- Ema@0x110.push(clk, P), then D = 0x1127b0() and Ema@0x140.push(clk, D) (shared Ema 0x1329d0(obj, xmm0 = clk, xmm1 = value), half-life = cfg hl).
- If [0x1a8] (previous D) != 0: r = log(D / [0x1a8]); Ema@0x170.push(clk, r); running stats S@0x1b8.push(r) (0x135ec0:
  min / max / mean / n / var / Σx²). [0x1a8] = D.

## Slot 7 (outputs a..f)
Before the open (clk <= 0) the outputs are zeroed (unless the pre-open flag). Else D = 0x1127b0(); Ea = [0x128] / [0x120]
= EMA(P), Eb = [0x158] / [0x150] = EMA(D). A zero divisor or non-finite value gives 0.
- a = log(D / P)
- b = log(D / Ea)
- c = log(Eb / P)
- d = log(Eb / Ea)
- e = [0x188] / [0x180] = EMA of the log-changes r (Ema@0x170)
- f = signed sqrt of [0x1d8] (S.var): the standard deviation of r since the open
log = libm log (plt 1b240); signed sqrt as in ZZYJ (negative input -> -sqrt|x|).

## Open
1. Which level field is price and which qty in 0x1127b0 (f0 vs f1); ZZAL reads [+0] as price and [+8] as qty.
2. The two cfg terms' differing hl / lvlId values stay on 97.
