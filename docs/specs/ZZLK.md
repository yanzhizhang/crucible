# ZZLK (cte::TermZZLK)

Source: slot 7 0xf5f90.
Engine: the lk terms in families/zzyj.hpp.
Three terms (one output each); stateless (slot 7 only). Config keys: lvlId, ptdata (= hstats ZZUG samplerSS, daily).

## Slot 7 (one output per term)
- Before the open (trading clock <= 0): output zeroed.
- A stock missing from the table: slot 7 returns without writing (the output stays 0).
- nlvl = DWORD [0x100] (lvlId; <= 0 = all levels). [0x108] = ZZUG samplerSS 'm', a size threshold in shares (not a
  price bound); ZZUG 's' takes no part.
- Over the first nlvl levels of each side of the per-order queue book [0xf8] (side A = bids, side B = asks; orders 0x20
  bytes, o[+0x8] = remaining shares), count orders with remaining > m (strict): CA, CB.
- out = (CA - CB) / (CA + CB); 0 when both counts are 0.

## Relation
ZZXT: same count imbalance with a live EMA band. ZZYJ: resting-age sums with an EMA or ZZUG band. ZZLK: counts with a
fixed ZZUG threshold.

## Open
1. The compare in slot 7 is matched to PM's output, not re-read: which instruction loads o[+0x8] against [0x108], and
   what [0x110] is for.
2. The column is not exact on every row; the remainder is to be split between the book (misc::ob) and the rule.
