# ZZQF (cte::TermZZQF + cte::DenoiSGraph)

Engine: research/engine/cpp/families/zzqf.hpp. Per term: log mid -> kernel smoother over a time window -> ZigZag
swings. ZZQF keeps no .jz state.

## Source
ZZQF slots 5 / 7, ctor 0x10caf0; DenoiSGraph vtable 0x1b3f00 = 0x105bf0 / 0x105cc0 / 0x1070e0 (smoother), add-point /
swings 0x106920; clock 0x132aa0. Constants 1e-10, -1, 1, 0.75, 3, 0.005, 0.01.

## Terms and config
10 terms (zzqf.q, zzqf2.q .. zzqf8.q, zzqf9, zzqf10). Keys: sthspan (int), sOrder (int), jumpval (float, or int on
zzqf9 / 10), ptdata (ZZDS samplerS), forOut (zzqf2.q only). One DenoiSGraph per term.
ZZQF+0xf8 = the number of c / d outputs (5).

## Slot 5 (per snapshot)
Gate on the local time of day: 09:30:00 (34200 - 1e-5) to the end of the afternoon window (54150), the lunch break
INCLUDED. Slot 5 has no clock check.
t = trading clock 0x132aa0(rec+0x20, the exchange stamp): x = fmod(t, 86400); x < 12600 -> x - 5400;
12600 <= x <= 18000 -> 7200; x > 18000 -> x - 10800.
Quote: ask1 = [rec+0x48]->[+8], bid1 = [+0x20]. Two-sided: both >= 1e-10 and ask >= bid, mid = (ask + bid) / 2.
One-sided (exactly one side >= 1e-10): the side that is there is taken as the mid (PM_QUIRKS 28). mid must be > 0.
DenoiSGraph.add(t, log mid).

## DenoiSGraph
- Window (0x107184): after appending, front points with time <= t - h are dropped, h = sthspan (s).
- Estimate at x0 = the newest time. Weights Epanechnikov 0.75(1 - u^2), u = |x - x0| / h <= 1 (kernel name "m1" =
  tricube (1 - u^3)^3, never configured). sOrder 0: weighted mean T0 / S0. sOrder 1: local linear, falling back to
  the mean when n <= 2 or |D| < 1e-10.
- The sums run oldest first on the raw x (not centred): w = (1 - u u) 0.75; S0 += w; S1 += x w; S2 += x (x w);
  T0 += w y; T1 += y (x w). The combine (0x107571..0x1075e8, no fma) divides each coefficient by D = S0 S2 - S1 S1
  first: a = S2 / D, b = -S1 / D, c = S0 / D, estimate = (a + x0 b) T0 + (c x0 + b) T1, the two products formed in that
  order and then added. The mathematically equal ((S2 - S1 x0) T0 + (S0 x0 - S1) T1) / D differs in the last digit, and
  the ZigZag's threshold test turns that into different swings: the operation order is part of the definition.
- Every snapshot of the lunch break is added at the clamped clock 7200; the window grows by one point per break
  snapshot, all at the same x. Nothing is deduplicated (PM_QUIRKS 18).
- ZigZag (0x106920) on the estimate v. thr = jumpval (float). For a term whose jumpval is an int the int's value is
  not used: thr = 0.01 / h, h = the stock's ZZDS samplerS field 'h' (first row), read once (PM_QUIRKS 20).
  The first point is stored as the first swing, position 0. The second (different) value sets the direction and
  becomes the pending extreme, position +-1.
  Going up: v > extreme extends it (t and v), position 1; extreme - thr >= v confirms the extreme as a swing, v becomes
  the new pending extreme, direction down, position -1; else position = 1 - 2 (extreme - v) / thr.
  Mirrored going down (extreme > v extends, position -1; v >= extreme + thr reverses, position +1; else
  position = 2 (v - extreme) / thr - 1).
- Swings are kept all day inside the DG.

## Slot 7 (outputs a, b, c1..c5, d1..d5, last)
L = [pending extreme, then the confirmed swings newest first], truncated to DG+0x8 + 1 = 6 entries (so the
"invalid len" guard, > 6, never fires). Fewer than 2 entries: a .. d all 0.
LA = L headed by the CURRENT smoothed point (t, estimate) when that point is not the pending extreme itself; truncated
to 6 entries.
- a = max |v_i - v_{i-1}| along LA;
- b = position;
- c_k = v(LA[0]) - v(LA[k+1]), k = 1..5: the head's neighbour is skipped; short lists repeat the last entry;
- d_k = the same on t;
- last = exp(estimate) (0 when there is no estimate).
Model columns use a, b, c1..c4.

## PM quirks kept
PM_QUIRKS 18 (lunch-break points; improvement switch zzqf_no_lunch), 20 (int jumpval), 28 (one-sided quote).

## Open
1. The engine marks the family "guessed": the output lists (LA, the skipped neighbour in c_k / d_k) are fitted to
   PM's output, not read from slot 7.
2. 0x106f60 (how the second point sets the first direction) is not read; the engine takes the sign of the move.
3. Which value PM adds on a one-sided quote is not read; the present side fits the direction of PM's output.
4. Until the first snapshot, and when 'h' is missing or <= 0, the engine's int-jumpval threshold is a fallback
   (0.01 / jumpval, or 0.005); PM's behaviour there is not read.
