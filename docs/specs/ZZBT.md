# ZZBT (cte::TermZZBT): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xd25a0 109 rows, slot 7 0xd36d0 rows 1-60 of 184, compact). Slot 3
(trade, 475 rows) not paged. Status: **partial**. Terms zzbt, zzbt2; the model uses zzbt.a, zzbt.b, zzbt2.a, zzbt2.h.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x178])
[0xf8] = mid of the best levels (one side when the other is invalid; ask < 1e-10 = missing); kept when invalid.

## Slot 7 (outputs)
Zero before the open. P = [0xf8] (mid), X = [0x100] (a slot-3 trade quantity, e.g. last trade price / VWAP).
Calls helper 0x134b50(this+0x110, P, X, dir) twice, with dir = +1 and dir = -1 (esi = 1 / 0xffffffff), then 0x134b50-style
queries with code 0x52 ('R') → several results packed into out[0..3] (two 16-byte stores at [rax] / [rax+0x10]).
0x134b50 is a member of the trade-side structure built in slot 3 (this+0x110): it answers "what is at distance / in
direction dir from P" in the trade history (e.g. volume traded above / below the mid, or the nearest traded price levels).

## Helper 0x134b50(obj, P, X, dir) (rows 1-120 read)
obj = a list of decayed entries (built in slot 3 from trades; entry value at +0x10, decay record at list+0x50 with
+0x08 hl, +0x18 weighted sum, +0x20 last time). Uses the same std::function callbacks as ZZJX's density
(0x13b0e0 / 0x13b0d0 / 0x13b100 / 0x13c3e0) as weight and side predicate:
1. Total weight W = Σ w(entry); count n_sel of entries on the dir side of P (above for dir = +1, below for dir = -1).
2. Walk entries again accumulating w until the running weight reaches X · W → q = value of that entry (a weighted
   quantile on the dir side).
3. Returns (n_sel / n with the sign flipped for dir = -1, and the decayed level value[+0x18] / weight, cut off when
   age / hl >= 20 (K 17af98)).
So slot 7's two calls give, for above and below the mid, the share of trades / volume on that side and a weighted
quantile price — a trade-side pressure / location measure.

## Slot 3 (per trade; session windows; pre-open if BYTE [0x178]) — read in filtered form
- The trade goes into a virtual push on [0x160] (a rolling object) with (price rec+0x38? = [rbp+0x40], qty [rbp+0x38]).
- A hash map keyed by trade price (std::_Hash_bytes on the double, buckets [0x128] / count [0x130], list nodes, rehash
  policy) holds one entry per traded price level: {price, decayed qty sum, decay record}.
- Decay is per EVENT, not per second: λ = pow(2, -1 / N) with N = [0x168] (cfg half-life in trades), stored at entry+0x08;
  1 - λ at entry+0x28 (K 17b3e8 = -1.0, 17af90 = 2.0, 17aa40 = 1.0, pow = plt 0x1b500). Each trade updates its price
  level's decayed volume; new levels are inserted (counter [0x120]); a periodic sweep (0x15b580) erases stale levels.
So the list that 0x134b50 scans is the set of traded price levels with event-decayed volume.

## Slot 7 output mapping (rows 1-128)
- out[0], out[1] = 0x134b50(dir = +1) → (signed share above the mid, decayed level value)
- out[2], out[3] = 0x134b50(dir = -1) → (share below, value)
- out[4] (e) = log(P / q1), out[5] (f) = log(P / q2), out[6..7] (g, h) = further log ratios, where q_i = 0x135110(map,
  P = [0xf8] mid, X_i): price quantiles of the decayed traded-volume map (ratio = 0 / skipped when q is 0 or NaN).
So a = upside trade share, b = upside level value; h = log distance of the mid from a traded-volume quantile.

## Open
1. 0x135110 (quantile definition and the X_i levels) and the per-level update formula (S = λ·S + (1-λ)·qty vs S = λ·S + qty) and the sweep rule; output-letter mapping
   (slot 7 rows 61-184).
2. Slot 7 rows 61-184 and the output letter mapping (a, b, h are model columns; zzbt2.h suggests >= 8 outputs).
