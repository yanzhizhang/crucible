# ZZRB (cte::TermZZRB)

Engine: research/engine/cpp/families/zzrb.hpp. One term zzrb, one output: Ema of +-1 once per aggressive order that
reaches mlc fills (ZZWF is the same with cumulative qty against a ZZCR quantile).
cfg keys: zzrb.hl, zzrb.mlc -> DWORD [0x108]. Inputs: runtime-only.

## Source
Slot 3 0x110340, slot 7. Ema@0x110 (value [0x128], t0 [0x130], hl [0x118]).

## Slot 3 (per trade; session windows on the local tod of rec+0x18; clk = 0x132aa0(rec+0x20), the exchange stamp)
1. Key and sign: key = rec+0x30 (the bid order), s = +1.0 (K 17aa40, 0x1103d9). If rec+0x30 <= rec+0x28 (signed,
   jg): key = rec+0x28 (the ask order), s = -1.0 (K 17a9c8, 0x1103ec). So key = the larger (later-arriving,
   aggressive) order id.
   The afternoon-window test (0x11059a, K 17a9b0 = 54150) jumps back to 0x1103c7, above the sign set; no later
   instruction writes xmm1, so the pushed value is s.
2. Entry in the map [0x150..0x180]: node {next, key, DWORD count +0x08, double last_clk +0x10, DWORD flag +0x18}.
   New entries start with flag = -1 and are appended to the FIFO. A spin-locked (lock cmpxchg) shared registry [0x190]
   is updated too (the map is shared with other terms via an atomic tagged pointer).
3. count += 1, last_clk = clk (0x1105cd).
4. Eviction (0x1105eb..0x110627): walk the FIFO [0x178..0x180] from the front; while clk - node.last_clk >= 1.0
   (K 17aa40) erase the node; stop at the first younger node.
5. When count >= mlc and flag < 0: flag = 0 and Ema@0x110.push(clk, s) (0x110802..0x110814). One push per order.

## Slot 7 (one output)
Zero before the open. V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; unchanged when t <= t0).
out = V_now clipped to [-5, 5] (K 17bd68 = 5.0, K 17cee0 = -5.0). Same as ZZOE / ZZWF.

## Open
None.
