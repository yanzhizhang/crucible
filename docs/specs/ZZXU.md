# ZZXU (cte::TermZZXU)

Engine: research/engine/cpp/families/zzxu_pm.hpp (zzxu.hpp is the older candidate search; its state keys are not
PM's). One term zzxu; outputs zzxu.a, zzxu.b (both model columns). A SuperTrend on the day's (H + L) / 2 with an
Ema-of-range width.

## Source
Slot 5 0x129130, slot 7 0x12adc0, slot 12 0x12a5d0, ctor near 0x12bbdb.

## Config (ctor)
cfg keys: type, hl, tm, loadCp.
- hl -> [0x190] (default literal K 17a9d0); copied into both Ema objects: Ema@0x130 ([0x138]) and Ema@0x160 ([0x168]).
- tm -> [0x198] (default literal K 17af78): band multiplier.
- The ctor zeroes [0xf8] [0x100] [0x108] [0x110] [0x118] [0x120] [0x128] [0x1a8]; BYTE [0x1a0] (pre-open flag) = 0.

## Members
| member | meaning |
| --- | --- |
| Ema@0x130 (w [0x140], s [0x148], t [0x150]) | Ema of last price, half-life hl |
| Ema@0x160 (w [0x170], s [0x178], t [0x180]) | Ema of range H - L, half-life hl |
| [0xf8] | H: running max of rec+0x78 (high) |
| [0x100] | L: running min of rec+0x80 (low), zeros ignored |
| [0x108] | last price seen |
| [0x110] / [0x118] | lower band / upper band |
| [0x120] | direction: +1.0 (K 17aa40) / -1.0 (K 17a9c8) |
| [0x128] | trading-clock time of the last band update |
| [0x190] / [0x198] | hl / tm |

## Start-up (loadCp)
From yesterday's slot-12 save: both Emas (zzxu.p.sum / .wgt / .t, zzxu.a.sum / .wgt / .t), zzxu.high, zzxu.low,
zzxu.lower, zzxu.upper, zzxu.last, zzxu.dir. H / L carry across days, so the range includes the previous days'
extremes until exceeded. [0x128] is not carried (the 60 s gate restarts each day).

## Slot 5 (snapshot)
Local time of day tod = (rec+0x18 + 28800) mod 86400 inside the session windows (first literal 34199.99999,
K 17a998). clk = trading clock (0x132aa0, lunch-free); skip unless clk >= 0 (or the pre-open flag [0x1a0]).
p = rec+0x60 (last price); skip if p <= 0.
1. Ema@0x130.push(clk, p).
2. h = rec+0x78, l = rec+0x80: H = h if h > 0 and (H == 0 or h > H); L = l if l > 0 and (L == 0 or l < L).
3. [0x108] = p; Ema@0x160.push(clk, H - L).
4. Gate: if clk - [0x128] < 60.0 (K 17af80) stop here; else [0x128] = clk.
5. m = 0.5 * (H + L) (K 176480; the stack temporaries re-stored at 129287-12929e are [rsp+0x10] = H, [rsp+0x8] = L),
   X = tm * (Ema@0x160 s / w) (0 when w == 0); lo = m - X, hi = m + X.
   - p > [0x118]: dir = +1; else p < [0x110]: dir = -1; else dir unchanged.
   - dir > 0: [0x110] = max([0x110], lo); [0x118] = hi.
   - dir < 0: [0x110] = lo; [0x118] = min([0x118], hi).
   So the dir-side band ratchets and the off-side band is rewritten from the basic band at every update.
   The Ema pushes (1-3) happen on every snapshot; only the band update is gated to once per 60 s.

## Slot 7 (outputs)
u = fmod(t, 86400) (UTC seconds of day, K 176b08); clk = u - 5400 - max(0, min(u, 18000) - 12600) (K 17a980 5400 =
09:30, 17a988 12600 = 11:30, 17a990 18000 = 13:00 China time). If clk <= 0: a = b = 0.
- R = [0x178] / [0x170] (0 if [0x170] == 0); P = [0x148] / [0x140] (0 if [0x140] == 0).
- B = [0x110] if dir > 0 else [0x118].
- x = R / P; zzxu.a = sign(x) * sqrt(|x|) (andpd 174a00 abs, sqrtsd, xorpd 17aa30 sign; 0 when x == 0).
- zzxu.b = B / P.

## Slot 12 (end-of-day save)
Unless the argument equals [0x1a8], writes 12 doubles to the carry buffer [0x1b8] (0x20-byte keyed entries), in order:
[0x140] [0x148] [0x150] [0x170] [0x178] [0x180] [0xf8] [0x100] [0x110] [0x118] [0x108] [0x120].

## Open
1. The engine's day-end state did not agree with PM's .jz when last compared (the range Ema's sum and the band levels
   differ; Ema times and weights agree), so a pushed range value or the band rule is still off somewhere.
2. Step 5's rewrite of the off-side band on a row inside the band, and the lunch exclusion in the slot-5 gate, are
   fixed by PM's state, not re-read in the listing.
