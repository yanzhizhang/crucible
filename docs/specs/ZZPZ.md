# ZZPZ (cte::TermZZPZ): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 5 0x1052a0 compact rows 1-140 of 363; slot 7 0x10aed0 call / store /
constant overview of all 1382 rows). Status: **near-complete**; shares its algorithm with ZZYG. One term; the model uses
zzpz.a, zzpz.b, zzpz.c, zzpz.d.

## Slot 5 (snapshot; session windows)
A ring of 10 snapshots: slot index DWORD [0x188] advances mod 10 (imul 0x66666667 / sar 0x22 = ÷10). For each snapshot
the per-level arrays of the record (rec+0x48 → +0x08, +0x38, +0x20, +0x50: the four level arrays — prices and volumes of
both sides) are copied, 10 levels each, into the ring-slot rows of four member matrices [0xf8], [0x110], [0x128], [0x140]
(zero-filled when the record has fewer levels; a snapshot with no levels zeroes the row).
So the state is the last 10 snapshots × 10 levels × {bid px, bid vol, ask px, ask vol}.

## Slot 7 (outputs a..d; 1382 rows)
Ingredients visible in the overview:
- the lunch-free clock (34200 / 41400 / 46800 / 7200 / 54000, as ZZYG);
- exponential decay weights w = exp(-ln2 · dt / hl) with the 20-half-life cutoff (exp at plt 0x1b1b0, sign-flipped
  arguments via the 17aa30 mask; ln2 = 17afa0, 20 = 17af98);
- NaN masking (174a00 / 174a10 abs-vs-DBL_MAX tests) and 1e-5 tolerances (176b00);
- ~20 vector appends (0x7e920 realloc-insert): per-level or per-snapshot series built from the 10×10 ring;
- virtual pushes into two rolling objects (call rax) and stores of four outputs.
Reading: decay-weighted statistics of the last 10 snapshots' 10-level book (likely depth-change / OFI-type quantities per
level with time decay), condensed into four outputs.

## Slot 7 rows 1-554 (decoded): ZZYG's algorithm, evaluated at output time
Rows 1-300 repeat ZZYG slot 5 step for step: lunch-free clock, append the current best bid / ask to the touch vectors
[0x158..0x168] / [0x170..0x180], and match each against the previous snapshot's 10 level prices (|Δ| < 1e-5) to find
how many levels the touch moved. Rows 300-450: two EMA banks (entries at [0x1a8] and [0x1c0], 0x28-byte records with
hl +0x08, accumulators +0x10 / +0x18, time +0x20) are decayed (2^(-dt / hl) via exp, 20-half-life cutoff, NaN / 1e-10
guards) and updated; each output entry is
  out[k] = (E_a,k - E_b,k) / (E_a,k + E_b,k)
stored into the output vector [r15 + k·8] (rows 395-412, NaN / DBL_MAX → 0), one per configured half-life k.
Rows 450-554: the touch / ratio vectors are trimmed and re-appended (bookkeeping, as ZZYG rows 923-1207).
So ZZPZ = ZZYG's touch-level-movement imbalance, sampled as outputs at several half-lives (zzpz.a..d = 4 half-lives).

## Open
1. The window lengths / which touch statistic feeds bank a vs b (shared open item with ZZYG) and the four hl values (cfg).
2. Rows 555-900 skimmed: per matched level, the level's value (entries +0x08..+0x40) is appended to the touch vectors,
   then windowed sums form ratios clipped at 2 (17af90) — the same as ZZYG rows 560-922. Rows 900-1382 not skimmed.

