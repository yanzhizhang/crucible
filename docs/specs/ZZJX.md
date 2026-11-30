# ZZJX (cte::TermZZJX): engine spec decoded from the runtime (near-complete)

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

## Helpers (decoded 2026-11-30)
- faba0(this, x): if the binned series B@0xf8 has valid bins (finite, > 0, below K 17afa8), takes the window of the last
  DWORD [0x1d8] bins (0x133ca0) and returns the vector of log(B_k) - x (log price of each bin relative to the current log
  level x = [0x158]); new values are also appended to the member history [0x1e0..0x1f0] (count DWORD [0x1d4]).
- 0x134470(grid object, values): min / max of the values, clamped to [K 17c9e0, K 17afb0]; stores max / min at obj+0x8 /
  obj+0x10; fills the object's grid vector (size fixed at construction) with evenly spaced points
  g_i = min + i · (max - min) / (n - 1) (vectorised); then resets the attached count object (obj+0x60). I.e. it sets up a
  uniform price grid over the window's log-price range — a price histogram / profile.
- 0x134a10(obj, values): calls 0x1348e0 (per-grid-point density of the values; it builds std::function kernels —
  the 0x13b0e0 / 0x13b0d0 / 0x13b100 / 0x13c3e0 callbacks — and sums kernel(value, grid point)), then divides each grid
  density by the matching normaliser in obj+0x50 (0 where that is 0) and returns the normalised density vector.
So ZZJX = position of the current price within the recent log-price profile: the nearest grid level and its distance.

## Slot 7 outputs (rows 84-118, decoded)
Scan the window values v_i (the faba0 log-price vector): d_i = |v_i - [0x150]| (NaN-masked).
- i_near = argmin d_i (initial bound K 17afb0), i_far = argmax d_i (initial floor K 17c9e0).
- Map each to its grid cell via the int array at ([0x1c0] object)+0x18 (1-based cell index per value): c_near, c_far.
- out[0] = D[c_near - 1], out[1] = D[c_far - 1], where D is the normalised kernel density from 0x134a10.
Reading: how densely the recent price path visited the price level closest to now (a: "are we at a congested level") and
the farthest one (b). Values are densities, not prices.

## Open
1. The kernel in 0x1348e0 (callbacks 0x13b0e0 / 0x13b0d0 / 0x13b100 / 0x13c3e0; shape and bandwidth) and constants
   17afa8 / 17afb0 / 17c9e0. Third term output (if any) for the 3 cfg terms.
