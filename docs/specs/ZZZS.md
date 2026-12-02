# ZZZS (cte::TermZZZS): engine spec decoded from the runtime (complete, one field name to confirm)

Sources: relay 2026-11-30 (slot 7 0x1326d0, 40 rows); 97 listing 2026-12-02 slot 5 0x133490 (rows 1-34 paged).
Status: **complete** for slots 5 / 7. Slot 12 0x132810 (153 instr) paged 2026-12-02. To confirm: rec+0x70 is the open price (by the snapshot
layout last 0x60 / preclose 0x68 / open 0x70 / high 0x78 / low 0x80, as ZZXU's 0x78 / 0x80 = high / low).

## Members
[0x190] H (running max of rec+0x78), [0x1a0] L (running "min" of rec+0x80), [0x198] last price, [0x1a8] F0 (first
nonzero rec+0x70), Ema@0x100 (w [0x110], s [0x118]), Ema@0x130 (w [0x140], s [0x148]), Ema@0x160 (w [0x170],
s [0x178]), [0x1b0] R, BYTE [0x1b8] pre-open flag.

## Slot 5 (snapshot)
1. Same session gate as ZZRG (tod windows K 17a998 / 17a9a0 / 17a9a8 / 17a9b0); clk = trading clock; clk <= 0 -> skip
   unless BYTE [0x1b8].
2. p = rec+0x60, f = rec+0x70, h = rec+0x78, l = rec+0x80.
   - H: if [0x190] == 0 or h > [0x190]: [0x190] = h; else h = [0x190].
   - L: if [0x1a0] == 0 or l < [0x1a0]: [0x1a0] = l; else l = [0x1a0]. (No l > 0 test: a zero low is stored, and the
     next snapshot then replaces it because [0x1a0] == 0.)
   - [0x198] = p. If [0x1a8] == 0: [0x1a8] = f. F0 = [0x1a8].
3. If F0 + H + p + L <= 0 or NaN: stop.
4. Ema@0x100.push(clk, p - F0); Ema@0x130.push(clk, H - L).
5. If [0x140] == 0 or m2 = [0x148] / [0x140] == 0: stop. m1 = [0x118] / [0x110] (0 when [0x110] == 0).
6. R = m1 / m2; [0x1b0] = R; Ema@0x160.push(clk, R).

## Slot 7 (outputs)
Zero before the open. out[0] = R = [0x1b0]; out[1] = R - [0x178] / [0x170] (just R when [0x170] == 0).
Reading: R = EMA(p - open) / EMA(day range): where the price sits relative to the open, in units of the day's range;
out[1] is its deviation from its own EMA. Both are scale free.

## Slot 12 (end-of-day save)
If the argument equals [0x1c0]: return, nothing saved. Otherwise 9 doubles go to the carry map through the key-string
vector at [0x1d0] (0x20-byte std::string entries, map operator[] at 0xb6330), in order:
[0x110] [0x118] [0x120] (Ema@0x100 w s t), [0x140] [0x148] [0x150] (Ema@0x130), [0x170] [0x178] [0x180] (Ema@0x160).
Not saved: H [0x190], L [0x1a0], last price [0x198], F0 [0x1a8], R [0x1b0] -- these restart each day even with loadCp.
Observed: the 224 p1_intrading_dcp/20261130.jz and sod/p1_intrading_dcp/20261130.jz (sid -> 7498 "<term>.<field>"
keys) contain no key with "zzzs", so in production no ZZZS state was carried into 1201 (either the [0x1c0] skip fired
or the instance saves under another name). The engine should start the three Emas empty unless a key is found.
