# ZZRB (cte::TermZZRB)

Status: spec complete. One term zzrb (one output). cfg keys: zzrb.hl, zzrb.mlc. Inputs: runtime-only.

Source: slot 3 0x110340, slot 7.

## Slot 3 (per trade; session windows on t = rec+0x18; clk = 0x132aa0(rec+0x20))
1. Key and sign: key = rec+0x30, s = +1.0 (K 17aa40, 0x1103d9). If rec+0x30 <= rec+0x28 (signed, jg): key = rec+0x28,
   s = -1.0 (K 17a9c8, 0x1103ec). So key = the larger (later-arriving, aggressive) order id.
   The afternoon-window test (0x11059a, K 17a9b0 = 54150) jumps back to 0x1103c7, above the sign set; no later
   instruction writes xmm1, so the pushed value is s.
2. Entry in the map [0x150..0x180]: node {next, key, DWORD count +0x08, double last_clk +0x10, DWORD flag +0x18}.
   New entries start with flag = -1. A spin-locked (lock cmpxchg) shared registry [0x190] is updated too (the map is
   shared with other terms via an atomic tagged pointer).
3. On every trade of that order: count += 1, last_clk = clk (0x1105cd).
4. When count >= mlc (DWORD [0x108]) and flag < 0: flag = 0 and Ema@0x110.push(clk, s) (0x110802..0x110814). So
   one push per aggressive order.
5. Eviction (0x1105eb..0x110627): walk the FIFO [0x178..0x180] from the front; while clk - node.last_clk >= 1.0
   (K 17aa40) erase the node; stop at the first younger node. Entries idle >= 1.0 s of trading clock are dropped.

## Slot 7 (one output)
Zero before the open and outside the 5-s session guard bands. V = Ema value [0x128], t0 = [0x130], hl = [0x118]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; unchanged when t <= t0).
out = min(V_now, 5.0) (K 17bd68) when V_now > K 17cee0 = -5.0: clip to [-5, 5]. Same as ZZOE / ZZWF.
Reading: zzrb = EMA of +-1 per aggressive order reaching mlc fills (ZZWF is the same with cum qty vs a ZZCR
quantile).

## Open
None.
