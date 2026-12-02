# ZZYG (cte::TermZZYG): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 7 0x12af30 filtered rows 1-194 of 195; constants). Snapshot slot 5
(1207 rows) not paged. Status: **partial**. Two terms.

## Constants
17af98 = 20.0 (decay cutoff in half-lives, as the shared Ema), 17afa0 = ln 2, 1760d8 / e0 / e8 = 34200 / 41400 / 46800
(09:30 / 11:30 / 13:00 seconds of day), 17b8e0 = 7200, 17b8e8 = 14400, 17b8f0 = 54000 (15:00).

## Slot 7 (outputs)
1. Local seconds of day (rec time + 8 h mod 86400); a session-time axis that removes the lunch break
   (morning 09:30-11:30 → 0..7200, afternoon 13:00-15:00 → 7200..14400).
2. History vector H = [0x1a8] (entries 0x28 bytes: [+0x8] base value, [+0x18] value, [+0x20] value / time), count =
   ([0x198] - [0x190]) / 8 with an index vector [0x190..0x198].
3. For each entry: r = (v - base) / base (rows 99-100, 124-125), clipped (comisd vs K / 17a9a8..17a9b0 window bounds); weight
   w = exp(-ln2 · dt / hl) (exp, plt 1b1b0), skipped when dt / hl > 20; accumulates Σ w·r and Σ w into output vectors at
   [r15 + r12] (per-horizon slots, written twice per entry: [r15+r12] and [r15+r12-8]).
Reading: decay-weighted average of returns of past snapshots relative to their own base, on a lunch-free clock, for several
half-lives (hl per output slot from [0x1c0]).

## Slot 5 (snapshot; rows 1-339 read)
- Lunch-free session clock as in slot 7 (34200 / 41400 / 46800, 7200 / 14400 / 54000), 5-s guard bands (17a9a8 / 17a9b0).
- Ring slot DWORD [0x188]: copies 10 level values (+0x00..+0x48) of seven per-level snapshot arrays (both sides' prices
  and volumes, plus order counts) into the ring rows of the member matrices [0x110] / [0x128] / [0x140] / … — the same
  10-snapshot × 10-level layout as ZZPZ.
- Then for every history entry e in H = [0x190..0x198] (0x28-byte records: +0x08 hl, +0x10 / +0x18 accumulators,
  +0x20 last time): age = (now - e.t) / e.hl; if age >= 20: reset; else decay w = exp(-ln2 · age) and update
  e.+0x18 = e.+0x18 · w + x, e.+0x10 = e.+0x10 · w + 1 (blendvpd NaN masking, 1e-10 guard), e.t = now.
  So H holds one EMA per configured half-life, all fed with the same per-snapshot value x.

- rows 340-382: a second EMA bank on [rbx+0x1c0] fed with x = (A - B) / (A + B) of two EMA means (NaN / DBL_MAX masked).
- rows 383-414: the current best bid / best ask values are appended to two growing vectors [0x158..0x168] / [0x170..0x180].
- rows 415-559: for the current best bid (xmm4) and best ask (xmm5), search the previous snapshot's 10 level prices of the
  same side for a match within 1e-5 (K 176b00) → the level index where today's touch sat one snapshot ago (0 = unchanged
  touch, k = the book moved by k levels, none = new level).

- rows 560-922: rolling sums (unrolled by 2) over windows of the appended touch-value vectors [0x158] / [0x170] and the
  [0x1a8] series, for several window lengths (6 sums: xmm12, xmm3, xmm11, xmm10, xmm1, xmm9); pairwise comparisons clip
  each ratio to <= 1 (K 17aa40); a ratio r then enters the EMA bank as w = 2^(-r) (exp(-ln2 · r), plt exp). Two virtual
  pushes (call rax / rdx) feed the per-half-life entries H.

- rows 923-1207: bookkeeping only — appends to the touch / ratio vectors (0x7e920), ring cursor DWORD [0x188] advanced,
  ring rows zero-filled on empty snapshots, 1e-5 match tolerances, the session-end bound 17b8e8 (14400). No new formula.
Slot 5 is now fully read.

## Open
1. The window lengths of the six rolling sums and which pairs form each ratio (needs the raw rows 560-760 with register
   tracking, ~1 page), plus the output count / hl list [0x1c0].
2. Output count and the hl list ([0x1c0] vector), plus the clip window constants.

## Formula-first block (97 listing 2026-12-03; slot 7 0x12af30 exact, slot 5 0x131a80..0x131e00 skimmed)
Model columns: zzyg.0.a, zzyg.1.a, zzyg2.0.b. cfg lists: <term>.hls.<i> (half-lives), <term>.btsList.<i> (zzyg 2 / 2, zzyg2 1 / 1).
OUTPUT (slot 7, exact): for each configured entry i (stride 0x10 in the output vector [this+0x40]):
  <term>.i.a = bank1[i] decayed to now,  <term>.i.b = bank2[i] decayed to now, where for an entry (hl +0x08, sum s +0x18,
  last time t +0x20): age = (clk - t) / hl; value = s * 2^(-age) if 0 < age < 20; s if clk <= t; 0 if age >= 20;
  NaN / |v| > DBL_MAX -> 0. NOTE: the decayed SUM s (not s / weight) is output. clk = lunch-free trading clock.
  bank1 = [0x1a8] (0x30-byte objects, virtual push), bank2 = [0x1c0].
