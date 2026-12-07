# ZZIE (cte::TermZZIE)

Status: matched. zzie.c .. zzie5.c exact 1.000 on 1203 / 1204 (the model's five columns).
Source: slot 7 0xeeca0 (K 17c3e0 = 1.0). Stateless (slot 7 only). Five terms; ptdata = hstats ZZQI samplerS.

## Slot 7 (outputs a, b, c)
1. Seek ZZQI ([0x100]) to t. Lo = [0x120] = field DWORD [0x118], Hi = [0x128] = field DWORD [0x11c] (age thresholds,
   in seconds).
2. nlvl = DWORD [0x110] (<= 0 -> all); weight mode BYTE [0x114] (0 = count each order as 1.0, 1 = weight by qty o[+0x8]).
3. Over the first nlvl levels of each side of the per-order queue book [0x108] (sides at +0x10 / +0x28, orders 0x20 bytes,
   order time o[+0x10]); age = t - o[+0x10]. For side A (+0x10) and side B (+0x28) separately, add the weight to:
   YOUNG if age < Lo, MID if Lo <= age <= Hi, OLD if age > Hi
   (A: xmm3 / xmm9 / xmm8, B: xmm4 / xmm11 / xmm7).
4. Outputs, each (B - A) / (A + B) (listing: (xmm4 - xmm3) / (xmm3 + xmm4)), 0 when both are 0:
   - a = (B_young - A_young) / (A_young + B_young)
   - b = (B_mid - A_mid) / (A_mid + B_mid)
   - c = (B_old - A_old) / (A_old + B_old)
   An empty side-A level vector gives a = b = 0 and c computed; an empty side-B vector zeroes B's counters.

## Relation to ZZAG / ZZYJ
Same order-age bucketing as ZZAG, but with fixed thresholds from yesterday's ZZQI (per bin) instead of today's
mean +- sd, and with the B - A sign convention. ZZYJ buckets by price, not age.

## The two times
Slot 7 takes two times, as ZZAG's:
- the FIRST, the snapshot's own EXCHANGE time, goes at entry into the ZZQI seeks (0x136170, then 0x1362c0 twice: Lo and
  Hi, stored at +0x120 / +0x128);
- the SECOND, the row's LOCAL receive time, is read later for the ages.
An order's arrival time is local. So age = local now - local arrival, against thresholds of the minute the snapshot is
STAMPED in by the exchange. Settled by the grade: thresholds sought on the local second gave .972-.997 exact (a snapshot
stamped just before a minute edge and received after it read the next minute's row); ages to the exchange time .70.
Lo = ZZQI `s`, Hi = ZZQI `m`; side A = asks; the column c is the young bucket.

## Open
None for the model's columns.
