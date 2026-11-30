# ZZIE (cte::TermZZIE): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xeeca0 unfiltered 1-219; K 17c3e0 = 1.0). Status: **spec**; open points
at the end. Stateless (slot 7 only). Five terms; ptdata = hstats ZZQI samplerS.

## Slot 7 (outputs a, b, c)
1. Seek ZZQI ([0x100]) to t. Lo = [0x120] = field DWORD [0x118], Hi = [0x128] = field DWORD [0x11c] (age thresholds, in seconds).
2. nlvl = DWORD [0x110] (<= 0 → all); weight mode w = BYTE [0x114] (0 = count each order as 1.0, 1 = weight by qty o[+0x8]).
3. Over the first nlvl levels of each side of the per-order queue book [0x108] (sides at +0x10 / +0x28, orders 0x20 bytes,
   order time o[+0x10]); age = t - o[+0x10]. For side A (+0x10) and side B (+0x28) separately, add the weight to:
   - YOUNG if age < Lo,  MID if Lo <= age <= Hi,  OLD if age > Hi
   (A: xmm3 / xmm9 / xmm8, B: xmm4 / xmm11 / xmm7 in the listing.)
4. Outputs, each (B - A) / (A + B), 0 when both are 0:
   - a = (B_young - A_young) / (A_young + B_young)
   - b = (B_mid - A_mid) / (A_mid + B_mid)
   - c = (B_old - A_old) / (A_old + B_old)
   An empty side-A level vector gives a = b = 0 and c computed (rows 215-219); an empty side-B vector zeroes B's counters.

## Relation to ZZAG / ZZYJ
Same order-age bucketing as ZZAG, but with fixed thresholds from yesterday's ZZQI (per-bin) instead of today's mean ± sd,
and with the B - A sign convention. ZZYJ buckets by price, not age.

## Open
1. ZZQI field names bound to DWORD [0x118] / [0x11c] (ctor), and the cfg key behind BYTE [0x114] (weight mode).
2. Exact sign: listing computes (xmm4 - xmm3) / (xmm3 + xmm4) = (B - A) / (A + B) with A = side +0x10.
