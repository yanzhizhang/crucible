# ZZWJ (cte::TermZZWJ): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (dossier; slot 5 0x128790 filtered 1-80; slot 7 0x129450 filtered + unfiltered
57-136). Status: **partial**. One term; own slots 5 (snapshot, 357 rows) and 7 (outputs, 545 rows).

## Slot 5 (snapshot)
Inside the session windows, copies ~10 per-side snapshot level arrays (rec+0x48 .. : prices / volumes of each level, both
sides) into member ring buffers [0x138], [0x150], [0x168], [0x180] (vectors of pointers to per-snapshot level arrays) at
ring index DWORD [0x198]; ring length = DWORD [0x110] (cfg window in snapshots); [0xf8] = per-slot counts, [0x118] = base.

## Slot 7 (outputs; partial)
For each slot i of the ring (stepping (idx + k) mod N, N = [0x110]), and each level j of the snapshot, it compares the
current level arrays with the ones N snapshots back:
- price-level matching: if p_now(j) == p_then(j) the volume change is v_now - v_then; if the level moved, the full
  volume enters on one side (comisd chains at rows 89-136);
- sums of volume changes are accumulated per side (xmm0 = side 1, xmm4 = side 2), then combined with max (row 287) and
  multiplied (rows 229 / 241) into the outputs stored at [r12+0x28..] and [rdi].
Reading: an order-flow-imbalance (OFI) family over the full snapshot depth with a lookback of N snapshots.

## Slot 7 detail (rows 137-410, arithmetic view)
Per ring slot pair (now vs N snapshots back) and per level j = 0..4 (5 price levels, +0x0..+0x20 in the level arrays), the
standard Cont-style OFI case split:
- bid side: p_now > p_then → +v_now; p_now == p_then → v_now - v_then; p_now < p_then → -v_then  (sum xmm4)
- ask side: mirrored (p_now < p_then → +v_now; equal → v_now - v_then; higher → -v_then)          (sum xmm0)
The pair (bidOFI, askOFI) and their squares are accumulated into running sums at [r12+0x28] (sum, sum of squares, as a
16-byte pair), i.e. a rolling mean / variance of the per-step OFI over the window; a per-step normalised value
(OFI - mean) / max(sd, eps) is stored into a vector [rdx + r14·8] (rows 296-314), NaN / DBL_MAX masked to 0.
A temporary sorted copy (operator new / delete 0x1b1e0 / 0x1b200, maxsd) is used for a max / quantile scale.

Rows 411-545 hold only the remaining case-split branches (levels 1-4 for the "price moved" cases) and the clock gate
(time-of-day bounds 17a9a8 / 17a9b0 = 5 s margin); no further arithmetic. The outputs are the stored vector itself:
out[k] = normalised OFI written at [rdx + r14·8] with r14 = the output index (one per configured lookback / ring offset).

## Open
1. Confirm rdx = the output vector ([this+0x40]) and the mapping of r14 to cfg lookbacks; window N (DWORD [0x110]).
2. cfg key behind DWORD [0x110] (window) and which snapshot fields are copied (price vs volume arrays per side).

## Ctor (97 listing 2026-12-03, ctor 0x12d76f, vtable 0x1b4be8)
cfg: the PM cfg entry for zzwj has ONLY name / type (no parameters; no zzwj.* key in runtime_consts.tsv).
The lookback list is an int vector at [0x118..0x120], filled from a UNIVERSE-keyed default (the ctor's only strings are
"wrong univ name: {}" (0x179a8e) and the "{}.{}.{}" key format) -- i.e. a static per-universe table like the hs300 /
zz500 index map, not cfg. Window N = DWORD [0x110] = max(lookbacks) + 1 (loop at 0x12ded0..0x12df05: running max of the
vector, then +1). Outputs: one per lookback in vector order (r14 = output index).
OPEN: the HS300 lookback values (static initializer data). Cheap empirical route: fit the lag k per output from PM's
captured zzwj.* against the engine's OFI at candidate lags.

