# ZZRB (cte::TermZZRB): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 3 0x10340, 453 rows: compact pages 1-2, ≈ rows 1-280). Slot 7 (92 rows)
not paged. Status: **partial**. One term zzrb (one output).

## Slot 3 (per trade; session windows; trading clock)
Per-order trade counter keyed by an order id taken from the trade (r12 = rec+0x30 or rec+0x28, the larger of the two order
numbers, i.e. the later-arriving / aggressive order):
- unordered_map [0x140] (bucket count [0x148], size [0x158]) of nodes {key, DWORD count, double first_clk, DWORD flag = -1}.
- New key: node {id, count = 1, clk, -1} inserted; a spin-locked (lock cmpxchg) shared registry [0x190] is updated too
  (the map is shared with other terms via an atomic tagged pointer).
- Existing key: count += 1; when count reaches N = DWORD [0x108] (cfg) and flag < 0, the order "qualifies":
  its age clk - first_clk is pushed into Ema@0x110 (shared Ema, half-life = cfg hl) and the flag is cleared.
- Housekeeping: a FIFO of (key) at [0x178..0x188]; entries older than a window K (17a… constant: clk - first_clk > K) are
  erased from the map (rows 0x10610-0x107df), keeping the map bounded.
Reading: EMA of how long it takes an aggressive order to accumulate N fills (fast multi-fill sweeps vs slow ones).

## Slot 7 (one output) — not paged
Expected: the Ema@0x110 mean decayed to now (as ZZAV / ZZSO).

## Open
1. Page slot 7 (92 rows) to confirm the output.
2. N, the eviction window K and which order id (rec+0x28 vs +0x30) is the key.
