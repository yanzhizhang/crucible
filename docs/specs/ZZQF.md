# ZZQF (cte::TermZZQF + cte::DenoiSGraph)

Status: decoded; not yet validated (ZZQF keeps no .jz state, so only through the feature matrix / alpha).
Engine: research/engine/cpp/families/zzqf.hpp.

Source: ZZQF slots 5 / 7, ctor 0x10caf0; DenoiSGraph vtable 0x1b3f00 = 0x105bf0 / 0x105cc0 / 0x1070e0, add-point
0x106920; clock 0x132aa0. Constants 1e-10, -1, 1, 0.75, 3, 0.005, 0.01.

## Terms and config
10 terms (zzqf.q, zzqf2.q .. zzqf8.q, zzqf9, zzqf10). Keys: sthspan (int), sOrder (int), jumpval (float, or int on
zzqf9 / 10), ptdata (ZZDS samplerS, read by a base class; not used by the computation below), forOut (zzqf2.q only).
One DenoiSGraph per term. Values stay in the private constants file.

## Per snapshot (slot 5)
Session gate on the local time. t = trading clock 0x132aa0(record+0x20): x = fmod(t, 86400); x < 12600 -> x - 5400
(not clamped: pre-09:30 exchange stamps give negative clocks, 09:30:00.000 gives 0); 12600 <= x <= 18000 -> 7200;
x > 18000 -> x - 10800. Slot 5 has no clock check, so a snapshot with clock <= 0 that passes the local-time gate is
added.
Book: ask1 = [rec+0x48]->[+8], bid1 = [+0x20]. Mid only when both >= 1e-10, ask >= bid, mid > 0.
DenoiSGraph.add(t, log mid).

## DenoiSGraph
- Window: points older than t - h are dropped, h = sthspan (s).
- Estimate at x0 = the newest time. Weights Epanechnikov 0.75(1 - u^2), u = |x - x0| / h <= 1 (kernel name "m1" =
  tricube (1 - u^3)^3, never configured). sOrder 0: weighted mean. sOrder 1: local linear
  ((S2 - S1 x0) T0 + (S0 x0 - S1) T1) / D, D = S0 S2 - S1^2, falling back to the mean when n <= 2 or |D| < 1e-10.
- ZigZag on the estimate v with thr = jumpval (float) or 0.01 / N (int N; 0.005 if N <= 0). Going up: v > extreme
  extends it (t and v); extreme - v >= thr confirms it as a swing and reverses; else position = 1 - 2 (extreme - v) / thr.
  Mirrored going down (position = 2 (v - extreme) / thr - 1). A reversal sets position to -1 (from up) / +1 (from down).
- Swings are kept all day inside the DG. Slot 7 caps what it reads (below), so its "invalid len" guard (> 6) never fires.

## Outputs (slot 7)
List = reverse([confirmed swings oldest -> newest] + [pending extreme]), truncated to DG+0x8 + 1 = 6 entries: the
pending extreme, then the 5 newest swings.
- a = max |v_i - v_{i-1}| along that list;
- b = position;
- c_k = v_0 - v_k (v_0 = the pending extreme), k = 1..5; short lists repeat the last;
- d_k = the same on t;
- last = exp(estimate).
Fewer than 2 points: all 0.
Model columns use a, b, c1..c4. Consistent with the model's training ranges (feature_infos): no exact zeros in a,
distinct c1 / c2 / c3 ranges. A one-day grid rejected the variants "drop swings older than h" and "thr x 100".

## Open
1. Validation against PM output.