## Formula-first block (97 listing 2026-12-03, slot 7 rows 228-326)
Model columns: zzwj.a, .b, .c, .d = out[0..3] (out vector [this+0x40], index r14 = position in the lookback list).
Per output k, a rolling-window object r12 (DWORD +0x00 capacity, +0x08 / +0x10 value vector, DWORD +0x20 cursor, DWORD
+0x24 count, +0x28 / +0x30 = (sum, sum of squares) pair):
  v = the step OFI for lookback L_k (Cont case split over 5 levels, both sides, now vs L_k snapshots back -- see above);
  ring: old = buf[cur]; buf[cur] = v; (sum, sumsq) += (v, v^2) - (old, old^2) (packed subpd / addpd; old = 0 while filling);
  count = min(count + 1, cap); cur = (cur + 1) mod cap (idiv).
  M = max over a temporary copy of the ring buffer (maxsd loop, initial value r15 -- likely 0.0, so M >= 0).
  out[k] = (x0 - x4) / M  with x0 / x4 the two values saved before the copy (READ AS: v and the window mean sum / count --
  verify), NaN or |out| > DBL_MAX -> r15 (0).
cfg: none (name / type only). INPUTS: runtime-only snapshots (5 levels) + the HS300 lookback list L (universe default,
OPEN) and the window capacity per output (OPEN: = L_k or a fixed cap).
OPEN (not chased): x0 / x4 identity, r15 init, capacity, lookback values (empirical k-scan vs capture).
SIGN NOTE (rows 180-228, 2026-12-03): the step OFI v is in xmm4 (rows 180-228 = 5-level equality / volume-difference case split;
0x1297d0 xmm1 = xmm4 feeds the (v, v^2) ring update), and the stored out = (xmm0 - xmm4) / M, so v is the SUBTRACTED term:
out = (X - v) / M with X computed between the ring update and the copy (most likely the ring mean sum / count) -- i.e.
(mean - v) / M, opposite to the first reading. Ring capacity = DWORD [r12] (set in the ctor per output; = lookback or a
fixed cap: OPEN). M = maxsd over the raw ring values (no abs), initial value r15 (OPEN: 0.0 or -DBL_MAX).
CTOR detail (0x12d75c.., 2026-12-03): lookbacks = int vector at [0xf8..0x108] (zero-initialised at 0x12d7bc, filled through a
virtual cfg / default getter (call r15 at 0x12d8b3, key built by 0x161de0) -- values not traced). For each lookback the ctor
calls 0x133a70(obj, esi = 0x3c = 60) and appends a 0x38-byte rolling-window object to [0x118..0x128]: RING CAPACITY = 60
(fixed, not the lookback). Outputs are registered by name with 0xf16d0 and suffix chars 'a', 'b', ... (BYTE [rsp+0x4f] = 0x61,
0x62, ...) -> zzwj.a..d in lookback order. 0x1354c0 is a duplicate-name check (throws when found) on a sampler registry, not a
lookup. Lookback VALUES: k-scan vs the capture (ring cap 60, N = max + 1).
LOOKBACKS READ FROM THE BINARY (97, 2026-12-03; values in the private tsv only): zzwj's cfg entry is empty; the ctor loads 4 x int32
from rodata 0x17e720 (movdqa at 0x12d827 -> 0x144da0, the default list of the cfg getter) -> private keys zzwj.lb.0 .. zzwj.lb.3
(outputs a..d in that order). Only literal-block load in the ctor besides the 2.0 constants.

## Slot 7 instruction-level facts (97, 2026-12-03, rows 60-290) -- supersedes the "(mean - v) / M" reading
r15 = K 174a08 = 0.0 (0x12950f): M's start value AND the NaN / DBL_MAX replacement.
Per output k (r14 index; L_k = DWORD [0xf8][k] = zzwj.lb.k; window object r12 = [0x118] + 0x38 k):
  N = DWORD [0x110] (ring size = max(L) + 1), c = DWORD [0x198];
  now  = (c + N - 1) mod N   (0x12954e..0x129555: latest snapshot)
  then = (now - L_k + N) mod N (0x129555..0x12955e)   -> compares NOW vs L_k snapshots back (not consecutive snapshots).
  Two 5-level Cont case-split sums (0x1295b0..0x129702; equality ucomisd, ordering comisd, p_now vs p_then, v_now - v_then):
    xmm4 over member matrices [0x138] / [0x150], xmm0 over [0x168] / [0x180]  (which is bid / ask: slot-5 copy order, UNREAD here).
  v = |xmm4| + |xmm0| (0x1297dd / 0x1297e5 andpd abs, 0x1297ed addsd); NaN / > DBL_MAX -> skip (0x129c48).
  Ring (cap 60): buf[cur] = v; (sum, sumsq) += (v, v^2) - (old, old^2); count / cursor update (idiv cap). sum / sumsq are NOT read
  on the output path.
  M = max(r15 = 0.0, max over a copy of the ring) (maxsd loop 0x129900..).
  out[k] = (xmm0 - xmm4) / M  ([rsp+0x10] = xmm4, [rsp+8] = xmm0 saved at 0x12989e / 0x1298a4 and reloaded after the copy),
  NaN / |.| > DBL_MAX -> 0.0.

