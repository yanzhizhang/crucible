# ZZOP (cte::TermZZOP)

Status: matches PM. 1204: zzop.a pearson 1.0000 (exact .992), zzop2.b 1.0000 (exact .999); zzop.i / zzop.j grade
exact (float32(engine) == PM) on every matched row of the 1202 capture.
Engine: sod.py loads the priors (zzop.h <- "ab", zzop.i <- "a", zzop.j <- "b").

Source: slot 3, slot 7, ctor (prior loader cd040 / 1367b0).

## State
Three averages of the shared rule (w = w*d + 1, s = s*d + x, d = 2^(-dt/hl)), all with hl = cfg, default 300:
C = Ema +0x108 (all trades), A = Ema +0x138 (buy), B = Ema +0x168 (sell).

## Start-up
Each average gets one update at t = 0 with its prior from ZZSQ samplerS: C <- "ab", A <- "a", B <- "b". A NaN prior is
skipped, which leaves that average unseeded. h / i / j = the three priors, constant all day.
Prior file: hstats/sod/HS300/ZZSQ/{D}/samplerS.nc under PM's prod root, named for the run date D (the file produced
after the previous session). It has one time row (stocks x 1 row x 8 fields), so I = 0.

## Update (slot 3), every trade inside the session gate
t = trading clock(rec+0x18).
- side byte rec+0x50 == 1: o = the buy order (rec+0x28; 0 -> return), looked up in the order table BEFORE the book
  applies this fill, so an order that the fill completes is still found (not found -> return, no update at all).
  x = rec+0x20 - o+0x18 = the order's age at the fill in exchange seconds. A.update(t, x);
  last_A = x - mean(A).
- side == 0xff: the same with the sell order (rec+0x30) and B; last_B = x - mean(B).
- other side: x = 0.
- Then always (unless a return above was taken): C.update(t, x); last_C = x - mean(C).
Means are taken after the update; mean = s / w, or x itself when w == 0.

## Output (slot 7), 10 values a..j
a = mean(A), b = mean(B), c = mean(C) (each 0 when w == 0);
d = last_A / a, e = last_B / b, f = last_C / c (0 when the denominator is 0);
g = (a == 0 && b == 0) ? 0 : (b - a) / (a + b);
h = prior ab, i = prior a, j = prior b.

## Open
None. (Settled by the grade on 1204: the lookup after the fill, the other order of the trade, and an age on the local
clock give zzop.a .973 / .438 / .926.)
