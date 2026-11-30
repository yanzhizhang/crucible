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
