# ZZBT (cte::TermZZBT)

Status: spec complete.
Source: slot 3 (0xd3213, miss path 0xd3290..0xd32c4), slot 5 0xd25a0, slot 7 0xd36d0 (0xd36d0..0xd39f9), helpers
0x134b50 (0x134c09..0x134e55, block 0x134ea8) and 0x135110, ctor 0xd5d80. Terms zzbt, zzbt2; the model uses zzbt.a,
zzbt.b, zzbt2.a, zzbt2.h.
cfg: [0x100] = X = "cutoff" (key string ending at 0x17afd7), [0x108] = "hl" (0x17a397), [0x168] = the level Emas'
half-life.

## Shared Ema (push 0x1329d0, vtable 0x1b24e0 slot 0)
t' = max(t, t_last); z = (t' - t_last) / hl; d = exp(-z * ln2) for z <= 20 (K 17af98), else d = 0;
w = w * d + 1; s = s * d + x, then s = 0 when |s| < 1e-10 (K 1790b8); t_last = t'. x NaN -> branch 0x132a98.
Decayed to a query time t: s * 2^(-(t - t_last) / hl) for t > t_last (0 when (t - t_last) / hl >= 20), s when t <= t_last.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x178])
[0xf8] = mid of the best levels (one side when the other is invalid; ask < 1e-10 = missing); kept when invalid.

## Slot 3 (per trade; session windows; pre-open if BYTE [0x178])
Container: a std::list of price levels (sentinel at this+0x110, size at [0x120]) plus a libstdc++
std::unordered_map<double, list iterator> for lookup (buckets [0x128], bucket count [0x130], before-begin [0x138],
element count [0x140], _Prime_rehash_policy [0x148] / next resize [0x150], single bucket [0x158]). Hash: std::hash<double>
(0.0 -> 0, else _Hash_bytes(&key, 8, 0xc70f6907)), no cached hash code. Map node 0x18 bytes: {next, key double, list
iterator}. No reserve(); growth only via _M_need_rehash on insert.
List node 0x38 bytes: {next, prev, price @0x10, buy qty sum @0x18, sell qty sum @0x20, rec B ptr @0x28, rec A ptr @0x30}.
The list is sorted by price DESCENDING: forward (next) = high -> low.
Per trade (side = BYTE rec+0x50, qty = rec+0x40, price = rec+0x38; clk = trading clock):
1. [0x160].push(clk, qty) for EVERY trade, before the side test. [0x160] is an Ema (vtable 0x1b24e0, allocated in the
   ctor at 0xd5d80, hl from cfg via pow): the decayed TOTAL traded volume.
2. side not in {1, -1}: return.
3. Look the price up in the map. Hit (0xd3213): no move. Miss: allocate rec B and rec A (each a 0x30-byte Ema:
   hl @+0x08 = cfg [0x168], w @+0x10 = 0, s @+0x18 = 0, t @+0x20 = 0; @+0x28 = 1 - 2^(-1/hl), unused by push), a list
   node with both qty sums 0; walk the list while new price < node price and hook the new level before the first node
   with a lower price; ++[0x120]; insert the price into the map.
4. side == 1: node.buy += qty; rec B.push(clk, qty). side == -1: node.sell += qty; rec A.push(clk, qty).
So record B = time-decayed BUY volume, record A = time-decayed SELL volume per traded price.
No erase: slot 3 ends in the map rehash, slots 8-10 are `ret`, slot 11 a stub; price levels live for the whole day.

## 0x134b50(obj = level list this+0x110, P = mid, X = cutoff, t = clk, dir) -> (r, v)
- dir == +1 (block 0x134ea8): walk FORWARD (high -> low); pred = 0x13b080 (P > price, "below mid");
  weight 0x13c360 = record B (buy) decayed to t.
- dir != +1 (block 0x134c09): walk BACKWARD (low -> high); pred = 0x13b0d0 (price > P, "above mid");
  weight 0x13c3e0 = record A (sell) decayed to t.
- Empty list -> (0, 0).
- Pass 1: for each level in walk order: if pred(level) -> stop; else W += weight, n += 1.
  dir +1: W, n over the levels at or above the mid, from the top; dir -1: at or below the mid, from the bottom.
- Pass 2: restart at the same end, no predicate: S += weight; if S < cutoff * W: n_sel += 1, continue; else stop
  (the crossing level is not counted in n_sel but is in S).
- r = n_sel / n (cvtsi2sd), negated for dir == -1; n <= 0 -> 0.
- D = [0x160] total Ema decayed to t; v = S / D if D > 0, else 0.

## 0x135110(list, P, t, code esi, flag edx) -> q
Iterates the level list FORWARD (high -> low). Per level: price, record B (value+0x18), record A (value+0x20).
- Side predicate: code 0x52 'R' -> 0x13b120 = (P > price), levels BELOW P; any other code (0x53 'S') -> 0x13b150 =
  (price > P), levels ABOVE P.
- Weight: flag == 1 -> 0x13c460 (record B), else 0x13c4e0 (record A); s decayed to t.
- Result: the price of the level with the LARGEST weight on the chosen side (strict >, first wins, running best starts
  at 0). Empty -> 0.0. The result pointer starts at the first node, so when no level on the side has weight > 0 it
  returns the HIGHEST-price level's price.
So q is the decayed-volume mode price below / above the mid.

## Slot 7 (outputs a..h)
u = fmod(t, 86400); clk = lunch-free trading clock (K 17a980 / 988 / 990); clk <= 0 -> all outputs 0 (0xd39b0).
All calls take t = clk, P = [0xf8] (mid), X = [0x100].
1. (r+, v+) = 0x134b50(dir = +1) -> out[0] = a = r+, out[1] = b = v+
2. (r-, v-) = 0x134b50(dir = -1) -> out[2] = c = r-, out[3] = d = v-
3. Four 0x135110 calls; each output is log(P / q) (plt log 0x1b240), 0 when q == 0, q is NaN, or P is 0 / NaN:

| out | code | flag | meaning |
| --- | --- | --- | --- |
| [4] e | 'R' (below) | 1 (record B) | log(P / buy mode below) |
| [5] f | 'R' (below) | -1 (record A) | log(P / sell mode below) |
| [6] g | 'S' (above) | 1 (record B) | log(P / buy mode above) |
| [7] h | 'S' (above) | -1 (record A) | log(P / sell mode above) |

zzbt.a = the share of the above-mid levels (counted from the top) that the cumulative buy volume needs to reach `cutoff`
of the above-mid buy volume; zzbt.b = that buy volume over the decayed total volume;
zzbt2.h = log(P / price of the largest decayed sell volume above the mid).

## Open
1. The Ema push's NaN branch 0x132a98 is not paged.
