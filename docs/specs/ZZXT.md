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

## Formula-first block (97 listing 2026-12-03, ctor strings + slot 7 rows 186-226)
Model columns: zzxt3, zzxt5 (each term one output). Ctor reads cfg 'ls' -> mode DWORD [0x130] (int with a default; no
zzxt* cfg entry has 'ls' -> the default applies: OPEN which value), 'hl', 'lvlId', 'name', and binds the ZZUG field 'cd'
(0x1367b0) -> [0x1b0]. So [0x1b0] = ZZUG samplerS 'cd' (sod hstats, day folder as the other ZZUG users).
OUTPUT: mode != 0: out = (CA - CB) / (CA + CB) (orders priced within [m - s, m + s] in the first lvlId levels of each side;
  above). mode == 0 (rows 186-226): r = (a - b) / c with c = [0x1b0] (cd) or the EMA std, then a signed square root
  (sqrt plt 0x1b6d0 on |r|, sign restored; NaN -> libm path) -- out = ssqrt((m - mean) / cd) is the reading (flag).
STATE: slot 2 per order: running mean / var of the order price rec+0x38 (S@0x100), Ema(mean), Ema(ssqrt var) at cfg hl.
INPUTS: ZZUG samplerS 'cd' (sod), runtime orders / queue book; cfg hl, lvlId per term.
OPEN (not chased): the 'ls' default (decides which branch zzxt3 / zzxt5 use), exact a / b / c in mode 0.
CORRECTION (ctor 0x12f05a, 2026-12-03): DWORD [0x130] is loaded with cfg key 'lvlId' (string 0x17a38f, len 5), not 'ls'. So the
"mode" IS lvlId: lvlId != 0 -> band-count path (negative = all levels), lvlId == 0 -> the signed-sqrt / ZZUG 'cd' path.
Sign categories on 97 (values not printed): zzxt, zzxt2 NEG; zzxt3, zzxt4 ZERO; zzxt5, zzxt6 POS.
=> model zzxt3 = mode-0 formula (ssqrt over cd), zzxt5 = band count (CA - CB) / (CA + CB) over the first lvlId levels.
'ls' sets another member (likely the pre-open flag BYTE [0x1b8]) -- OPEN, low priority.
SIDES: if ZZXT's [this+0xf8] is the same misc::hob::lvlPlain (see ZZOW.md; ZZXT's own dynamic_cast target not re-read), +0x10 = ASKS and
+0x28 = BIDS, so out = (CA - CB) / (CA + CB) = (asks in band - bids in band) / (...). ZZXT's 24-byte stride differs from lvlPlain's 0x30
levels -> ZZXT's object may be another hob view (e.g. an order-queue view): confirm its typeinfo before relying on this.
