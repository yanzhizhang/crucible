# ZZXT (cte::TermZZXT): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 2 0x12a820 unfiltered 1-119, slot 7 0x12aa30 unfiltered 1-201).
Status: **spec**; open points at the end. Six cfg terms (zzxt .. zzxt6), each ONE output (out[0]); ptdata = hstats ZZUG.

## Slot 2 (per order record; session windows + trading clock, exactly ZZYJ slot 2)
Price x = rec+0x38 (> 0 only; pre-open only if BYTE [0x1b8]). S@0x100 running stats (0x135ec0: mean [0x110], var [0x120]).
Ema@0x140.push(clk, mean) and Ema@0x170.push(clk, ssqrt(var)) (shared Ema, half-life = cfg hl); ssqrt = signed sqrt.
m = EMA(mean) = [0x158] / [0x150], s = EMA(std) = [0x188] / [0x180].

## Slot 7 (one output; mode = DWORD [0x130])
Mode != 0: band lo = m - s, hi = m + s; nlvl = lvlId (negative = all). Over the first nlvl levels of each side of the
per-order queue book [0xf8] (sides at +0x10 / +0x28, orders o with price o[+0x8]), count orders with lo <= price <= hi:
CA (side +0x10), CB (side +0x28). out = (CA - CB) / (CA + CB), 0 when both are 0.
Mode == 0 (fallbacks, rows 132-200): EMA-free / table forms. With mean = [0x110], var-sqrt = [0x120]:
- out = (x_hi - mean) / sd-like ratios from ZZUG: [0x1b0] (a ZZUG daily field) as divisor; m / s from the Emas when their
  weights are non-zero, else the raw running stats. Exact form: out = (m - mean) / [0x1b0] when [0x1b0] > 0.
Non-finite → handled by the signed-sqrt path (NaN → libm sqrt).

## Open
1. Mode DWORD [0x130] and double [0x1b0]: ctor binding (cfg key / ZZUG field name). The six terms differ by hl / lvlId / mode.
2. The mode-0 formula needs one more page (rows 201-221) to pin its numerator.
3. Side meaning of +0x10 vs +0x28 (bids first per 868c0 convention).
