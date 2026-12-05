# ZZLK (cte::TermZZLK)

Status: matched (1204: exact .85-.91, pearson .9986-.99999). Three terms; stateless (slot 7 only); ptdata = hstats ZZUG (daily).

Source: slot 7 0xf5f90.

## Slot 7 (one output per term)
- Before the open (trading clock <= 0): output zeroed.
- nlvl = DWORD [0x100] (lvlId; 0 = all levels). [0x108] = ZZUG samplerSS 'm', a size threshold in shares (ZZUG is the
  order-size table: m / mean resting remaining shares ~1.6 over 300 stocks; m > s on every stock).
- Over the first nlvl levels of each side of the per-order queue book [0xf8] (side A = bids, side B = asks; orders 0x20
  bytes, o[+0x8] = remaining shares, not the price), count orders with remaining > m (strict): CA, CB.
- out = (CA - CB) / (CA + CB); 0 when both counts are 0.
Evidence, 1204 grade (exact / pearson for zzlk, zzlk2, zzlk3): price band [m, s] 0 on every row (the interval is empty);
remaining > m .854 / .99999, .906 / .9986, .864 / .9998; remaining >= m .54-.62; original qty >= m .10-.18; |rem - m| <= s
and s <= rem <= m pearson <= .90; lots or amount instead of shares pearson <= .47.

## Relation
ZZXT: same count imbalance with a live EMA band. ZZYJ: resting-age sums with an EMA or ZZUG band. ZZLK: counts with a
fixed ZZUG band.

## Open
1. The compare in slot 7 is matched, not re-read: which instruction loads o[+0x8] against [0x108], and what [0x110] is for.
2. The rest of the mismatch (exact .85-.91 at pearson .999+) is to be split between the book (misc::ob) and the rule.
3. ZZXT reads the same order field with a live EMA band: check whether its band is a size, not a price.