STATE (slot 5, per snapshot, session windows): best bid / best ask appended to vectors [0x158] / [0x170] (one per snapshot;
  trimmed / bounded by btsList -- OPEN). Per side, the vector's last 3m entries (m = n / 3, integer) are cut into three
  consecutive windows with sums S1 (oldest), S2, S3 (newest): S1 < S2 < S3 -> up = 1; S1 > S2 > S3 -> down = 1 (blendvpd /
  cmpnlesd selection; equal sums -> 0). With fewer than 3 entries all indicators are 0.
  bank1[i].push(clk, x1), x1 = num / (U + D) where U, D are the side indicators (xmm9 + xmm13); num = their difference
  (sign convention OPEN: ask-up vs bid-up); NaN (0/0) / DBL_MAX -> skipped (jp / jbe to the no-push path).
  bank2[i].push(clk, x2) with x2 = (A - B) / (A + B) of two EMA means (rows 340-382), NaN masked.
  Each push: s = s * 2^(-age) + x, w = w * 2^(-age) + 1, t = clk (shared Ema rule).
OPEN (not chased): exact numerator / sign of x1, the A / B of x2, how btsList bounds the vectors, the 1e-5 level-match
  index (rows 415-559) -- whether it feeds x1 or is bookkeeping.
INPUTS: runtime-only (snapshot best bid / ask; cfg lists hls / btsList).
BANK 2 input (slot 5 rows 262-400, 2026-12-03): a third EMA set H = [0x190..0x198] (0x28-byte entries: hl +0x08, weight +0x10,
  sum +0x18, time +0x20; t' = max(clk, t), shared rule) is updated every snapshot with values taken from the current ring row
  (xmm5 = [row of [rbx+0x...]] first level, xmm4 = the other side's first level -- read as best bid / best ask level QTY,
  flag); while looping over H two accumulators are built (xmm11 = A, xmm10 = B: per-entry decayed means of the two sides);
  then x2 = (A - B) / (A + B) (NaN / DBL_MAX masked) and every bank-2 entry ([0x1c0]) gets push(clk, x2).
  So <term>.i.b = decayed sum (hl_i) of the touch-qty imbalance (A - B) / (A + B) of the H EMAs. Sign / which side is A: OPEN.
x1 PINNED (slot 5 0x131d9e..0x131de5 + 0x1320e0, 2026-12-03): per side the last 3m entries (m = n / 3) of the touch vector are
summed in three consecutive windows S1 (oldest), S2, S3. ASK vector [0x170]: S1 < S2 < S3 (strict, comisd / jbe) -> xmm13 = 1.0,
else xmm13 = 0 (0x1320e0 path). BID vector [0x158] (block 0x131df0..0x131f58): the same rising test -> xmm9 = 1.0 / 0.
x1 = (xmm9 - xmm13) / (xmm9 + xmm13) = (bidUp - askUp) / (bidUp + askUp): +1 only bids rising, -1 only asks rising,
0 both, NaN (no push: the jp / DBL_MAX guard skips) when neither. Falling windows play no role in x1.

## Slot 5 bank-1 / bank-2 inputs -- instruction-level read (97, 2026-12-03, 0x131580..0x131b32, 0x131c00..0x131fd5, 0x1320e0, 0x1321c0..0x13235c). FACTS ONLY; supersedes the "H EMA set" and "touch vector = best price" text above (both were wrong).
Members: ring of 50 snapshots (index (c + 50 - k) mod 50, c = DWORD [0x188]; imul 0x51eb851f / 0x32). Matrices of ring rows (10 levels
each, +0x00..+0x48): [0xf8] bid price, [0x110] ask price, [0x128] bid qty, [0x140] ask qty. xmm4 = bid level-0 price of the current
ring row, xmm5 = ask level-0 price of the current ring row (0x131586 / 0x13158b). Tolerance K 176b00.
[0x190..0x198] = int vector of LAGS L_i (one per entry i; = cfg <term>.btsList.i -- binding by name UNREAD, order matches).
For each entry i (r13 = 0 .. count-1), every snapshot:
 1. clear the two vectors V_bid = [0x158..0x168], V_ask = [0x170..0x180].
 2. if L_i <= 0: no search. Else BID walk (only if xmm4 > 0): k = 1, 2, ...: row = ring (c + 50 - k) mod 50; find the level j (0..9, first
    in order) with |xmm4 - bidPrice[row][j]| < tol; if found: V_bid.push_back(bidQty[row][j]) and continue while k <= L_i; if no level
    matches: stop. ASK walk (only if xmm5 > 0): the same with askPrice [0x110] / askQty [0x140] -> V_ask.
    (Whether row (c - 1) is the current snapshot or the previous one depends on where c advances: UNREAD.)
 3. Per side with n = len(V) > 2: m = n / 3 (int); three consecutive window sums S1, S2, S3 over the vector (S1 = first m entries =
    nearest k, ... -- window ORDER vs k: read as consecutive thirds of the vector; exact start index UNREAD) .
    ASK: askUp = 1 iff S2 > S1 and S3 > S2 (strict, 0x131d9e / 0x131da9); askDown = 1 iff NOT(S1 < S2) and NOT(S3 > S2)
    (0x131dc7 / 0x131de0 cmpnlesd + blendvpd). n <= 2 -> both 0.
    BID: bidUp (xmm9) / bidDown (xmm10) from the same structure (0x131f8e..0x131fcf: comisd / cmpnltsd / cmpnlesd + blendvpd);
    register-to-window mapping on the bid side not traced instruction by instruction: UNREAD (structure identical).
 4. x1 = (bidUp - askUp) / (bidUp + askUp)   (0x131aca..0x131af9: xmm9, xmm13)
    x2 = (askDown - bidDown) / (askDown + bidDown)   (0x131678..0x131694: xmm11, xmm10)
    NaN (0/0) or |x| > DBL_MAX -> x := 0 and STILL pushed (0x131b03 jp -> 0x131b27 xmm1 = 0; 0x131699 jp -> 0x131ba0 xmm1 = 0).
 5. bank1[i] = object at [0x1a8] + 48 i, bank2[i] = object at [0x1c0] + 48 i (0x30-byte objects, vtable at +0). push(clk = xmm8, x):
    inlined when the vtable push == 0x1329d0: t' = max(clk, t_+0x20); age = (t' - t) / hl_+0x08; age >= 20 -> w = 0, else w from
    0x131fe0 (exp path, not re-read: UNREAD, assumed 2^-age as 0x1329d0); s' = s*w + x (|s'| < 1e-10 -> 0), n' = n*w + 1; t = t'.
    Otherwise the virtual push is called (0x131b38 / 0x131bb5) with the same (clk, x).
