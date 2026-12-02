# ZZFQ (cte::TermZZFQ): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slots 2 / 3 compact, slot 4 head). Slots 5 (183) and 7 (213) not paged.
Status: **partial**. One term; ptdata = hstats ZZGW; the model uses zzfq.b and zzfq.e.

## State: a volume-at-price profile
Price buckets: 0xded50(map, price, tick [0x108]) maps a price to its bucket key; 0xe4840(map [0x168], key) returns the
bucket's entry (flags / sums).
- slot 2 (new order, WORD rec+0x40 = 0x0100 or 0xff00: side codes): bucket of the order price rec+0x30 gets flag = 1
  (price levels that received orders).
- slot 3 (trade, side BYTE rec+0x50, qty rec+0x40, price rec+0x38 > 0):
  side 0xff: [0x158] (total) += qty; bucket(price).sell += qty (entry +0x48), flag = 1
  side 1:    [0x150] (total) += qty; bucket(price).buy  += qty, flag = 1
So per price bucket: aggressor-split traded volume; per side: totals.

## Slot 7 (outputs a..f; rows 1-207 filtered)
1. If [0x1a0] (a profile-ready flag / count) is valid: a std::function over the bucket map ([rsp+0x68], built rows 20-70)
   computes six profile statistics V0..V5 (rsp+0x10..0x38) from the volume-at-price buckets.
2. Seek ZZGW ([0x100]) to t and read the six prior fields (indices vector [0x110..0x118]) into F0..F5 ([0x128]).
3. out[i] = (V_i - F_i) / s_i with s = [0x140] for i = 0, 1 and [0x148] for i = 2..5 (two ZZGW dispersion fields),
   each clipped to [-10, 10] (K 17bd40 / 17bd48); NaN → the clip bound path.
Model columns b and e = out[1], out[4].

## Open
1. The six profile statistics (the std::function body: likely buy / sell volume shares above / below the current price
   and their value-area bounds), and slot 4 (cancel) effect, slot 5 (snapshot: probably reads the current mid / book to locate buckets) and slot 7 outputs
   (b, e: e.g. share of volume traded above / below the current price, or a volume-weighted price vs mid; ZZGW prior used
   for normalisation).

## Profile statistics exact (97 listings 2026-12-03: slot 7 0xe4440, lambda invoker 0xe38f0 / manager 0xe3ec0, slot 5 0xe41e0..)
Bucket entry (value of map [0x160] / list [0x178]): +0x00 raw BUY qty sum, Ema A @+0x08 (w +0x18, s +0x20), dirty flag A
BYTE +0x38, cached mean a @+0x40; +0x48 raw SELL qty sum, Ema B @+0x50 (w +0x60, s +0x68), dirty flag B BYTE +0x80,
cached mean b @+0x88. (Slot 3: side 0xff -> entry+0x48 += qty; side 1 -> the buy sum; bucket key = 0xded50(price, tick
[0x108]).)
Slot 5 (each update in the session windows, clk = [rsp+8]): push the two total-side Emas ([0x150] / [0x158] objects:
Ema@obj+8.push(clk, obj raw)), then for EVERY bucket: EmaA.push(clk, entry+0x00) and flag A = 1; EmaB.push(clk,
entry+0x48) and flag B = 1; then the raw sums are zeroed.
Slot 7: for every bucket in map order (std::map, key x = the bucket price key): a = s_A / w_A (0 if w_A == 0; recomputed
when flag A set), b = s_B / w_B likewise, then
  V0 += a + b;  V1 += a;  V2 += b;  V3 += (a + b) * x;  V4 += a * x;  V5 += b * x.
Then seek ZZGW ([0x100]) to t, F_i = its six fields (index vector [0x110..0x118]);
out_i = clip((V_i - F_i) / s, -10, 10), s = [0x140] for i = 0, 1 and [0x148] for i = 2..5 (K 17bd40 / 17bd48).
Model: zzfq.b = out[1] (V1 = total EMA BUY volume over all buckets), zzfq.e = out[4] (V4 = sum of EMA buy volume * price).
Open: the six ZZGW field names / [0x140], [0x148] sources (ctor bindings) and the bucket key function 0xded50.

## Ctor bindings (97 listing 2026-12-03, ctor 0xe9429; vtable 0x1b3210)
cfg keys: zzfq.hl, zzfq.blen only (no zzfq.* key in the 1130 .jz: nothing carried).
ZZGW field list (vector<string>, built at 0xe95b5..0xe9693, in this order = F0..F5):
  "qab", "qa", "qb", "nab", "na", "nb"   (strings ending at 0x17b940 / 943 / 946 / 94a / 94d / 93c)
Divisors (slot 7: three divsd by [0x140], three by [0x148]): out0..2 = (V0..2 - F0..2) / [0x140],
out3..5 = (V3..5 - F3..5) / [0x148] (supersedes "i = 0, 1 / 2..5"). Model: zzfq.b = clip((V1 - qa) / [0x140], -10, 10),
zzfq.e = clip((V4 - na) / [0x148], -10, 10).
OPEN: [0x140] / [0x148]. The ctor zeroes them (pxor xmm0 at 0xe9502, movups at 0xe9559) and no ZZFQ slot or the ctor
stores them again in the listing, yet PM's captured zzfq.b / e are finite and unclipped (-1.52 .. 0.10), and already
non-zero at 09:30:00 where V = 0 (empty profile). So at the open out = -F / s, i.e. s = -F / out per stock: solve s from
PM's first-row values and the ZZGW fields to identify it (candidates: another ZZGW column such as a dispersion field, or
a value set through a path not in the slot files).

## [0x140] / [0x148] SOLVED empirically (97, 1202 capture, 2026-12-03)
ZZGW samplerS (shifted mirror, 20261202 name): x (300, 1, 236, 6), V = qab, qa, qb, nab, na, nb, I = 236 rows 09:31:00 ..
14:55:00 (at 09:30 the seek gives row 0). For 20 stocks at the first scored row (09:30:00, empty profile, V = 0):
s0 = -qa(row0) / zzfq.b and s1 = -na(row0) / zzfq.e match EXACTLY (max |rel diff| 0.0) the per-stock MEAN over all 236
rows of ZZGW "qab" (s0 = [0x140]) and of "nab" (s1 = [0x148]). Next best candidates were far off (max qb 0.53, max nb
0.54). So the divisors are the day-means of the ab columns of the prior table, set outside the slot code (table load).

## Bucket key and cfg (97 listing 2026-12-03) -- supersedes "tick [0x108]"
0xded50(map, price, hl) = unordered_map<double, bucket>::find-or-insert keyed by the EXACT trade price (std::hash<double>,
exact compare; no rounding, no tick). [0x108] = cfg "hl" (ctor 0xe9443 -> 0xe9487), used to construct a new bucket's two
Emas. cfg "blen" -> cvttsd2si -> 0x133bc0: the binned sampler's bin width; slot 5's pushes run once per new bin.
Ordered iteration in slot 7 uses the std::map at [0x160] (key = price); V4 = sum(a_bucket * price).
