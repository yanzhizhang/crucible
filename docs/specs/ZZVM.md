# ZZVM (cte::TermZZVM): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 3 0x121a70 87 rows, slot 7 0x121bf0 51 rows). Status: **spec**.
Terms zzvm, zzvm2 (one output each). STATUS.md lists zzvm as a real gap (SH .62-.72 / SZ .91-.97); this spec is the
reference to check the engine against.

## Slot 3 (per trade; session windows; pre-open only if BYTE [0x141])
(A, Q) = ([0xf8], [0x100]) += (rec+0x38 · rec+0x40, rec+0x40)  — cumulative amount (price · qty) and qty since the open
(note: price rec+0x38 times qty rec+0x40, added as one 16-byte pair).
If Q > 0: V = A / Q (running VWAP); Ema@0x108.push(clk, V) (shared Ema, half-life = cfg hl), pushed on EVERY trade with the
trade's trading-clock time.

## Slot 7 (one output)
Zero before the open or when Q <= 0. V = [0xf8] / [0x100]; E = [0x120] / [0x118] (Ema mean).
out = V / E (when the Ema weight [0x118] != 0); with a zero weight the code divides by 0 (falls to V / 0.0 → ±inf; in
practice the weight is non-zero once a trade has been seen).
Reading: running VWAP relative to its own time-EMA — a VWAP momentum ratio around 1.

## Engine check (why it may differ today)
Push time = the trade's clock (rec+0x18 through 132aa0 / 1bcc0): if the engine uses exchange time instead of PM's
receive time, the EMA weights differ (same effect as zztx's receive-latency finding). Pre-open trades are excluded unless
the cfg flag is set.
