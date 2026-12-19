# ZZOP (cte::TermZZOP)

Engine: research/engine/cpp/families/zzop.hpp (a..g); research/engine/sod.py loads the priors (h, i, j).
Terms zzop, zzop2; 10 outputs a..j each. cfg key: <term>.hl.

## Source
Slot 3, slot 7, ctor (prior loader cd040 / 1367b0).

## State
Three averages of the shared Ema rule (w = w*d + 1, s = s*d + x, d = 2^(-dt/hl)), all with hl = cfg:
C = Ema +0x108 (all trades), A = Ema +0x138 (buy), B = Ema +0x168 (sell).
last_A, last_B, last_C: the last pushed x minus the mean after that push.

## Start-up
Each average gets one update at t = 0 with its prior from ZZSQ samplerS: C <- "ab", A <- "a", B <- "b". A NaN prior is
skipped, which leaves that average unseeded.
Prior file: hstats/sod/HS300/ZZSQ/{D}/samplerS.nc under PM's prod root, named for the run date D (the file produced
after the previous session). It has one time row (stocks x 1 row x 8 fields), so I = 0.

## Slot 3 (every trade inside the session gate)
t = trading clock(rec+0x18); t <= 0 -> return.
- side byte rec+0x50 == 1: o = the ask order (rec+0x28, BOOK.md slot 5), i.e. the RESTING order of a buy-initiated
  fill, not the aggressor (0 -> return; the aggressor's age is far off, engine zzop.hpp), looked up in the order table BEFORE the book
  applies this fill, so an order that the fill completes is still found (not found -> return, no update at all).
  x = rec+0x20 - o+0x18 = the order's age at the fill in exchange seconds. A.update(t, x); last_A = x - mean(A).
- side == 0xff: the same with the bid order (rec+0x30), the resting order of a sell-initiated fill, and B; last_B = x - mean(B).
- other side: x = 0.
- Then always (unless a return above was taken): C.update(t, x); last_C = x - mean(C).
Means are taken after the update; mean = s / w, or x itself when w == 0.

## Slot 7 (output), 10 values a..j
No pre-open zeroing.
a = mean(A), b = mean(B), c = mean(C) (each 0 when w == 0);
d = last_A / a, e = last_B / b, f = last_C / c (0 when the denominator is 0);
g = (a == 0 && b == 0) ? 0 : (b - a) / (a + b);
h = prior ab, i = prior a, j = prior b (constant all day).

## Open
1. zzop2's own ptdata is not read; the engine seeds it from the same ZZSQ file as zzop.
