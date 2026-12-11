# ZZHI (cte::TermZZHI)

Source: slot 7 0xe68f0, book walk 81f50 (7b550 + invoker 0x7dd90), stats 85bb0, ctor.
Engine: zzhi_term in families/zzhi.hpp.

## Config
Terms zzhi, zzhi2. Keys: lvlId (int; <= 0 = all levels), ptdata = hstats ZZVC samplerS (previous day, 236 bins,
V = ab, cd, ef, a, c, e, b, d, f). Stateless across records: everything is computed in slot 7.
ZZVC per-bin fields: f158 = ab, f160 = a, f168 = b, f180 = ef, f188 = e, f190 = f (c, d read but unused).
Day aggregates via 0x1367b0 = the whole-day mean of the field over all bins of yesterday's file (absent stock: K[17aa20],
NaN in the engine): [0x1b0] = cd, [0x1b8] = c, [0x1c0] = d.
Reading: ab / a / b = mean resting order size (both / ask / bid), ef / e / f = its median, cd / c / d = its dispersion.

## Slot 7
Zero while the clock is <= 0.
Seek ZZVC to the row's local second (last row with label <= t); read the per-bin fields. Walk the first lvlId levels of
each side of the full-depth price book (81f50; its flag means "is ask"): misc::ob maps at impl+0x148 / +0x178, whose
levels hold two parallel int32 arrays x = order size in SHARES (remaining qty, truncated to int) and w = the number of
orders of that size.
The walk goes from the best price: a level whose price is within K[1760d0] = 1e-8 of the previous counted level is
skipped (duplicates); at most nlvl levels are counted; every (x, w) pair is merged into each target S (sorted x, w added
on equal x).
Three stat objects = int histograms (x, w): S1 = asks (this+0x300), S2 = bids (this+0x318), S3 = both (the ctor pushes
S1 + S3 into the ask walk's targets, S2 + S3 into the bid walk's). Each gives a weighted mean sum(x w) / sum(w) and a
weighted median (the middle of the cumulative weight; when sum(w) is even the two middle values are averaged as
doubles, so an odd sum gives .5).

## Outputs (clipped to [-10, 10]; 0 when the divisor is 0 or NaN)
a = mean_both / ab, b = mean_ask / a, c = mean_bid / b, d = med_both / ef, e = med_ask / e, f = med_bid / f,
g = (mean_both - ab) / cd, h = (mean_ask - a) / c, i = (mean_bid - b) / d,
j = (med_both - ef) / cd, k = (med_ask - e) / c, l = (med_bid - f) / d
(per-bin values from the ZZVC row with label <= t; cd / c / d = the day aggregate).

## Open
1. That the level's second int array is the count of orders of that size.
