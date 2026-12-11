# ZZFQ (cte::TermZZFQ)

Source: slots 2 / 3, slot 5 0xe41e0.., slot 7 0xe4440 (lambda invoker 0xe38f0 / manager 0xe3ec0), ctor 0xe9429,
vtable 0x1b3210.
Engine: families/zzfq.hpp.
One term; the model uses zzfq.b and zzfq.e. Config keys: hl, blen, ptdata (= hstats ZZGW). No zzfq.* key in the .jz:
nothing carried.
- [0x108] = cfg "hl" (ctor 0xe9443 -> 0xe9487): half-life of a new bucket's two Emas.
- "blen" -> cvttsd2si -> 0x133bc0: the binned sampler's bin width; slot 5's pushes run once per new bin.

## State: a volume-at-price profile
Buckets: 0xded50(map, price, hl) = unordered_map<double, bucket>::find-or-insert keyed by the EXACT price
(std::hash<double>, exact compare; no rounding, no tick). Ordered iteration uses the std::map at [0x160] (key = price).
Bucket entry: +0x00 raw BUY qty sum, Ema A @+0x08 (w +0x18, s +0x20), dirty flag A BYTE +0x38, cached mean a @+0x40;
+0x48 raw SELL qty sum, Ema B @+0x50 (w +0x60, s +0x68), dirty flag B BYTE +0x80, cached mean b @+0x88.
[0x150] / [0x158]: total buy / sell qty objects with their own Emas (not read by slot 7).

## Hooks (clk > 0)
- slot 2 (new order, WORD rec+0x40 = 0x0100 or 0xff00: side codes): the bucket of the order price rec+0x30 is touched.
  Only a LIMIT order does: a market or best-own order leaves its bucket untouched (its record price is not its limit).
- slot 3 (trade, side BYTE rec+0x50, qty rec+0x40, price rec+0x38 > 0): the bucket of the trade price is touched and
  side 0xff: [0x158] (total) += qty; bucket +0x48 (sell) += qty
  side 1: [0x150] (total) += qty; bucket +0x00 (buy) += qty
- slot 4 (cancel, and an SH delete record): the bucket of the cancelled order's resting price is touched (only when
  the order is found in the book).

## Slot 5 (once per new bin, session windows; clk = [rsp+8])
The two total-side Emas are pushed ([0x150] / [0x158] objects: Ema@obj+8.push(clk, obj raw)).
For every TOUCHED bucket: EmaA.push(clk, entry+0x00), EmaB.push(clk, entry+0x48) (0 when only orders or cancels
touched it), flags = 1, the raw sums are zeroed and the touch is cleared.
An untouched bucket gets no push and keeps its last mean.
In the day's first bin (bin index 0) nothing is pushed: the touched buckets are only cleared.

## Slot 7 (outputs a..f)
No open gate: the first row is -F / divisor.
For every bucket in map order (key x = the bucket price): a = s_A / w_A (0 if w_A == 0; recomputed when flag A is set),
b = s_B / w_B likewise, then
  V0 += a + b; V1 += a; V2 += b; V3 += (a + b) * x; V4 += a * x; V5 += b * x.
Seek ZZGW ([0x100]) to the row's local second; F0..F5 = its fields (index vector [0x110..0x118], built at
0xe95b5..0xe9693) in this order: "qab", "qa", "qb", "nab", "na", "nb" (strings ending at 0x17b940 / 943 / 946 / 94a /
94d / 93c).
out0..2 = clip((V0..2 - F0..2) / [0x140], -10, 10); out3..5 = clip((V3..5 - F3..5) / [0x148], -10, 10)
(K 17bd40 / 17bd48); a NaN stays NaN in the engine.
Divisors: the ctor zeroes [0x140] / [0x148] (pxor at 0xe9502, movups at 0xe9559) and no slot stores them; they are set at
table load: [0x140] = per-stock MEAN over all 236 rows (09:31:00 .. 14:55:00) of ZZGW "qab", [0x148] = the same of "nab".
Model: zzfq.b = clip((V1 - qa) / [0x140], -10, 10) (V1 = total EMA buy volume over all buckets);
zzfq.e = clip((V4 - na) / [0x148], -10, 10) (V4 = sum of EMA buy volume * price).

## PM quirks kept
An untouched bucket keeps its last average for the rest of the day and stays in every sum (PM_QUIRKS 3; switch
zzfq_decay).

## Open
1. The touched-bucket rule, the limit-order test of slot 2, the first-bin skip and slot 4's price are fitted to PM's
   output and traces, not read in the asm (slot 5 was read as "for EVERY bucket"; slot 4 is not read).
2. The NaN path of the clip (the listing goes to a clip bound).
