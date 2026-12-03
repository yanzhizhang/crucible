# ZZHI (cte::TermZZHI): engine spec decoded from the runtime 

Sources: relay transcripts of 2026-11-29 (slot 7 0xe68f0, 81f50 book walk, 85bb0 stats). Open: the constant K[1760d0] of the level
skip test, which side feeds S1 / S2 / S3 (ctor pushes into this+0x300 / 0x318), the ZZVC field binding, [0x1b0 / 0x1b8 / 0x1c0].

## Config
Terms zzhi, zzhi2: lvlId (int; <= 0 = all levels), ptdata = hstats ZZVC samplerS (previous day, 236 bins, V = ab, cd, ef,
a, c, e, b, d, f). Stateless across records: everything is computed in slot 7.

## Slot 7
Seek ZZVC to t (last row with label <= t); read 8 fields f158 .. f190. Walk the first lvlId levels of each side of the
full-depth price book (81f50; its flag means "is ask"). Book side used here: misc::ob maps at impl+0x148 / +0x178, whose levels hold two parallel int32 arrays (read as x = order size
in lots, w = the number of orders of that size). The walk (7b550 + invoker 0x7dd90) goes from the best price: a level whose
price differs from the previous counted level by >= K[1760d0] is skipped; at most nlvl levels are counted; every (x, w) pair is
merged into each target S (sorted x, w added on equal x). Three stat objects S1 / S2 / S3 = int histograms (x, w), each giving a
weighted mean Σxw / Σw and a weighted median (the middle of the cumulative weight; the average of the two middle values when
Σw is even; int32 arithmetic). A = mean3, B = mean1, C = mean2, D = median3, E = median1, F = median2.

## Bindings (ctor)
ZZVC per-bin fields: f158 = ab, f160 = a, f168 = b, f180 = ef, f188 = e, f190 = f (c, d read but unused); day aggregates via
0x1367b0 = the whole-day mean of the field over all bins of yesterday's file (absent stock: K[17aa20], likely NaN): [0x1b0] = cd, [0x1b8] = c, [0x1c0] = d. K[1760d0] = 1e-8: levels at the same price as the
previous counted one are skipped (duplicates). S1 = asks (target this+0x300), S2 = bids (this+0x318), S3 = both (verified: ctor pushes S1 + S3 into the ask walk's
targets, S2 + S3 into the bid walk's).
Reading: ab / a / b = mean resting order size (both / ask / bid), ef / e / f = its median, cd / c / d = its dispersion.

## Outputs, clipped to [-10, 10], 0 when the divisor is 0
a = mean_both / ab, b = mean_ask / a, c = mean_bid / b, d = med_both / ef, e = med_ask / e, f = med_bid / f,
g = (mean_both - ab) / cd, h = (mean_ask - a) / c, i = (mean_bid - b) / d,
j = (med_both - ef) / cd, k = (med_ask - e) / c, l = (med_bid - f) / d
(per-bin values from the ZZVC row with label <= t; cd / c / d = the day aggregate). Open: that the level's two int arrays are
(order size, count).

## Grade F samples (2026-12-03, facts)
zzhi.b: engine = PM / 100.08 with order size in 100-share lots (1.27632 vs 0.0127528; 0.354791 vs 0.00354791); PM clips at 10.0.
So the level's size array is in SHARES (remaining qty). Engine changed to int(rem).
