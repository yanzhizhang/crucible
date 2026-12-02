# ZZXU (cte::TermZZXU): engine spec decoded from the runtime (complete)

Sources: 97 listings regenerated 2026-12-02 from /work/exec/libCtePolicyBTE.so (vtable via typeinfo, slot files under
/work/exec_x_asm/ZZXU/): slot 5 0x129130 (165 instr), slot 7 0x12adc0 (84), slot 12 0x12a5d0 (113), ctor around
0x12bbdb. Status: **complete** (no open items). One term; the model uses zzxu.a and zzxu.b.

Supersedes the earlier partial reading: rec+0x78 / rec+0x80 are a high / low (not cumulative volume / turnover),
[0x128] is a time (not a clipped count), K 17af80 is 60.0 (not 6), and the outputs are not RMS / signed means.

## Config (ctor)
cfg keys: type, hl, tm, loadCp.
- hl -> [0x190] (default 300.0, K 17a9d0); copied into both Ema objects: Ema@0x130 ([0x138]) and Ema@0x160 ([0x168]).
- tm -> [0x198] (default 3.0, K 17af78): band multiplier.
- ctor zeroes [0xf8] [0x100] [0x108] [0x110] [0x118] [0x120] [0x128] [0x1a8], BYTE [0x1a0] (pre-open flag) = 0.

## Members
| member | meaning |
| --- | --- |
| Ema@0x130 (w [0x140], s [0x148], t [0x150]) | EMA of last price, half-life hl |
| Ema@0x160 (w [0x170], s [0x178], t [0x180]) | EMA of range H - L, half-life hl |
| [0xf8] | H: running max of rec+0x78 (high) |
| [0x100] | L: running min of rec+0x80 (low), zeros ignored |
| [0x108] | last price seen |
| [0x110] / [0x118] | lower band / upper band |
| [0x120] | direction: +1.0 (K 17aa40) / -1.0 (K 17a9c8) |
| [0x128] | trading-clock time of the last band update |
| [0x190] / [0x198] | hl / tm |

## Slot 5 (snapshot)
Local time of day tod = (rec+0x18 + 28800) mod 86400; skip unless tod >= 34199.99999 (K 17a998). clk = trading clock
(0x132aa0, lunch-free); skip unless clk >= 0 (or the pre-open flag [0x1a0]). p = rec+0x60 (last price); skip if p <= 0.
1. Ema@0x130.push(clk, p).
2. h = rec+0x78, l = rec+0x80: H = h if H == 0 or h > H (h > 0); L = l if L == 0 or (l > 0 and l < L).
3. [0x108] = p; Ema@0x160.push(clk, H - L).
4. Gate: if clk - [0x128] < 60.0 (K 17af80) stop here; else [0x128] = clk.
5. m = 0.5 * (H + L) (K 176480; the stack temporaries re-stored at 129287-12929e are [rsp+0x10] = H, [rsp+0x8] = L),
   X = tm * (Ema@0x160 s / w) (0 when w == 0); lo = m - X, hi = m + X. I.e. a SuperTrend on hl2 with an EMA range.
   - p > [0x118]: dir = +1; [0x110] = max([0x110], lo); [0x118] = hi.
   - else p < [0x110]: dir = -1; [0x110] = lo; [0x118] = min([0x118], hi).
   - else (inside): if dir > 0: [0x110] = max([0x110], lo); if dir < 0: [0x118] = min([0x118], hi).
   Note: the Ema pushes (1-3) happen on every snapshot; only the band update is gated to once per 60 s.

## Slot 7 (outputs)
u = fmod(t, 86400) (UTC seconds of day, K 176b08); clk = u - 5400 - max(0, min(u, 18000) - 12600) (K 17a980 5400 = 09:30,
17a988 12600 = 11:30, 17a990 18000 = 13:00 China time). If clk <= 0: a = b = 0.
- R = [0x178] / [0x170] (0 if [0x170] == 0); P = [0x148] / [0x140] (0 if [0x140] == 0).
- B = [0x110] if dir > 0 else [0x118].
- x = R / P; zzxu.a = sign(x) * sqrt(|x|) (andpd 174a00 abs, sqrtsd, xorpd 17aa30 sign; 0 when x == 0).
- zzxu.b = B / P.

## Slot 12 (end-of-day save)
Unless the argument equals [0x1a8], writes 12 doubles to the carry buffer [0x1b8] (0x20-byte keyed entries), in order:
[0x140] [0x148] [0x150] [0x170] [0x178] [0x180] [0xf8] [0x100] [0x110] [0x118] [0x108] [0x120].
Not saved: [0x128] (the 60 s gate restarts each day). With loadCp, H / L carry across days, so the range includes the
previous days' extremes until exceeded.
