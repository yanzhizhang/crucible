# ZZBT (cte::TermZZBT): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xd25a0 109 rows, slot 7 0xd36d0 rows 1-60 of 184, compact). Slot 3
(trade, 475 rows) not paged; 0x135110 and the slot 7 tail decoded 2026-12-03. Status: **partial**
(open: slot 3 per-level update / sweep). Terms zzbt, zzbt2; the model uses zzbt.a, zzbt.b, zzbt2.a, zzbt2.h.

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

## 0x135110(map, P, t, code esi, flag edx) -> q  (decoded 2026-12-03, 97 listing)
Walks the hash map's node list (rbx = [rbx] next). Per node: price = node value+0 (the key), two decay records reached
through value+0x18 (record B) and value+0x20 (record A).
- Side predicate (std::function): code 0x52 'R' -> invoker 0x13b120 = (P > price), the levels BELOW P; any other code
  (0x53 'S' in slot 7) -> 0x13b150 = (price > P), the levels ABOVE P.
- Weight (std::function): flag == 1 -> 0x13c460 (record B), else -> 0x13c4e0 (record A). Both: w = sum *
  2^(-(t - t_last) / hl) for t > t_last (cut to 0 when (t - t_last) / hl >= 20, K 17af98), w = sum when t <= t_last.
  (sum at rec+0x18, hl at rec+0x08, t_last at rec+0x20.)
- Result: the price of the node with the LARGEST weight among the nodes on the chosen side (strict >, first wins, the
  running best starts at 0). Empty map -> 0.0. Caution: the result pointer starts at the FIRST node of the list, so when
  no node on the side has weight > 0 the function returns the first node's price in hash-iteration order (libstdc++
  unordered_map order, _Hash_bytes of the double key) -- reproduce that order for bit-exactness or treat as a corner.
So q is the decayed-volume MODE price below / above the mid.

## Slot 7 tail (0xd3760..0xd39f9)
t = [rsp] (the call's time), P = [0xf8] (mid). out[0..1] / out[2..3] = 0x134b50(dir +1 / -1) as above, then four
0x135110 calls; each output is log(P / q) (plt log 0x1b240), and 0 when q == 0, q is NaN, or P is 0 / NaN:
| out | code | flag | meaning |
| --- | --- | --- | --- |
| [4] e | 'R' (below) | 1 (record B) | log(P / modeB_below) |
| [5] f | 'R' (below) | -1 (record A) | log(P / modeA_below) |
| [6] g | 'S' (above) | 1 (record B) | log(P / modeB_above) |
| [7] h | 'S' (above) | -1 (record A) | log(P / modeA_above) |
The model uses zzbt2.h = log(P / record-A mode above the mid). Records A / B are the two decayed quantities slot 3 keeps
per traded price (which is volume and which is count / notional: slot 3, still open).

## Slot 3 container and update (97 listing 2026-12-03, rows 1-95 of 474) -- supersedes "Decay is per EVENT" above
Container: a std::list of price levels (sentinel at this+0x110, size at [0x120]) plus a libstdc++
std::unordered_map<double, list iterator> for lookup (buckets [0x128], bucket count [0x130], before-begin [0x138],
element count [0x140], _Prime_rehash_policy [0x148] / next resize [0x150], single bucket [0x158]). Hash: std::hash<double>
(0.0 -> 0, else _Hash_bytes(&key, 8, 0xc70f6907)), no cached hash code (bucket recomputed from the key while walking a
chain). Map node 0x18 bytes: {next, key double, list iterator}. No reserve(); growth only via _M_need_rehash on insert.
List node 0x38 bytes: {next, prev, price @0x10, buy qty sum @0x18, sell qty sum @0x20, rec B ptr @0x28, rec A ptr @0x30}.
Per trade (side = BYTE rec+0x50, qty = rec+0x40, price = rec+0x38; clk as usual):
1. Virtual push on [0x160] (vtable slot 0) with (clk, qty) -- the object slot 7 reads through 0x134b50.
2. side not in {1, -1}: return.
3. Look the price up in the map. Miss: allocate rec B and rec A (each a 0x30-byte Ema, vtable 0x1b24e0: hl @+0x08 =
   cfg [0x168], w @+0x10 = 0, s @+0x18 = 0, t @+0x20 = 0; @+0x28 = 1 - 2^(-1/hl), not used by push), a list node with
   both qty sums 0, PUSH_BACK it (hook before the sentinel), ++[0x120], insert the price into the map.
4. side == 1: node.buy += qty; rec B.push(clk, qty). side == -1: node.sell += qty; rec A.push(clk, qty).
   A hit does NOT move the node: list order = first-trade order of each price (oldest first), so 0x135110's
   "first node" corner is the oldest surviving price level, reproducible without hash order.
Ema push 0x1329d0 (vtable 0x1b24e0 slot 0; the same Ema every term uses): x NaN -> branch 0x132a98 (not paged);
t' = max(t, t_last); z = (t' - t_last) / hl; d = exp(-z * ln2) for z <= 20 (K 17af98), else d = 0;
w = w * d + 1; s = s * d + x, then s = 0 when |s| < 1e-10 (K 1790b8); t_last = t'.
So record B = time-decayed BUY volume, record A = time-decayed SELL volume (half-life hl seconds of trading clock), and
0x135110's weight is s decayed to the query time. zzbt2.h = log(P / price of the largest decayed sell volume above mid).
Still open: list erasure (rows 95-474: whether levels are ever erased, and when), and the [0x160] object's type.

