# ZZRB (cte::TermZZRB): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 3 0x10340, 453 rows: compact pages 1-2, ~ rows 1-280). Slot 7 (92 rows)
not paged. Status: **partial**. One term zzrb (one output).

## Slot 3 (per trade; session windows; trading clock)
Per-order trade counter keyed by an order id taken from the trade (r12 = rec+0x30 or rec+0x28, the larger of the two order
numbers, i.e. the later-arriving / aggressive order):
- unordered_map [0x140] (bucket count [0x148], size [0x158]) of nodes {key, DWORD count, double first_clk, DWORD flag = -1}.
- New key: node {id, count = 1, clk, -1} inserted; a spin-locked (lock cmpxchg) shared registry [0x190] is updated too
  (the map is shared with other terms via an atomic tagged pointer).
- Existing key: count += 1; when count reaches N = DWORD [0x108] (cfg) and flag < 0, the order "qualifies":
  its age clk - first_clk is pushed into Ema@0x110 (shared Ema, half-life = cfg hl) and the flag is cleared.
- Housekeeping: a FIFO of (key) at [0x178..0x188]; entries older than a window K (17a... constant: clk - first_clk > K) are
  erased from the map (rows 0x10610-0x107df), keeping the map bounded.
Reading: EMA of how long it takes an aggressive order to accumulate N fills (fast multi-fill sweeps vs slow ones).

## Slot 7 (one output; decoded)
Zero before the open (or outside the 5-s session guard bands). V = Ema value [0x128], last time t0 = [0x130],
hl = [0x118]: V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; unchanged when t <= t0).
out = min(V_now, 5.0) when V_now > K 17cee0, else V_now (a cap at 5.0, K 17bd68).

## Open
1. N, the eviction window K and which order id (rec+0x28 vs +0x30) is the key.

K 17cee0 = -5.0 (97 rodata, 2026-12-02): out = min(V_now, 5.0) when V_now > -5.0, i.e. effectively clip to [-5, 5].

## 97 listing 2026-12-03 (slot 3 0x110340) -- closes N / K / key; one point open
cfg keys: zzrb.hl, zzrb.mlc. N = DWORD [0x108] = mlc (the fill count that qualifies an order).
Key: r12 = rec+0x30, rax = rec+0x28; xmm1 = +1.0 (K 17aa40); if rec+0x30 > rec+0x28 the key is rec+0x30, else the key is
rec+0x28 and xmm1 = -1.0 (K 17a9c8): key = the LARGER (later-arriving, aggressive) order id, sign = +1 when it is the
+0x30 order, -1 when it is the +0x28 order.
Node {next, key, DWORD count +0x08, double last_clk +0x10, DWORD flag +0x18 (-1 = not yet pushed)}: on every trade of
that order count += 1 and last_clk = clk (0x1105cd); when count >= N (cmp [0x108]) and flag < 0: flag = 0 and
Ema@0x110.push(clk, x) (0x110802..0x110814).
Eviction (0x1105eb..0x110627): walk the FIFO [0x178..0x180] from the front; while clk - node.last_clk >= 1.0 (K 17aa40)
erase the node from the map; stop at the first younger node. So K = 1.0 s of trading clock since the order's LAST fill.
OPEN: the pushed x. The listing loads xmm1 = +-1 at key selection, but the afternoon tod check (0x11059a: xmm1 =
K 17a9b0 = 54150) reuses xmm1 before the push with no reload, so either x = the +-1 side (morning) or a
compiler artifact; the old "age clk - first_clk" reading is NOT supported by these rows. Resolve empirically: PM's
captured zzrb (clipped to [-5, 5]) vs EMA of +-1 sides vs other candidates.

## Pushed value closed + formula-first block (97 listing 2026-12-03, slot 3 rows 36-52 / 144-168 / 302-305)
The 54150 load (0x11059a) is the afternoon-window test; that branch jumps back to 0x1103c7, ABOVE the sign set
(0x1103d9 xmm1 = +1.0; 0x1103ec xmm1 = -1.0), and no later instruction writes xmm1 -> the pushed value is +-1.
OUTPUT (slot 7): as ZZOE / ZZWF -- Ema@0x110 value decayed to now, 0 beyond 20 half-lives, clipped to [-5, 5].
STATE (slot 3, per trade, session windows on t = rec+0x18; clk = 0x132aa0(rec+0x20)):
  key = rec+0x30, s = +1; if rec+0x30 <= rec+0x28 (signed, jg) key = rec+0x28, s = -1.
  entry (map [0x150..0x180]): count DWORD +0x08 += 1, last clk +0x10 = clk; if count >= mlc (DWORD [0x108]) and the
  flag DWORD +0x18 is negative (new entries start at -1): flag = 0, Ema@0x110.push(clk, s) -- once per aggressive order.
  Eviction: entries idle >= 1.0 s (see above).
So zzrb = EMA of +-1 per aggressive order reaching mlc fills (ZZWF is the same with cum qty vs a ZZCR quantile).
cfg: zzrb.hl, zzrb.mlc. INPUTS: runtime-only.