OUTPUT (slot 7): <term>.i.a = bank1[i] s decayed to now, <term>.i.b = bank2[i] s decayed to now (decayed SUM, not s / n).
cfg: <term>.hls.i = the bank objects' hl (+0x08) -- binding UNREAD; <term>.btsList.i = L_i (lag depth of the walk).
Window order (0x131c00..0x131c6a, ask side): S1 is summed from the vector BEGIN (v[0] = k = 1, the nearest past snapshot) over m
entries (pairs unrolled), S2 over the next m. So "up" (S1 < S2 < S3) = the queue qty at today's touch price was LARGER further back
(shrinking toward now). S3's exact range (third m vs last m when n % 3 != 0): UNREAD.

## The four UNREAD items closed (97, 2026-12-03) -- facts
1. RING CURSOR: row c = DWORD [0x188] is written with the current snapshot at the start of slot 5 (0x1310d0 uses [0x188] for the
   row copy); c advances only at the END (0x1321a0..0x1321c3: c = (c + 1) mod 50, after both walks and pushes). So during the walk,
   k = 1 -> row (c + 49) mod 50 = the PREVIOUS snapshot; xmm4 / xmm5 = row c level 0 = the CURRENT snapshot's best bid / ask price.
2. WINDOWS: V order = k = 1 first (newest previous snapshot first). m = n / 3 (signed int division, imul 0x55555556).
   S1 = sum v[0 .. m), S2 = sum v[m .. 2m), S3 = sum v[2m .. n) (to the vector END, so n % 3 leftovers go into S3). A second sum S3'
   over v[2m .. n) (same start, same end pointer as read) is used by the "down" test. m == 1 takes a separate unrolled path
   (0x1324b4 / 0x1324cb / 0x1324eb: single-element sums, same tests).
3. BID SIDE (0x131df0..0x131fd5): S1 = xmm10, S2 = xmm1, S3 = xmm9, S3' = xmm3.
   bidUp (xmm9)   = 1 iff S2 > S1 (0x131f8e jbe -> 0) and S2 < S3 (cmpnltsd + blendvpd)   -- strict rising, same as askUp.
   bidDown (xmm10) = 1 iff NOT(S1 < S2) (0x131fb2 jb -> 0) and NOT(S3' > S2) (cmpnlesd + blendvpd) -- same form as askDown.
4. BINDING: ctor (vtable 0x1b4990): 'btsList' read at 0x12cf05 and the int vector moved into [0x190..0x1a0] at 0x12cf75 ->
   lags L_i = btsList.i. 'hls' read at 0x12cfc3; the bank objects are built afterwards ([0x1a8..0x1b8] end stored 0x12d33a,
   [0x1c0..0x1d0] end stored 0x12d4a5) -> bank hl = hls.i (per-element loop not traced; one object per hls entry).
Push path: every push goes through the inlined copy when the object's vtable push == 0x1329d0, else the virtual call with the
same (clk, x); 0x131fe0 is the exp branch of the inlined copy (w = 2^-age, as 0x1329d0).
SLOT 5 GATE TIME (fact): slot 5 reads rec+0x20 for its session tod gate (0x130fc3 movsd xmm1,[rsi+0x20]), as ZZPZ / ZZWJ.