## [0x160] and 0x134b50 (97 listing 2026-12-03; supersedes the 0x134b50 summary above where they differ)
[0x160]: an Ema (vtable 0x1b24e0, allocated in the ctor at 0xd5d80, hl from cfg via pow) pushed in slot 3 with
(clk, qty) for EVERY trade, before the side test: the decayed TOTAL traded volume. 0x134b50 reads it as obj+0x50
(obj = the level list at this+0x110, so obj+0x50 = this+0x160).
No erase: slot 3 ends in the map rehash, slots 8-10 are `ret`, slot 11 a stub; price levels live for the whole day.
0x134b50(obj = list, xmm0 = P (mid [0xf8]), xmm1 = X ([0x100]), xmm2 = t, esi = dir) -> (r, v):
- dir == 1: comparator 0x13b080 (a < b) and weight 0x13c360 = record B (BUY Ema) decayed to t.
  dir != 1: comparator 0x13b0d0 (a > b) and weight 0x13c3e0 = record A (SELL Ema) decayed to t.
- Empty list -> (0, 0).
- Pass 1: over all levels, W += weight, n += 1. (Walks the list through the +0x08 link, i.e. newest -> oldest as read;
  CONFIRM the walk direction, it fixes the floating summation order.)
- Pass 2: over the levels on the dir side of P (comparator on (level price, P)), running S += weight until
  S >= X * W (the threshold uses mulsd by X); the stop level is kept.
- Pass 3 (0x134ff0..): counts n_sel, the levels on the dir side.
- r = n_sel / n (cvtsi2sd both), negated when dir == -1 (BYTE [rsp+0x20] == 0xff); n <= 0 -> r = 0.
- D = total Ema [0x160] s decayed to t (z = (t - t_last) / hl, exp(-z ln2), 0 beyond 20 half-lives); v = S / D when
  D > 0, else 0.
So zzbt.a = r(dir = +1) = share of traded price LEVELS (a count, not volume) on the dir = +1 side of the mid, and
zzbt.b = v(dir = +1) = decayed buy volume accumulated on that side (up to the X-quantile stop) over the decayed total
volume. Confidence: callbacks, records, r and the D normalisation are read directly; the pass 2 stop rule, which side
`a < b` selects (argument order of (price, P)) and the walk direction are from compact pages and need one more look
before a bit-exact build. X = [0x100] is set in slot 5 or the ctor (not yet traced).

## Slot 7 head and the output letter map (97 listing 2026-12-03, 0xd36d0..0xd37e2) -- closes the letter-map item
u = fmod(t, 86400); clk = lunch-free trading clock (K 17a980 / 988 / 990); clk <= 0 -> all outputs 0 (0xd39b0).
The [0x160] / 0x134b50 / 0x135110 calls all take t = clk (the trading clock), P = [0xf8] (mid), X = [0x100].
1. (r+, v+) = 0x134b50(this+0x110, P, X, clk, dir = +1)  -> out[0] = a = r+, out[1] = b = v+
2. (r-, v-) = 0x134b50(this+0x110, P, X, clk, dir = -1)  -> out[2] = c = r-, out[3] = d = v-
3. out[4..7] = e..h as in the table above (0x135110, log(P / q)).
cfg: [0x100] = X = "cutoff" (key string ending at 0x17afd7; the quantile fraction of pass 2 in 0x134b50), [0x108] = "hl"
(0x17a397), [0x168] = the level Emas' half-life. The model uses zzbt.a, zzbt.b, zzbt2.a, zzbt2.h.
Still to confirm for bit-exactness (0x134b50): the list walk direction of pass 1 / pass 2 (summation order) and the
argument order of the side comparator (which side dir = +1 selects).