## Formula-first block (2026-12-03)
Model columns zzpz.a, .b, .c, .d = out[0..3]. OUTPUT (slot 7 rows 395-412): out[k] = (E_a,k - E_b,k) / (E_a,k + E_b,k) over
two EMA banks ([0x1a8], [0x1c0]; entry hl +0x08, accum +0x10 / +0x18, time +0x20; 2^(-dt/hl), 20-half-life cutoff), one
per configured half-life k (4 entries -> a..d); NaN / DBL_MAX -> 0. The banks are updated at OUTPUT time in slot 7 with
the ZZYG touch statistics (rows 1-300: append best bid / ask, 1e-5 level match vs the previous snapshot; rows 555-900:
windowed sums, ratios clipped at 2). State: 10-snapshot x 10-level ring (slot 5).
OPEN (not chased): bank a vs b inputs (same open item as ZZYG x1 / x2), the 4 hl values (cfg), whether E is the decayed
sum or the mean (ZZYG slot 7 outputs the decayed sum).
INPUTS: runtime-only (10-level snapshot ring; cfg hl list).

## Slot 7 rows 330-463 -- instruction-level facts (97, 2026-12-03); registers set before row 330 marked UNREAD
Loop over entries i (rbp = 48 i): bank1[i] = [0x1a8] + 48 i pushed (inlined 0x1329d0 copy, devirtualised by vtable compare) with
x = xmm8 at clk = [rsp+0x10]; bank2[i] = [0x1c0] + 48 i pushed with x = xmm6 at the same clk (s' = s*w + x, n' = n*w + 1,
t' = max(clk, t), 20-half-life cutoff, |s'| < 1e-10 -> 0).
out[2i] (0x10b6ab..0x10b700, index r13d = 2i): (xmm2 - xmm5) / (xmm2 + xmm5); NaN (jp 0x10c963) / |.| > DBL_MAX -> replacement
register rdi (= xmm4 bits). out[2i+1] (0x10b706..0x10b7cd): bank1[i].s and bank2[i].s are each decayed to clk ([+0x20] t,
[+0x18] s, [+0x08] hl; branches 0x10c01e / 0x10bfe8 for the exp), then out = s1_dec - xmm4 * s2_dec (mulsd xmm2,xmm0 /
subsd xmm1,xmm2 with xmm0 = xmm4); same NaN / DBL_MAX replacement.
UNREAD (set before row 330): xmm8 / xmm6 (the pushed x1 / x2 -- expected to be ZZYG's per-lag up/down imbalances, NOT verified
here), xmm2 / xmm5 (operands of out[2i]), xmm4 (the coefficient / replacement value). Model columns zzpz.a..d = out[0..3] =
(entry 0: out[0], out[1]), (entry 1: out[2], out[3]).
Slot 7 rows 1-200 facts (2026-12-03): clk = lunch-free clock ([rsp+0x10]); ring of 10 rows (imul 0x66666667 / sar 0x22), c = DWORD
[0x188], prev = (c + 9) mod 10. For each entry i (DWORD list [0x190], L_i): row_b = (prev - L_i + 10) mod 10; reads level 0 of
row_b from [0xf8] (bid px), [0x128] (bid qty), [0x110] (ask px), [0x140] (ask qty) (px must be > 0); appends bid qty -> V_bid
[0x158], ask qty -> V_ask [0x170] (one entry per slot-7 call, i.e. per output event); if L_i > 0 a level-match walk follows
(0x10b240.., tolerance K 176b00, same pattern as ZZYG). Walk direction / appended values / window tests: UNREAD (next read).

## ZZPZ output formula -- instruction-level facts (97, 2026-12-03: 0x10b4fb..0x10b54a, 0x10bdff..0x10bef5, 0x10befa..0x10bfe3, 0x10b6ab..0x10b7cd)
K 17af90 = 2.0, K 17afa0 = ln 2, K 17aa30 = -0.0 (sign mask), K 17aa40 = 1.0; xmm4 = 0.0 throughout (pxor at 0x10b0f3).
Per entry i, at every slot-7 call:
 - per side (V_bid [0x158], V_ask [0x170], n = len): if n > 1: m = n >> 1; S1 = sum v[0 .. m), S2 = sum v[m .. n) (odd leftover
   included, 0x10bfbc / 0x10becc); r = S2 / S1; ind = [r >= 2.0] (cmpnlesd 2.0, r -> blendvpd; i.e. 0 when r < 2, else 1).
   if n <= 1: r = 1.0, ind = 0.   Bid: r_b = xmm5, ind_b = xmm6.  Ask: r_a = xmm2, ind_a = xmm8.
 - bank1[i] ([0x1a8] + 48 i).push(clk, ind_a); bank2[i] ([0x1c0] + 48 i).push(clk, ind_b)  (inlined 0x1329d0 copy).
 - out[2i]   = (r_a - r_b) / (r_a + r_b)          NaN / |.| > DBL_MAX -> 0 (rdi = bits of xmm4 = 0.0)
 - out[2i+1] = bank1[i].s * w1 - bank2[i].s * w2  (each decayed to clk: w = 2^-age, 0 when age >= 20 (xmm4 default), 1 when
               clk <= t); same NaN / DBL_MAX -> 0.
 => zzpz.a = out[0], zzpz.b = out[1] (entry 0), zzpz.c = out[2], zzpz.d = out[3] (entry 1).
