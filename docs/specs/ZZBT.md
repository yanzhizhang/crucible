# ZZBT (cte::TermZZBT): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xd25a0 109 rows, slot 7 0xd36d0 rows 1-60 of 184, compact). Slot 3
(trade, 475 rows) not paged. Status: **partial**. Terms zzbt, zzbt2; the model uses zzbt.a, zzbt.b, zzbt2.a, zzbt2.h.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x178])
[0xf8] = mid of the best levels (one side when the other is invalid; ask < 1e-10 = missing); kept when invalid.

## Slot 7 (outputs)
Zero before the open. P = [0xf8] (mid), X = [0x100] (a slot-3 trade quantity, e.g. last trade price / VWAP).
Calls helper 0x134b50(this+0x110, P, X, dir) twice, with dir = +1 and dir = -1 (esi = 1 / 0xffffffff), then 0x134b50-style
queries with code 0x52 ('R') → several results packed into out[0..3] (two 16-byte stores at [rax] / [rax+0x10]).
0x134b50 is a member of the trade-side structure built in slot 3 (this+0x110): it answers "what is at distance / in
direction dir from P" in the trade history (e.g. volume traded above / below the mid, or the nearest traded price levels).

## Helper 0x134b50(obj, P, X, dir) (rows 1-120 read)
obj = a list of decayed entries (built in slot 3 from trades; entry value at +0x10, decay record at list+0x50 with
+0x08 hl, +0x18 weighted sum, +0x20 last time). Uses the same std::function callbacks as ZZJX's density
(0x13b0e0 / 0x13b0d0 / 0x13b100 / 0x13c3e0) as weight and side predicate:
1. Total weight W = Σ w(entry); count n_sel of entries on the dir side of P (above for dir = +1, below for dir = -1).
2. Walk entries again accumulating w until the running weight reaches X · W → q = value of that entry (a weighted
   quantile on the dir side).
3. Returns (n_sel / n with the sign flipped for dir = -1, and the decayed level value[+0x18] / weight, cut off when
   age / hl >= 20 (K 17af98)).
So slot 7's two calls give, for above and below the mid, the share of trades / volume on that side and a weighted
quantile price — a trade-side pressure / location measure.

## Open
1. Slot 3 (475 rows: how trades fill the list and decay records) and the callbacks' exact weight (qty vs notional).
2. Slot 7 rows 61-184 and the output letter mapping (a, b, h are model columns; zzbt2.h suggests >= 8 outputs).