## 0x134b50 exact (97 listing 2026-12-03, 0x134c09..0x134e55) -- supersedes the 0x134b50 bullets above
Arguments: obj = level list (this+0x110), P = mid, X = cutoff, t = trading clock, dir.
- dir == +1: side predicate 0x13b080 called as pred(price, P) = (P > price): levels BELOW the mid; weight 0x13c360 =
  record B (BUY Ema) s decayed to t.
- dir != +1: pred 0x13b0d0 = (price > P): levels ABOVE the mid; weight 0x13c3e0 = record A (SELL Ema) decayed to t.
- Walk order (both passes): REVERSE list order, newest price level first (r12 starts at the sentinel; each step takes
  node = r12->prev, i.e. last inserted -> first inserted). This fixes the floating summation order.
- Pass 1: W = sum over ALL levels of weight (newest -> oldest), n = number of levels.
- Threshold = X * W ([rsp] = W * cutoff).
- Pass 2 (newest -> oldest, levels with pred true only): S += weight; if S < threshold: n_sel += 1 and continue;
  else stop (the crossing level is NOT counted in n_sel but IS in S).
- r = n_sel / n (cvtsi2sd), negated for dir == -1; n <= 0 -> (0, 0).
- D = [0x160] total Ema s decayed to t (exp(-ln2 * (t - t_last) / hl), 0 beyond 20 half-lives); v = S / D if D > 0 else 0.
Returns (r, v). So zzbt.a = share of all traded levels that lie below the mid before the buy volume below the mid
(newest first) reaches `cutoff` of the total buy volume; zzbt.b = that buy volume over the decayed total volume.

## CORRECTION 2026-12-03 (one-instruction-per-line read of 0x134c40..0x134dca) -- supersedes "0x134b50 exact" above
Pass 1 (0x134cae / 0x134c48 loop), starting at the sentinel and taking node = r12->prev each step:
  check pred(level price, P) FIRST; if TRUE -> stop pass 1; if FALSE -> W += weight(level), n += 1, step to the next node.
  So pass 1 sums the levels from the walk's start UNTIL the first level that satisfies the side predicate.
Pass 2 (0x134d0f..0x134d94), restarting from the same end, NO predicate: S += weight; if S < cutoff * W: n_sel += 1 and
  step; else stop (crossing level not counted in n_sel, included in S).
r = n_sel / n (negated for dir == -1); v = S / D.
List order: the slot-3 MISS path (0xd3290..0xd32c4) walks the list comparing the new price with each node's price
(comisd new, [node+0x10]; jb -> next) and hooks the new level before the first node that stops the walk. The level list
is therefore PRICE-SORTED (not first-trade order); the orientation (which end is the highest price) must be pinned:
with "walk from the end where pred is false first", pass 1 covers the levels on the side OPPOSITE to the predicate,
i.e. for dir +1 (pred = P > price, below mid) pass 1 sums the levels at or ABOVE the mid when walking from the top.
PM's captured zzbt.a values are ~0.87-0.97 on most rows (ours 0.01-0.5), consistent with r = (levels from the top needed
to reach cutoff of the above-mid weight) / (number of above-mid levels). Also 0x135110's "first node" corner is then the
lowest- or highest-price level, not the oldest. Earlier answer "pass 1 = ALL levels" was wrong.

## FINAL 0x134b50 (2026-12-03, after pinning the list order) -- supersedes both earlier 0x134b50 sections
Level list: sorted by price DESCENDING (slot-3 miss path walks while new < node.price, equal price = hit at 0xd3213,
otherwise the new level is hooked BEFORE the first node with a lower price). Forward (next) = high -> low.
dir == +1 (block 0x134ea8): walk FORWARD (high -> low); pred = 0x13b080 (P > price, "below mid"); weight = record B (buy).
dir != +1 (block 0x134c09): walk BACKWARD (low -> high); pred = 0x13b0d0 (price > P, "above mid"); weight = record A (sell).
Pass 1: for each level in walk order: if pred(level) -> stop; else W += weight, n += 1.
  => dir +1: W, n over the levels ABOVE (or at) the mid, from the top; dir -1: over the levels BELOW (or at) the mid, from
  the bottom.
Pass 2: restart at the same end, no predicate: S += weight; if S < cutoff * W: n_sel += 1, continue; else stop.
r = n_sel / n (dir -1: negated), n <= 0 -> 0;  v = S / D (D = [0x160] total Ema decayed to clk), D <= 0 -> 0.
zzbt.a = r(+1): the share of the above-mid levels (counted from the top) that the cumulative buy volume needs to reach
`cutoff` of the above-mid buy volume; zzbt.b = v(+1).
0x135110 iterates FORWARD (high -> low); its "first node" corner = the HIGHEST-price level.
