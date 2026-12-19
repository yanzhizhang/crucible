# ZZZS (cte::TermZZZS)

Engine: research/engine/cpp/families/zzrg.hpp (shared with ZZRG). One term zzzs; outputs zzzs.a, zzzs.b.
cfg keys: zzzs.hl (the three Emas), zzzs.loadCp.

## Source
Slot 5 0x133490, slot 7 0x1326d0, slot 12 0x132810.

## Members
[0x190] H (running max of rec+0x78), [0x1a0] L (running "min" of rec+0x80), [0x198] last price, [0x1a8] F0 (first
nonzero rec+0x70), Ema@0x100 (w [0x110], s [0x118]), Ema@0x130 (w [0x140], s [0x148]), Ema@0x160 (w [0x170],
s [0x178]), [0x1b0] R, BYTE [0x1b8] pre-open flag.

## Start-up (loadCp)
Unless loadCp is false, the three Emas would be loaded from yesterday's .jz in slot 12's save order (224's production .jz
holds no zzzs key, start-of-day seed and end of day, so in production they start empty every day): zzzs.c (p - F0),
zzzs.h (H - L), zzzs.r (R), each .sum / .wgt / .t. A missing key leaves that Ema empty.
H, L, last price, F0 and R restart each day.

## Slot 5 (snapshot)
1. Same session gate as ZZRG (tod windows K 17a998 / 17a9a0 / 17a9a8 / 17a9b0); clk = trading clock; clk <= 0 -> skip
   unless BYTE [0x1b8].
2. p = rec+0x60, f = rec+0x70, h = rec+0x78, l = rec+0x80.
   - H: if [0x190] == 0 or h > [0x190]: [0x190] = h; else h = [0x190].
   - L: if [0x1a0] == 0 or l < [0x1a0]: [0x1a0] = l; else l = [0x1a0]. No l > 0 test: a zero low is stored, and the
     next snapshot then replaces it because [0x1a0] == 0.
   - [0x198] = p. If [0x1a8] == 0: [0x1a8] = f. F0 = [0x1a8].
3. If F0 + H + p + L <= 0 or NaN: stop.
4. Ema@0x100.push(clk, p - F0); Ema@0x130.push(clk, H - L).
5. If [0x140] == 0 or m2 = [0x148] / [0x140] == 0: stop. m1 = [0x118] / [0x110] (0 when [0x110] == 0).
6. R = m1 / m2; [0x1b0] = R; Ema@0x160.push(clk, R).

## Slot 7 (outputs)
Zero before the open. out[0] = R = [0x1b0]; out[1] = R - [0x178] / [0x170] (just R when [0x170] == 0).
Reading: R = Ema(p - open) / Ema(day range): where the price sits relative to the open, in units of the day's range;
out[1] is its deviation from its own Ema. Both are scale free.

## Slot 12 (end-of-day save)
If the argument equals [0x1c0]: return, nothing saved. Otherwise 9 doubles go to the carry map through the key-string
vector at [0x1d0] (0x20-byte std::string entries, map operator[] at 0xb6330), in order:
[0x110] [0x118] [0x120] (Ema@0x100 w s t), [0x140] [0x148] [0x150] (Ema@0x130), [0x170] [0x178] [0x180] (Ema@0x160).
Not saved: H [0x190], L [0x1a0], last price [0x198], F0 [0x1a8], R [0x1b0].

## Open
1. Confirm rec+0x70 is the open price (by the snapshot layout last 0x60 / preclose 0x68 / open 0x70 / high 0x78 /
   low 0x80, as ZZXU's 0x78 / 0x80 = high / low).
2. Why the production checkpoint holds no zzzs key although slot 12 saves them (the [0x1c0] skip, or another instance
   name). Settled for the replay: none is carried.
