# ZZSO (cte::TermZZSO): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 2 0x12270 169 rows, slot 7 0x11050 92 rows, compact listing).
Status: **partial**. One term zzso (one output); ptdata = hstats ZZDS (daily).

## Ctor / start-of-day inputs
[0x198] = a ZZDS daily field (price scale, likely yesterday's close c), DWORD [0x10c] = a cfg int N.

## Slot 2 (per order record; session windows)
1. Gate: [0x198] > 0 and finite.
2. 0x1337e0(book) (best levels of the book [0xf8]) -> mid m; band = m +- N * [0x198] * K (K = 17bd40 ... constants: the band is
   N "ticks" scaled by the reference price; stored at [0x1a0] / [0x1a8]).
3. clk = trading clock; a sorted time grid [0x150..0x158] with cursor DWORD [0x148] advanced to the bin containing clk.
4. Order side BYTE rec+0x41 (1 / 0xff), order price rec+0x30, and a type code DWORD [0x108]-indexed table of 0x18-byte
   entries (codes 0x32 / 0x5a / 0x5f = 50 / 90 / 95: likely limit / cancel / market order types) select which field
   (entry +0x18 / +0x20 / +0x28) is the price; orders priced inside the band push 1.0 (K 17a9c8) into Ema@0x118
   (shared Ema, half-life = cfg hl), others push 0.
## Slot 7 (one output)
out = the Ema@0x118 mean decayed to now (as ZZAV): [0x130] scaled by the elapsed-time decay, divided by its weight
[0x120]; 0 before the open / when stale (ratio >= 20 half-lives).
Reading: EMA of the share of new orders arriving near the mid (within N reference-price-scaled ticks).

## Open
1. The order-type codes 50 / 90 / 95 and the entry fields (verify against the feed's order record layout).
2. Exact band formula (constants at 17bd..., 699e0) and the ZZDS field behind [0x198].

ZZDS field behind [0x198] (97 ctor 0x116f8a..0x117005, 2026-12-02): 'vr' (2-char key ending at 17aff2; value via 0x1362c0). Order-type codes still open.
