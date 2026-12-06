# ZZUC (cte::TermZZUC)

Status: matches PM. 1204 (0d3378e): zzuc.c / d / f pearson 1.0000, exact share .993.
Engine: hob::aos_s / aos_n (hob.hpp), fed by the book's order-time cross: the size (int) of each order that comes to rest,
[1] asks, [2] bids, [0] both, gated to the AOS window, never cleared.

Source: slot 5 0x1185d0..0x1189a8, slot 7 0x1189b0, ctor 0x11eac9..0x11f2d0 (0x11eb32, 0x11f1c0..0x11f2d0);
AOS vtable 0x1b1970, update 0x7e210; hob impl 0x88fe4..0x894ae.
One term; ptdata = hstats ZZUG samplerS (daily). Shares the stat objects of ZZHI (weighted mean / median, 0x85bb0).

## Config
cfg keys: type, hl, blen, ptdata -> hstats/sod/HS300/ZZUG/YYYYMMDD/samplerS.nc (V = ab, a, b, cd, c, d).
blen = bin width of the binned sampler B@0x198 (new-bin trigger); hl = half-life of all six Ema below.
Ctor field lookups (0x136230, names from 0x161de0 defaults, tail-shared strings): F0 / F1 / F2 = 'ab' / 'a' / 'b'
(DWORD [0x110] / [0x114] / [0x118]); D0 / D1 / D2 = 'cd' / 'c' / 'd'.
D0 / D1 / D2 = [0x170] / [0x178] / [0x180] are written only in the ctor: 0x1367b0(ZZUG, "cd" / "c" / "d") = the
whole-day mean of yesterday's file (as ZZHI's [0x1b0..0x1c0]). Slot 5 re-seeks only F0..F2.

## O = misc::hob::AOS ([0x108])
- Ctor 0x11eb32: [0x108] = dynamic_cast<IOb -> typeinfo 0x1b5218 = N4misc3hob3AOSE>.
- AOS vtable 0x1b1970: 0x7a420 / 0x7a520 dtors, 0x7e210 update, 0x7a280 x3 no-op, 0x7a200 / 210 / 220 / 230, 0x7a350.
- 0x7e210(this, rec): tod = local seconds of rec+0x18 (+28800 mod 86400, fraction kept); continue only if tod in
  [34200, 41400] or [46800, 53820] and rec+0x38 > 0. S = [[[[this+8]+0x48]+0x30]+0xf0]; byte S[0] != 1 only prints a
  short diagnostic. For each order pointer p in vector S+0x48..+0x50: hist O+0x10 and O+0xe0 += int([p+8]); for
  S+0x90..+0x98: O+0x78 and O+0xe0.
- Who fills S = [impl+0xf0] (hob impl): S+0x48 / S+0x90 = the orders that come to rest (allocated at 0x89420 -> 0x890a6
  and inserted at their level: level qty += [o+8], count += 1) on the ask / bid side. Resting orders consumed by a match
  push nothing. Settled by the grade: this reading gives c / d / f pearson 1.0000; reading S+0x90 as matched resting
  orders gives .03 / .52 / .09. The same code pushes the level-update entry into S+0xd8 (lvlPlain's input).
- So the three histograms (dirty flags +0x40 / +0xa8 / +0x110; weighted means M_a = O+0x68, M_b = O+0xd0,
  M_ab = O+0x138 via 0x85bb0) hold the sizes of the orders that came to rest: a = asks, b = bids, ab = both. They
  accumulate over the whole day (window-gated) and are not snapshot queues. AOS also takes records before the first
  ZZUC push, so the first bin is not always empty.
- Units: order size in lots.

## Slot 5 (snapshot)
1. Gate: 0x1336f0(rec time) session gate, then clock 0x132aa0 > 0 or BYTE [0x1d8] (flag not set by cfg).
2. B@0x198.push(clk, rec+0x60 = last price) (0x133d50, as ZZSA).
3. When the bin index DWORD [0x1b8] advances past [0x190] (a new bin):
   - seek ZZUG ([0x100]) to rec time; F0 = [0x120], F1 = [0x128], F2 = [0x130].
   - refresh the three histograms of O with 0x85bb0.
   - R1 = [0x140], R2 = [0x158]: each three Ema objects (stride 0x30: weight +0x10, sum +0x18).
     R1: Ema0 <- M_ab - F0 'ab', Ema1 <- M_a - F1 'a', Ema2 <- M_b - F2 'b'.
     R2: the same divided by D0 / D1 / D2 and clipped to [-10, 10] (K 17bd48 / 17bd40); zero / NaN D: no push.
   - The histograms of O are not cleared per bin: the means are over every rested order of the day so far (the grade:
     clearing per bin lowers zzuc.d from .52 to .20 under the earlier list reading).

## Slot 7 (outputs a..f)
Seek ZZUG to t first; each output 0 when its weight is 0.
- a, b, c = cbrt(s / w) of R1's three Ema (always cube root);
- d, e, f = s / w of R2's three Ema (plain).
Model columns: zzuc.c = cbrt(EMA of M_b - F_b), zzuc.d = EMA of z_ab, zzuc.f = EMA of z_b (b = bids, ab = both).

## Open
1. Exact share .993, not 1: the remaining rows are not characterised.
