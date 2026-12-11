# ZZIE (cte::TermZZIE)

Source: slot 7 0xeeca0 (K 17c3e0 = 1.0). Stateless (slot 7 only).
Engine: families/zzie.hpp.
Five terms (zzie .. zzie5); outputs a, b, c each; the model uses the five .c columns.
Config keys: lvlId, ptb (weight by qty), ptdata (= hstats ZZQI samplerS).

## Slot 7 (outputs a, b, c)
1. Seek ZZQI ([0x100]) (0x136170, then 0x1362c0 twice). Lo = [0x120] = field DWORD [0x118] = ZZQI `s`,
   Hi = [0x128] = field DWORD [0x11c] = ZZQI `m` (age thresholds, in seconds).
2. nlvl = DWORD [0x110] (<= 0 -> all); weight mode BYTE [0x114] (0 = count each order as 1.0, 1 = weight by the
   remaining qty o[+0x8]).
3. Over the first nlvl levels of each side of the per-order queue book [0x108] (side A at +0x10 = asks, side B at
   +0x28 = bids; orders 0x20 bytes, order time o[+0x10]); age = now - o[+0x10]. For each side separately, add the
   weight to: YOUNG if age < Lo, OLD if age > Hi, MID otherwise
   (A: xmm3 / xmm9 / xmm8, B: xmm4 / xmm11 / xmm7).
4. Each output is (B - A) / (A + B) = bid minus ask (listing: (xmm4 - xmm3) / (xmm3 + xmm4)), 0 when both are 0:
   - a = the OLD bucket
   - b = the MID bucket
   - c = the YOUNG bucket (the model column)
5. No lookup value (stock or row missing) or clock <= 0: outputs 0.

## The two times
Slot 7 takes two times, as ZZAG's:
- the FIRST, the snapshot's own EXCHANGE time, goes at entry into the ZZQI seeks (Lo and Hi);
- the SECOND, the row's LOCAL receive time, is what the ages are measured to.
An order's arrival time is local. So age = local now - local arrival (wall seconds of day, lunch included), against the
thresholds of the minute the snapshot is STAMPED in by the exchange.

## Relation to ZZAG / ZZYJ
Same order-age bucketing as ZZAG, but with fixed thresholds from yesterday's ZZQI (per bin) instead of today's
mean +- sd. ZZYJ buckets by size, not age.

## Open
1. The empty-side paths: the listing reads "an empty side-A vector gives a = b = 0 and c computed; an empty side-B
   vector zeroes B's counters". The engine zeroes only b, and when the BID side is empty. Not a model column.
2. The listing's a / c bucket order (young first) and the engine's (old first, c = young) differ; c = young is what
   PM's column shows. Re-read which register goes to which output.
3. The zero gate at clock <= 0 is not in the listing (probe CRUCIBLE_ZZIE=nogate).
