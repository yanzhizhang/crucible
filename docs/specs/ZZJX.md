# ZZJX (cte::TermZZJX): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xfaed0 rows 1-207 filtered, slot 7 0xfb290 rows 1-91 filtered).
Status: **partial**. Three terms; no ptdata. Sibling of ZZSA (same binned sampler 0x133d50).

## Slot 5 (snapshot, session windows; pre-open if BYTE [0x1f8])
P = mid of the best levels (one side when the other is invalid; ask < 1e-10 = missing).
- B@0xf8.push(clk, P) (binned series, as in ZZSA).
- [0x150] = last valid P; [0x158] = log(P / K) with K = 17afa8 (≈ 921.5, double 0x408cb5781daf1544; read as a fixed scale,
  see Open) or log of the binned value when available; non-finite → kept.
- member 0xfaba0(out vectors, this, x = P or [0x158]) builds two vectors (a local series window), released after use.

## Slot 7 (outputs)
1. faba0(this, [0x158]) → two vectors X, Y (window of the binned series and its time grid).
2. 0x134470 (on this+0x160 with X) and 0x134a10 (this+0x1c0, Y): fit / transform helpers (not yet read).
3. Nearest-point search over the resulting vector: for each element v, d = |v - [0x150]|; tracks the index of the
   smallest d (cmova), clamped with min(…, K 17afb0) and max(…, K 17c9e0); NaN-masked (andpd 174a00).
Outputs come from the selected index (price-level / support-resistance style distance of the current price to the
series' turning points).

## Open
1. Read faba0, 0x134470, 0x134a10 and slot 7 rows 92-162 for the output formulas.
2. Constants 17afa8 / 17afb0 / 17c9e0 meaning (scales or thresholds).
