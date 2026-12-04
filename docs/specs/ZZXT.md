# ZZXT (cte::TermZZXT)

Status: spec (open points below). Six cfg terms (zzxt .. zzxt6), each one output (out[0]); ptdata = hstats ZZUG.
Model columns: zzxt3, zzxt5.

Source: slot 2 0x12a820, slot 7 0x12aa30, ctor 0x12f05a. Sqrt plt 0x1b6d0.

## Ctor
- DWORD [0x130] = cfg 'lvlId' (string 0x17a38f, len 5). lvlId is the mode: lvlId != 0 -> band-count path (negative =
  all levels); lvlId == 0 -> the signed-sqrt / ZZUG 'cd' path.
- Other cfg keys read: 'ls', 'hl', 'name'.
- [0x1b0] = ZZUG samplerS 'cd' (via 0x1367b0; sod hstats, day folder as the other ZZUG users).
- lvlId sign per term: zzxt, zzxt2 negative; zzxt3, zzxt4 zero; zzxt5, zzxt6 positive. So zzxt3 uses the mode-0
  formula and zzxt5 the band count.

## Slot 2 (per order record; session windows + trading clock, exactly ZZYJ slot 2)
Price x = rec+0x38 (> 0 only; pre-open only if BYTE [0x1b8]). S@0x100 running stats (0x135ec0: mean [0x110],
var [0x120]). Ema@0x140.push(clk, mean) and Ema@0x170.push(clk, ssqrt(var)) (shared Ema, half-life = cfg hl;
ssqrt = signed sqrt). m = EMA(mean) = [0x158] / [0x150], s = EMA(std) = [0x188] / [0x180].

## Slot 7 (one output)
- lvlId != 0: band lo = m - s, hi = m + s. Over the first lvlId levels (negative = all) of each side of the per-order
  queue book [0xf8] (sides at +0x10 / +0x28, orders o with price o[+0x8], 24-byte stride), count orders with
  lo <= price <= hi: CA (side +0x10), CB (side +0x28). out = (CA - CB) / (CA + CB); 0 when both are 0.
- lvlId == 0: r = (a - b) / c with c = [0x1b0] (cd) or the EMA std, then a signed square root (sqrt on |r|, sign
  restored; NaN -> libm path). Reading: out = ssqrt((m - mean) / cd). m / s come from the Emas when their weights are
  non-zero, else the raw running stats.

## Open
1. Exact a / b / c in the lvlId == 0 formula.
2. Sides: if [this+0xf8] is misc::hob::lvlPlain (see ZZOW.md), +0x10 = asks and +0x28 = bids, so
   out = (asks in band - bids in band) / (...). The 24-byte stride differs from lvlPlain's 0x30 levels, so this may be
   another hob view (e.g. an order-queue view); ZZXT's own dynamic_cast target is not read.
3. What 'ls' sets (likely the pre-open flag BYTE [0x1b8]); low priority.