## Slot 5 + side pairing -- facts (97, 2026-12-03: slot 5 0x128790..0x128cbd, slot 7 0x129576..0x129719)
SLOT 5: time = rec+0x20; tod < 34199.99999 -> return, then the 41550 / afternoon tests (0x1287e6..0x128a1e): ring write IS gated
by the session tod windows on rec+0x20. c = DWORD [0x198] read at 0x128806; row c written; [0x198] = (c + 1) mod DWORD [0x110]
at 0x128cb7 (end). So slot 7's now = (c + N - 1) mod N = the latest written snapshot.
COPY (level object L = [rec+0x48], 10 levels, zero-filled beyond the record's level count DWORD [L]):
  [0x138] row <- L+0x08 array,  [0x168] row <- L+0x38 array,  [0x180] row <- L+0x20 array,  [0x150] row <- L+0x50 array.
SLOT 7 PAIRING (one instruction at a time): xmm4 = case-split sum over PRICES [0x138] with QUANTITIES [0x168] (0x129628..0x1296fe,
equal-price branch 0x1295b4..0x1295ce); xmm0 = over PRICES [0x150] with QUANTITIES [0x180] (0x1295d2..0x129607).
=> xmm4 side = (price L+0x08, qty L+0x38); xmm0 side = (price L+0x50, qty L+0x20). out = (xmm0 - xmm4) / M.
Bid / ask naming follows the L layout (the same rec+0x48 arrays ZZPZ / ZZYG copy as +0x08 / +0x38 / +0x20 / +0x50).

## CORRECTION + case-split directions (97, 2026-12-03; slot 7 0x129548..0x129bc5, every branch read)
LOOP: ecx runs from then = (now - L_k + N) mod N .. then + L_k; each iteration compares the consecutive pair (ecx mod N, (ecx+1) mod N)
(0x129614..0x129631: two idiv by N). So v = SUM over the last L_k consecutive snapshot steps of the step case splits -- NOT a single
now-vs-(L_k back) comparison (earlier text wrong).
Per step (old = earlier row, new = later row), over levels j = 0..4:
 xmm4 (compares [0x138] = L+0x08, adds [0x168] = L+0x38) -- ASK convention:
   P_old[0] == P_new[0]: + (Q_new[0] - Q_old[0])
   P_old[0] >  P_new[0]: + Q_new[j] for new levels with P_new[j] < P_old[0]; at P_new[j] == P_old[0]: + (Q_new[j] - Q_old[0])
   P_new[0] >  P_old[0]: - Q_old[j] for old levels with P_old[j] < P_new[0]; at P_old[j] == P_new[0]: + (Q_new[0] - Q_old[j])
 xmm0 (compares [0x150] = L+0x50, adds [0x180] = L+0x20) -- BID convention:
   X_old[0] == X_new[0]: + (Y_new[0] - Y_old[0])
   X_new[0] >  X_old[0]: + Y_new[j] for new levels with X_new[j] > X_old[0]; at X_new[j] == X_old[0]: + (Y_new[j] - Y_old[0])
   X_old[0] >  X_new[0]: - Y_old[j] for old levels with X_old[j] > X_new[0]; at X_old[j] == X_new[0]: + (Y_new[0] - Y_old[j])
 (equality = ucomisd ZF without PF; ordering = comisd ja / jbe.)
LAYOUT NOTE: ordering tests only make sense on prices, so these reads say L+0x50 is compared like a BID PRICE and L+0x20 is added like
a BID QTY (and L+0x08 / L+0x38 = ask px / ask qty). If another spec reads L+0x20 = bid px / L+0x50 = bid qty, one of the two is wrong:
re-check that read before coding a "PM quirk".
EARLY ROWS (slot 7 head 0x129440..0x12950f, facts): the output vector [this+0x40..0x48] is memset to 0 first; then the session tod
windows are tested on slot 7's time argument (K 17a998 / 17a9a0 ...); outside them -> return 0x129c60 with all outputs 0, no ring push,
no M update. Inside -> the per-lookback loop (ring push happens only there).
