# ZZLK (cte::TermZZLK): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xf5f90 rows 1-103 of 134, filtered). Status: **spec** with open points.
Three terms; stateless (slot 7 only); ptdata = hstats ZZUG (daily).

## Slot 7 (one output per term)
- Before the open (trading clock <= 0): output zeroed.
- nlvl = DWORD [0x100] (lvlId; 0 = all levels). Band lo = [0x108], hi = [0x110]: set in the ctor from two ZZUG daily fields
  (yesterday's order-price band; same family as ZZYJ's table path, which uses ZZUG m / s).
- Over the first nlvl levels of each side of the per-order queue book [0xf8] (side A at +0x10, side B at +0x28; orders
  0x20 bytes, price o[+0x8]), count orders with lo <= price <= hi (+1.0 = K 17c9f0 per order): CA, CB.
- out = (CA - CB) / (CA + CB), 0 when both counts are 0 (rows 72-103).

## Relation
ZZXT: same count imbalance with a live EMA band; ZZYJ: resting-age sums with an EMA or ZZUG band; ZZLK: counts with a fixed
ZZUG band.

## Open
1. ZZUG field names behind [0x108] / [0x110] (ctor), and whether K 17c9f0 is exactly 1.0.
2. Rows 104-134 (the side-B empty path and the final store) assumed symmetric with ZZXT.
