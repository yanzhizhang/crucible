# ZZZL (cte::TermZZZL)

Engine: research/engine/cpp/families/zzzl.hpp; start-of-day inputs from research/engine/sod.py (zzzl_refs: keys
zzzl.beta, zzzl.x1..3 / u1..3 / y1..3 / v1..3, minute table ZZZLM with fields s1..s3, i1..i3).
Terms zzzl, zzzl2; outputs a..i: beta-hedged log return against reference points of the last 3 days.
Model columns: zzzl2.c, zzzl2.g, zzzl.f.

## Source
ZZZL slots 5 / 6 / 7, the ZZZL ctor and the shared hub loader (hub loop 1393c3). Session check 0x1336f0; sampler
0x133d50.

## Config
cfg keys per term: prevDays, blen, forH, hl, lvlIdxList, name. The engine reads blen and forH.
Index R = the universe's index: HS300 -> 399300.SZ (CSI 300 Index); lvlIdxList unset.

## Start-up (constructor + shared hub)
Day k = 1..prevDays is lag k: day 0 of the vectors = D-1, from a counter that starts at 1.
- Stock daily refs: X[k-1] = open(D-k), U[k-1] = close(D-k), from the stsfile daily dict (sdivDailyDict). Index:
  Y = open, V = close (sdivDailyIndexDict). NaN-initialised.
- Minute refs (1min_src-shaped nc, x[S, D, I, V], I = minute, I = 0 = 09:15): stock S_j = midPriceLastValid, index
  I_j = lastTradePrice, for lags j = 1..prevDays.
- Adjustment (stock only), cumulative, applied once before each lag's fill to open, close and the minute
  midPriceLastValid: scale(L) = ret_adj(D) * prod_{j=1..L} ret_adj(p_j), all from the SOD files (hub +0x110 =
  CEDxr4d/daily/<D>_SOD.nc; +0x148 / +0x180 / +0x1b8 = daily/p1 / p2 / p3/<D>_SOD.nc; variable ret_adj, by stock
  name). Lag L uses p_1..p_L inclusive: reproduce that as is, even though a textbook chain would stop at p_{L-1}.
  The loop stops early when lag - 1 >= this+0x220 (the days available). The EOD map (+0x230) is read after the scale
  but does not enter it. The in-place loop at 1393c3 is the checkpoint path (zzzl is not loadCp).
- Index refs (Y, V, I_j) are raw: the index pass has no scale.
- beta = PBeta from CEDxr4d/sod/barra/<D>_stats.nc, by stock name (hub map +0x1f8).

## Updates
- Stock snapshot (slot 5), in the local session windows and with t >= 0: px = rec+0x60 if > 0, else the book mid (both
  sides >= 1e-10 and side1 >= side2 -> average, else the valid side; no book -> rec+0x58). If flag +0x224:
  sample(t, px) into the blen-block sampler (0x133d50: k = floor(t / blen), last value per bin, skipped bins
  forward-filled). P = px.
- Index record (slot 6): only the record for 399300.SZ, x = rec+0x60 > 0. With t >= 0: sample into the index sampler.
  R = x when t >= 0, or at any time when forH is not set: with forH the record must pass the session check
  0x1336f0(time) before it counts; without it the pre-open records set R too.

## Output (slot 7), 9 values a..i
t = trading clock; t < 0 -> all 0. k = floor(t / blen), required 0 <= k < cap. m = floor(t / 60) + 15.
f(Pr, Rr) = log(P / Pr) - beta * log(R / Rr); 0 if any of P, R, Pr, Rr is 0, or either log is NaN.

| out | reference |
|---|---|
| a | stock / index sampled value of the current block k |
| b | open D-1 |
| c, d, e | minute m of lag 1, 2, 3 (stock midPriceLastValid, index lastTradePrice) |
| f | close D-2 |
| g | open D-2 |
| h | close D-3 |
| i | open D-3 |

close(D-1) is never read.

## Open
1. The purpose of the hub's EOD map (+0x230) is unread; it is not used by ZZZL's outputs.
