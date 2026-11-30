# ZZYG (cte::TermZZYG): engine spec decoded from the runtime (partial)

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

## Open
1. Slot 5 (1207 rows): what is pushed into H per snapshot (prices / VWAP points) and the base definition.
2. Output count and the hl list ([0x1c0] vector), plus the clip window constants.
