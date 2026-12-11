# ZZYG (cte::TermZZYG)

Engine: research/engine/cpp/families/zzyg.hpp. Two terms (zzyg, zzyg2); outputs <term>.<i>.a / .b per list entry i.
Model columns: zzyg.0.a, zzyg.1.a, zzyg2.0.b. Inputs: runtime-only (snapshot levels).
cfg lists: <term>.hls.<i> (half-lives), <term>.btsList.<i> (lags).

## Source
Vtable 0x1b4990; ctor 0x12cf05..0x12d4a5; slot 5 0x130fc3..0x13235c (bank inputs 0x131580..0x131b32,
0x131c00..0x131fd5, 0x1320e0, 0x1321a0..0x1321c3, 0x1324b4..0x1324eb); slot 7 0x12af30.

## Constants
17af98 = 20.0 (decay cutoff in half-lives, as the shared Ema), 17afa0 = ln 2, 1760d8 / e0 / e8 = 34200 / 41400 / 46800
(09:30 / 11:30 / 13:00 seconds of day), 17b8e0 = 7200, 17b8e8 = 14400, 17b8f0 = 54000 (15:00). Level-match tolerance
K 176b00 (1e-5).

## Config (ctor)
- 'btsList' read at 0x12cf05; the int vector moved into [0x190..0x1a0] at 0x12cf75 -> lags L_i = btsList.i.
- 'hls' read at 0x12cfc3; the bank objects are built afterwards ([0x1a8..0x1b8] end stored 0x12d33a, [0x1c0..0x1d0]
  end stored 0x12d4a5) -> bank hl = hls.i, one object per hls entry.

## Slot 5 (snapshot)
1. Session tod gate on rec+0x20, the exchange stamp (0x130fc3 movsd xmm1,[rsi+0x20]), as ZZPZ / ZZWJ: whole-second
   tod, 34199.99999 <= tod < 41550 or 46799.99999 <= tod <= 54150.
2. Ring of 50 snapshots (index (c + 50 - k) mod 50, c = DWORD [0x188]; imul 0x51eb851f / 0x32). Row c is written with
   the current snapshot at the start (0x1310d0). Ring matrices (10 levels each, +0x00..+0x48): [0xf8] and [0x110]
   prices, [0x128] and [0x140] quantities, one pair per side. Empty snapshots zero-fill the row.
3. xmm4 / xmm5 = the two sides' level-0 prices of row c (the current snapshot; 0x131586 / 0x13158b).
4. For each entry i (r13 = 0 .. count-1):
   a. Clear the two work vectors [0x158..0x168] and [0x170..0x180].
   b. If L_i <= 0: no search. Else per side (only if its touch price > 0): k = 0, 1, ..., L_i: row = (c + 50 - k)
      mod 50 (k = 0 = the current snapshot, just written); find the first level j (0..9) with
      |touch - price[row][j]| < tol; if found: V.push_back(qty[row][j]); if no level matches: stop.
      V is newest first.
   c. Windows per side: n = len(V); m = n / 3 (signed int division, imul 0x55555556).
      S1 = sum v[0 .. m), S2 = sum v[m .. 2m). The up test's third sum starts ONE ELEMENT EARLY: S3u = sum
      v[2m-1 .. n) = v[2m-1] + S3 (0x131ccf / 0x131ebf: start = begin + 2m - 1; n % 3 leftovers at the end). The
      down test uses S3 = sum v[2m .. n). n <= 2 -> all indicators 0.
      - up = 1 iff S2 > S1 and S3u > S2, both strict (0x131d9e / 0x131da9; second side 0x131f8e, cmpnltsd + blendvpd;
        either failing -> 0x1320e0).
      - down = 1 iff NOT(S1 < S2) and NOT(S3 > S2) (0x131dc7 / 0x131de0, 0x131fb2; cmpnlesd + blendvpd).
      Registers of the second side's block 0x131df0..0x131fd5: S1 = xmm10, S2 = xmm1, S3u = xmm9, S3 = xmm3.
      For m = 1 the second up test is v[1] + S3 > v[1], always true for positive queues: up = S1 < S2.
   d. x1 = (askUp - bidUp) / (askUp + bidUp) (0x131aca..0x131af9: xmm9, xmm13).
      x2 = (bidDown - askDown) / (bidDown + askDown) (0x131678..0x131694: xmm11, xmm10).
      Sides by member offset (LEVELS.md).
      NaN (0/0) or |x| > DBL_MAX -> x = 0 and still pushed (0x131b03 -> 0x131b27; 0x131699 -> 0x131ba0).
   e. bank1[i] = [0x1a8] + 48 i, bank2[i] = [0x1c0] + 48 i (0x30-byte objects, vtable at +0); push(clk = xmm8, x1 / x2).
      Inlined when the vtable push == 0x1329d0: t' = max(clk, t +0x20); age = (t' - t) / hl +0x08; age >= 20 -> w = 0,
      else w = 2^-age (0x131fe0 exp branch); s' = s*w + x (|s'| < 1e-10 -> 0), n' = n*w + 1; t = t'. Otherwise the
      virtual push (0x131b38 / 0x131bb5) with the same (clk, x).
5. c = (c + 1) mod 50 at the end (0x1321a0..0x1321c3), after both walks and all pushes.

## Slot 7 (outputs)
For each configured entry i (stride 0x10 in the output vector [this+0x40]); clk = lunch-free trading clock:
<term>.i.a = bank1[i] s decayed to now, <term>.i.b = bank2[i] s decayed to now. For an entry (hl +0x08, sum s +0x18,
last time t +0x20): age = (clk - t) / hl; value = s * 2^(-age) if 0 < age < 20; s if clk <= t; 0 if age >= 20;
NaN / |v| > DBL_MAX -> 0. The decayed sum s (not s / weight) is output.

## Open
1. The per-element hls -> bank object loop in the ctor is not traced (one object per hls entry assumed).
2. The walk's first row (k = 0, the current snapshot) and the sides of x1 / x2 are fixed by PM's output and
   LEVELS.md; the walk's start index is to be re-read in the listing.
3. Listing anchor for that re-read: the down test sums v[2m .. n) as S3, ask in xmm0 from 0x131d39, bid in xmm3.