V contents: first element appended per call = level-0 qty of row_b = (prev - L_i + 10) mod 10; with L_i > 0 the walk appends the
qty at the matching level of further rows (level match, tol K 176b00). UNREAD: whether V is cleared per call or persists across
calls (rows 450-554 trim / re-append), the walk's reference price and direction.
V CLEARED per entry per call (fact): 0x10b18d..0x10b1a4 sets [0x160] = [0x158] (V_bid end = begin) and 0x10b1b7..0x10b1c7 sets
[0x178] = [0x170] (V_ask) before the level-0 push_back; all other stores to [0x160] / [0x178] are push_backs at walk hits (qty
[row + 8 j] of [0x128] / [0x140]). Walk counter r14d from 1 while r14d <= L_i (0x10b4c2..0x10b4cd), rows further back from row_b
((.. + 10) mod 10), level match against row_b's level-0 price (bid: [rsp+0x70] path, ask: [rsp+8]); a row with no matching level
ends that side's walk (fall-through, as ZZYG). So V = [qty_lvl0(row_b), qty at the same price in row_b-1, row_b-2, ...] (<= L_i+1).
CFG CORRECTION (2026-12-03): ZZPZ has NO zzpz.* key in runtime_consts.tsv, and its ctor's only strings are 'name' and "{}.{}"
(three uses: 0x10a9d7, 0x10aa53, 0x10aacf). [0x190] (lag list) is stored at 0x10a5d7 and the bank vectors at 0x10ac2e ([0x1b0]) /
0x10acbd ([0x1c8]). So L_i and the bank hl values come from "{}.{}"-formatted lookups (name-keyed defaults), NOT from ZZYG-style
btsList / hls cfg lists. Their values / source: UNREAD.
PARAMETERS READ FROM THE BINARY (97, 2026-12-03; values in the private tsv only): the cfg entry of zzpz is empty, so the ctor's
default literals apply. [0x190] lag list = 2 x int32 at rodata 0x17d330 (8-byte load at 0x10a8fb -> 0x144da0 into r15 = rbp+0x190)
-> private keys zzpz.lag.0, zzpz.lag.1. Bank hl list [0x1d8] = 2 x double at rodata 0x17d340 (movapd at 0x10a91d -> 0x15aa40 into
rbp+0x1d8), consumed by both bank builders (0x10abf1 bank1 [0x1a8], 0x10ac67 / 0x10ae82 bank2 [0x1c0]) -> zzpz.hl.0, zzpz.hl.1.
These are the only rip-relative literal-block loads in the ctor (no second, per-universe block exists).
SLOT 5 GATE + CURSOR (0x1052a0.., 2026-12-03, facts): time = rec+0x20 (movsd xmm1,[rsi+0x20]); tod < 34199.99999 (K 17a998) -> return,
then the 41550 (K 17a9a0) window test -> return (0x105548): the ring write IS gated by the session tod windows on rec+0x20.
c = DWORD [0x188] read at the start (0x105313), row c written, then c = (c + 1) mod 10 stored at 0x10553a (end of the slot).
So in slot 7, prev = (c + 9) mod 10 = the most recently written (latest in-session) snapshot.
