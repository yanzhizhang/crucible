# ZZAG (cte::TermZZAG): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xc3c70 unfiltered 1-365, lambda invokers 0xc2a40 / 0xc2c00 + managers
0xc2bc0 / 0xc2d80). Status: **spec**; open points at the end. Stateless across records: only slot 7 has own code.

## Config
Two terms (zzag, zzag2): lvlId (DWORD [0x190]; <= 0 or negative = all levels, INT_MAX). Model uses zzag2.a / c / e / f.
Book = [this+0xf8]: the per-order queue book (as ZZYJ's 868c0): side vectors at book+0x10 and book+0x28, levels 0x30 bytes,
each level holding an order vector (orders 0x20 bytes, order time at [+0x10]).

## Slot 7 (outputs a..f)
Before the open (clk <= 0) the outputs are zeroed unless BYTE [0x194]. t = slot 7's 2nd double (raw time; age = t - o[+0x10]).
1. Reset accumulators [0x100..0x188] (count-like members to NaN K 17aa20, sums to 0).
2. Over ALL levels of side A (book+0x10) then side B (book+0x28), for every order: run the lambda (incremental moments).
   Both invokers are the same Welford update of x = age and y = qty-weighted age, with min / max tracking:
   - A orders → set 1: n [0x118], mean [0x110], M2 [0x128], min [0x100], max [0x108], plus the weighted set [0x140..0x158]
   - B orders → set 2: [0x170..0x188], min / max [0x160] / [0x168]
   (variance members: [0x120] = M2 / n for set 1, [0x150] weighted; [0x180] for set 2.)
3. mean = [0x110], sd = sqrt([0x120]) (if [0x120] > 0). Band = [mean - sd, mean + sd] on age.
4. Over the first nlvl levels of each side, count orders by age vs the band: in side A, below / inside / above → xmm4 / xmm8 /
   xmm9 counters; side B similarly → xmm3 / xmm7 / xmm6 (+1.0 per order).
Outputs (out = [this+0x40]); each imbalance is (A - B) / (A + B), 0 when both are 0:
- a = (A_young - B_young) / (A_young + B_young)
- b = (A_mid - B_mid) / (…)
- c = (A_old - B_old) / (…)
- when the band is degenerate (n = 0): a = mean age, b..f = sqrt of the variance members (sd of set 1, weighted set 1,
  set 2, weighted set 2; 0 for a non-positive variance).
- d / e / f (normal path): sd of age for set 1 / weighted set 1 / set 2 (sqrt of [0x120] / [0x150] / [0x180]).

## Open
1. Exact mapping of the three band counters to outputs a / b / c (young / mid / old order) and which side is A (book+0x10 =
   bids per the 868c0 convention).
2. Whether the qty weight is o[+0x8] (as in 868c0's walk) and whether step 2 is restricted to nlvl levels too.
3. The degenerate path (rows 436-485, sqrt libcalls) only for NaN / negative variances.

## Closure 2026-12-03 (97 listing slot 7 0xc3c70..0xc44e9, lambdas 0xc2a40 / 0xc2c00; facts) -- supersedes the sections above
Args: first double -> 0x132aa0 (clk; clk <= 0 and BYTE [0x194] == 0 -> memset the 6 outputs to 0, 0xc429e); second double ->
[rsp+0x38], captured by both lambdas. The band loop (0xc3f9d / 0xc404d) takes age from the FIRST double ([rsp]).
Three stat blocks, each {min, max, mean, n, var, S2} at 0x100 / 0x130 / 0x160 (reset 0xc3cc2..0xc3d33):
- lambda 0xc2a40 (all levels of book+0x10): x = t2 - o[+0x10] -> blocks 0x100 and 0x130;
- lambda 0xc2c00 (all levels of book+0x28): same x -> blocks 0x100 and 0x160.
Update (no weight): n += 1; mean = (1 - 1/n) mean + x / n; S2 += x^2; var = S2 / n - mean^2; min / max tracked.
Path select (0xc3ec1): ebx = DWORD [0x190] (lvlId); == 0 -> 0xc41c9; < 0 -> INT_MAX (cmovs, all levels).
- lvlId == 0: out = (mean_0x100, ss(var_0x100), mean_0x130, ss(var_0x130), mean_0x160, ss(var_0x160)),
  ss = sign-preserving sqrt (var < 0 -> andpd abs, sqrtsd, xorpd sign: -sqrt(|var|); 0 -> 0).
- otherwise: sd = ss(var_0x100), lo = mean_0x100 - sd, hi = mean_0x100 + sd; over the first lvlId levels of each side count
  orders: age > hi -> old, age < lo -> young, else mid (book+0x10 side: xmm4 / xmm9 / xmm8; book+0x28: xmm3 / xmm6 / xmm7).
  out[0] = (old_28 - old_10) / (old_10 + old_28), out[1] = mid, out[2] = young, same form; 0 when both counts are 0.
  out[3..5] are not written on this path (stay at their initial 0).
So the old "degenerate band" reading was the lvlId == 0 path, and there is no qty weight. Engine (2026-12-03): book+0x10 =
BIDS (as found for ZZYJ / ZZAL), age on the local clock (as graded for ZZYJ). PM 1202 sid 601872 09:30:00:
zzag2.a / .c / .e = 284.2151 / 284.2146 / 284.2158 = mean age, both / one side / other side (orders from the call auction).

## Grade J 2026-12-03 (532d56c, UNHOLD, 1202) and the fix that followed
- zzag2.a (both-sides mean age) 0 -> .393 exact (median |err| 3.05); zzag.a .006 -> .416; zzag2.c / .e / .f stayed 0.
- Samples (facts): PM zzag2.c = engine zzag2.e and PM e = engine c (sid 301165 14:-- : 2555.33 / 2663.41 swapped; sid 975 the
  same) -> for ZZAG book+0x10 = ASKS (the lvlPlain convention of ZZOW.md), block 0x130 = asks, 0x160 = bids.
- Afternoon rows: PM ages exceed the engine's lunch-free ages by up to 5400 s (sid 600066 at 14:21:55: 12189 vs 8395;
  300628: 10653 vs 5543) -> age = raw now - raw arrival = local WALL seconds; 0x132aa0 only gates the call.
- Slot 7 zeroes all six stat blocks at entry (0xc3cc2..0xc3d33, movups 0x100..0x180), so blocks are per call.
Fix: walk asks first, (mean, sd) order = all, asks, bids; band imbalance = (bids - asks) / (...); age on the wall clock
recovered from the lunch-free clock (x <= 7200 -> x, else x + 5400).
