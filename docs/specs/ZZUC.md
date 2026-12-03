# ZZUC (cte::TermZZUC): engine spec decoded from the runtime (complete)

Sources: relay transcripts of 2026-11-30 (slot 5 0x185d0 filtered 1-124, slot 7 0x189b0 filtered 1-83). Status: **complete** (97 listings 2026-12-02: slot 7 0x1189b0, 86 instr; ctor around 0x11eac9).
One term; ptdata = hstats ZZUG samplerS (daily). Shares the stat objects of ZZHI (weighted mean / median, 0x85bb0).

## Slot 5 (snapshot)
1. 0x1336f0(rec time) then trading clock; the binned sampler B@0x198.push(clk, rec+0x60 = last price) (0x133d50, as ZZSA).
2. When the bin index DWORD [0x1b8] advances past [0x190] (a new bin):
   - seek ZZUG ([0x100]) to rec time; F0 = [0x120], F1 = [0x128], F2 = [0x130] (fields DWORD [0x110] / [0x114] / [0x118]).
   - Object O = [0x108] holds three histogram stats S (dirty flags +0x40 / +0xa8 / +0x110, as ZZHI's S objects); refresh
     each with 0x85bb0 -> values M0 = O+0x68, M1 = O+0xd0, M2 = O+0x138 (weighted means).
   - Push the deviations into two rolling objects (virtual call [obj]->push(x, *)): R1 = [0x140] gets (M0 - F0), (M1 - F1),
     (M2 - F2); R2 = [0x158] gets z_i = (M_i - F_i) / D_i with D_0 = [0x170], D_1 = [0x178], D_2 = [0x180] (three ZZUG
     dispersion fields), each clipped to [-10, 10] (K 17bd48 / 17bd40); a zero / NaN dispersion skips the push.
   - Afterwards the three histograms of O are cleared (counts [O+0x130] = 0, results zeroed): they are per-bin stats,
     rebuilt from the book each bin (same S objects as ZZHI: order-size histograms of ask / bid / both).
## Slot 7 (outputs a..f)
Seek ZZUG to t. With R1 = [0x140] (fields +0x10 / +0x40 / +0x70 = three running means) and R2 = [0x158] (fields +0x10 /
+0x40 / +0x70), each output is 0 when its source is NaN:
- a, b, c = R1 means of the three deviations
- d, e, f = R2 means (scaled deviations)
Alternative path (## Closed 2026-12-02 (97 listings)
cfg keys: type, hl, blen, ptdata -> hstats/sod/HS300/ZZUG/YYYYMMDD/samplerS.nc (V = ab, a, b, cd, c, d).
Ctor field lookups (0x136230, names from 0x161de0 defaults, tail-shared strings): F0 / F1 / F2 = 'ab' / 'a' / 'b'
(DWORD [0x110] / [0x114] / [0x118]); D0 / D1 / D2 = 'cd' / 'c' / 'd' (the dispersion fields read into [0x170..0x180]).
blen = bin width of the binned sampler B@0x198 (new-bin trigger); hl = half-life of all six Ema below.
Histograms of O: M0 / M1 / M2 pair with ab / a / b, i.e. the weighted mean order size of both sides / asks / bids
(ZZHI's S3 / S1 / S2: (x = order size in lots, w = orders of that size) over the full-depth book), rebuilt each bin.
R1 = [0x140] and R2 = [0x158] are each three Ema objects (stride 0x30: weight +0x10, sum +0x18); R1 gets
M_i - F_i, R2 gets clip((M_i - F_i) / D_i, -10, 10) (zero / NaN D_i: no push).
Slot 7 (seek ZZUG to t first; each output 0 when its weight is 0):
- a, b, c = cbrt(s / w) of R1's three Ema (always cube root -- there is no plain-vs-cbrt flag);
- d, e, f = s / w of R2's three Ema (plain).
Model columns: zzuc.c = cbrt(EMA of M_bid - F_b), zzuc.d = EMA of z_both, zzuc.f = EMA of z_bid. No open items.

## 97 read 2026-12-03 (slot 5 0x1185d0..0x1189a8 in full, ctor 0x11f1c0..0x11f2d0)
- Gate: 0x1336f0(rec time) session gate, then clock 0x132aa0 > 0 or BYTE [0x1d8] (engine's t > 0 matches; flag not set by cfg).
- Pushes: R1 Ema0 <- M[O+0x138] - F0 'ab', Ema1 <- M[O+0x68] - F1 'a', Ema2 <- M[O+0xd0] - F2 'b'; R2 the same divided by
  D0 / D1 / D2 and clipped to [-10, 10] (zero / NaN D: no push). O's stats in order = asks, bids, both (ZZHI S1 / S2 / S3),
  so the pairing both / ask / bid <-> ab / a / b holds.
- D0 / D1 / D2 = [0x170] / [0x178] / [0x180] are written ONLY in the ctor: 0x1367b0(ZZUG, "cd" / "c" / "d") = the whole-day
  mean of yesterday's file (as ZZHI's [0x1b0..0x1c0]); slot 5 re-seeks only F0..F2. Engine changed from the per-bin seek.
- Units: order size kept in lots for ZZUC (grade I2 09:30 sample: PM c = -13.85, engine in lots -13.80; shares would be far off).

## O = misc::hob::AOS (97 read 2026-12-03, facts unless marked)
- ZZUC ctor 0x11eb32: [0x108] = dynamic_cast<IOb -> typeinfo 0x1b5218 = N4misc3hob3AOSE> (not lvlPlain 0x1b52c8).
- AOS vtable 0x1b1970: 0x7a420 / 0x7a520 dtors, 0x7e210 update, 0x7a280 x3 no-op, 0x7a200 / 210 / 220 / 230, 0x7a350.
- 0x7e210(this, rec): tod = local seconds of rec+0x18 (+28800 mod 86400, fraction kept); continue only if tod in
  [34200, 41400] or [46800, 53820] and rec+0x38 > 0. S = [[[[this+8]+0x48]+0x30]+0xf0]; byte S[0] != 1 only prints a short
  diagnostic. For each order pointer p in vector S+0x48..+0x50: hist O+0x10 and O+0xe0 += int([p+8]); for S+0x90..+0x98:
  O+0x78 and O+0xe0. ZZUC slot 5 reads the means at a new bin, pushes, then clears O.
- So M is accumulated over the records of the previous bin, not taken from one book state; PM's 09:30 values are exactly -F
  (grade L samples), i.e. the first bin is empty.
- Guessed (engine 2026-12-03): S+0x48 / S+0x90 = the snapshot's best-level order queues (feitu buy/sellLevelQueueNo01), taken
  as the engine book's first 50 orders at each touch on each in-session snapshot, after the family slot; list 1 = asks
  (probe CRUCIBLE_ZZUC_AOS_SWAP=1). zzuc.d (both sides) does not depend on the side guess.
- Grade M (139e0bc, 2026-12-03): zzuc.c / d / f 0 -> .0006 / .0005 / .0006 only. Samples refute "first bin empty" in general:
  09:30:00 PM zzuc.c 603260 = +4.32 (engine -9.72 = -cbrt(F)), zzuc.d sid 408 = +2.03 (engine -0.35); earlier 601872 / 600019 /
  688041 / 600028 / 600489 were about -F. So AOS takes records before the first ZZUC push for some stocks (orders / trades at
  09:30:00.x?), i.e. 0x7e210 runs on non-snapshot records and S+0x48 / S+0x90 are not (only) the snapshot queues. Open: who
  fills S ([impl+0xf0]) and its two order-pointer vectors.
- WHO FILLS S (97 read 2026-12-03, hob impl 0x88fe4..0x894ae): the record's order handling pushes order pointers into
  S = [impl+0xf0]: S+0x48 <- the order allocated (0x89420 -> 0x890a6) and inserted at its level (level qty += [o+8],
  count += 1) = orders that come to REST; S+0x90 <- an existing order found in map [impl+0x48] after its state byte [o+1] = 2,
  inside the loop that walks the opposite levels comparing prices (0x89382..0x89407) = resting orders taken by a MATCH
  (read as fills; not proven). The same code pushes the level-update entry into S+0xd8 (lvlPlain's input). So AOS a = sizes of
  orders that rested, b = sizes of matched resting orders, both = all, accumulated per bin -- not ask / bid sides, not snapshot
  queues. Engine (this commit): hob::aos_s / aos_n fed from add (rest) and fill (resting side, qty before the fill), gated to
  the AOS window; probe CRUCIBLE_AOS_B=cancel feeds b from cancels instead.
