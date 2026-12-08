# BOOK (misc::ob, PM's per-order order book)

Status: matched. The engine's default book (research/engine/cpp/hob.hpp) is this rule. On 1202 / 1203 / 1204, exact
>= .999 rises from 53 / 49 / 55 to 93 / 105 / 101 of the 209 model columns, compared with an exchange-faithful book. The
book columns reach 1.0000 / .9997 exact SH / SZ (zzal.a, zzlk, zzor.a, zzhi.b, zzmo).
Source: libCtePolicyBTE.so (stripped). Class N4misc2ob9OrderbookE, typeinfo 0x1b69a8, vtable 0x1b4e10 (15 slots).
- slot 3 0x898e0: order entry
- slot 4 0x88020: cancel entry
- slot 5 0x871d0: trade entry (once per trade record: +0x28 ask no, +0x30 bid no, +0x38 price, +0x40 qty)
- order handler 0x887a0
- reduce 0x87310
- trade body 0x15ab70 (once per order number of a trade record)

Entry points as a runtime probe counts them (one SZ stock, one day; counts equal the stream's exactly):
- 0x887a0 is entered once per ORDER record.
- 0x88020 is entered once per CANCEL record, and never for a trade; 0x871d0 once per TRADE record (000988 on 1203:
  111,237 and 348,805 hits = the ring's cancel and trade records).
- 0x15ab70 is entered TWICE per TRADE record (the bid number, the offer number), right behind the aggressor's order
  record on SZ; it is not the order-time cross.
- 0x87310 (reduce) is entered for every cancel and for the trades that are not absorbed by H2.
- The order-time cross is in line in 0x887a0 and passes through none of these: no probe on them shows which resting
  orders an arriving order consumed.
Checked against a probe on the in-line cross itself (the two take sites in 0x887a0: full take = level total -= node
qty and unlink; partial take = node qty and level total -= x): the engine's order-time crosses equal PM's for all
306,008 aggressors of the day (609,677 takes), and every reduce call (220,694) has the same order number, quantity
before and quantity taken.

## The purge on a trade record
When a trade record's reduction empties a level at price P and the level is erased, every BETTER level of that side
(asks below P, bids above P) is erased with it. The orders in those levels stay in the hash but are in no level: no
cross reaches them, and later records for them change nothing in the book. An order-time cross and a cancel record do
not do this (with cancels purging, 97,410 aggressors of the day differ).
It fires when the model's own cross and the exchange disagree about WHICH resting order traded: the model consumes the
best level, the trade record then names an order one level further away, that level empties, and the better level --
still holding orders the model had not consumed -- is dropped. 002384 1204: once in the day, one level, two orders, 200
shares that the exchange filled 20 ms later. Not separable so far from "on every trade-record reduction, the level
emptied or not" (the two give the same book on the days seen).
The best-level cache (map+0x38) is never stale: at the start of every cross it is the map's first level.

## Layout
- book+0x10: sell order hash, order no -> node. book+0x48: buy order hash.
- book+0x80: H3, debt (order no -> qty). Used only on the out-of-order path.
- book+0xb8: H2, pre-matched qty (order no -> qty).
- book+0xf0: event object (each level change emits an event, call 0x16e380).
- book+0xf8: ask map. book+0x100: bid map. Both are rb-trees keyed by price (node+0x20), with the level at node+0x28.
  - map+0x28: size. map+0x38 / +0x40: best-level cache.
- Level object (0x38 bytes): +0 price, +0x08 qty, +0x10 / +0x18 queue head / tail, +0x20 DWORD order count,
  +0x24 side byte, +0x28 tree link.
- Order node:
  - +0x00 order no
  - +0x08 remaining
  - +0x10 price
  - +0x18 rec+0x20 (exchange stamp)
  - +0x20 rec+0x18 (local receive time)
  - +0x30 / +0x38 queue links

## Records
- Order: +0x18 local time, +0x20 exchange stamp (double epoch s), +0x28 order no, +0x30 price, +0x38 qty,
  +0x40 type (1 market, 2 best own, other limit), +0x41 side (1 buy, 0xff sell), +0x50 seq.
- Trade / cancel: +0x20 exchange stamp, +0x28 order no, +0x30 a second order no, +0x40 / +0x48 qty,
  +0x50 side byte (0xff = sell -> sell hash), DWORD +0x60 seq.
- A seq below the high-water mark sets the out-of-order flag (st+6) for that record only.

## Order (slot 3 -> 0x887a0)
1. Gate: flag = (int) rec+0x20 mod 86400 > 5399, i.e. the exchange time of day is >= 09:30:00. The flag is stored to
   book+0x12 and st+0 per record. With the flag clear (call auction, 09:25-09:30), the order skips step 4 and rests.
   No other phase test exists: lunch, 14:57 and the closing call are not gated.
2. Out-of-order record: the qty is first netted against H3[no]. If fully netted, the order never enters the book.
3. Price by type:
   - limit: rec+0x30
   - market (1): buy at the double at 0x176488 (bytes 00 00 00 00 80 84 2e 41), sell at the double at 0x176490
     (bytes 8d ed b5 a0 f7 c6 b0 3e)
   - best own (2): the own side's cached best-level price. An empty own side falls back to the market price.
4. Cross: a buy crosses when price >= best ask; a sell crosses when price <= best bid. There is no cage. The order walks
   the opposite best level in queue order, then the next level, while qty remains:
   - full fill of a resting order: H2[resting] += rq, H2[incoming] += rq, level count -1, unlink, erase from its hash
   - partial fill: both H2 += the incoming remainder, and the resting order and the level qty are reduced
   - when a level's count reaches 0, the level is erased from the map
5. Rest: the remainder goes into its own side's map. The level is found by lower_bound on price, or inserted. Then
   count += 1, level qty += remaining, the node goes to the queue tail, and hash[no] = node.

## Trade (slot 5 0x871d0 -> 0x15ab70) and cancel (slot 4 0x88020)
- The side byte picks the hash. Order no <= 0 is ignored (cancel).
- If H2[no] exists, it is drained first. If qty < H2, then H2 -= qty and the book is untouched. Otherwise H2 is erased
  and the rest carries on.
- Order not found:
  - trade: if H2 exists, drain it; else with the out-of-order flag, H3[no] += qty; else the error counter
    [[book+8]+4] += 1 and the record is dropped
  - cancel: the same, through its own deferred path
- Order found: call 0x87310 (book, is_buy, node, qty).
  - The level is found by the node's price. With no level, nothing changes.
  - r = min(node remaining, level qty, qty). Level qty -= r. Node remaining -= r.
  - If the node remaining is <= 0, then count -= 1, the node is unlinked and erased from its hash, and the level is
    erased when its count reaches 0.
  - A level is removed by order count, never by qty. A level with qty 0 stays while it holds a node.
- Cancel only: when 0 < rec+0x30 < order no and flag st+3 is set, the reduce is skipped.

## Checked against PM's probes on the capture's own rings (2026-12-08)
PM's takes (0x88c07 full, 0x88d87 partial, credited to the last order entry on the same thread: PM runs stocks on several
threads) joined with the engine's, per (aggressor number, resting number, quantity), over the whole day:
- 000975 on 1204: 38,700 aggressors, 72,328 takes, identical.
- 002028 on 1204: 2 aggressors differ (first 14:08:19); 300750: 4 (first 09:53:38); 000988: 46 on 1204 (first
  09:30:16), 1 on 1203 (09:45:32.520).
- A market order (type 1, price 0) is taken in full on arrival, level after level in queue order, and rests nothing; a
  remainder never reaches the rest sites. Counterparty-best (take one level, rest there) is the exchange's rule, not PM's.
  Probe-checked on two market sells of 000988 (18,300 over two bid levels; 5,300 over two): PM's takes equal the engine's.
- SH: no order crosses at arrival during the session, in PM or in the engine. The gate passes (141,404 of 146,086 order
  entries of 601166 reach the cross start) but the cached opposite level never crosses the order's price; every order
  rests. The engine's SH rows that name the order as its own counterparty are the order record netting against its own
  earlier trades, not a cross.
- End of day: PM handles no SH record after about 14:57:00 local and no SZ record after about 15:00:00 local (one SZ
  record at 15:00:00.020 is still handled). The SH closing batch (exchange 14:57:00-14:57:01) reaches the ring at local
  15:00:07 and PM never sees it; the engine applies it. This cannot reach a scored row (they end 14:56:57); it changes
  the day-end state. The exact cutoff and what sets it are not read.
- Refuted for the mean rested size (AOS): counting a market or best-own order in full, never, or as a zero when fully
  taken -- each takes zzuc from .997 to .63-.79. The base (only what comes to rest, its remainder) stands.

## A trade record drops the orders queued ahead of the one it names
When a trade record (slot 5) reduces a resting node X, every node queued ahead of X in X's level is erased with its
quantity; no record names them. Read from single-stock replays of 000988 (order, cross, take, trade-entry, reduce and rest
probes):
- 1203 09:45:32.5: X = 7572740, a best-own sell that PM priced at its side's best, 80.42; the exchange fills it at 80.39.
  The trade's reduce is the only call that touches 80.42 between two cross starts, yet the level goes from 6,619 / 8
  orders to 500 / 1: the six nodes ahead of X are gone, the one behind it stays.
- 1204 09:46:44.3: X = 7926017, a best-own sell at book 79.78, filled at 79.72; ask 79.78 goes from 5,800 / 6 to 3,100 / 1.
Both cases have a book price that differs from the trade price. On every trade (engine default) or only on such a price
mismatch (CRUCIBLE_BOOK_AHEAD=px) grades the same on 1203 and 1204: with an ordinary resting order the named node is at
the head. With the rule 000988 equals PM take for take all day on both days (1203: 184,770 aggressors, 347,372 takes;
1204: 151,488 / 272,245; 0 differ) and exact >= .999 goes 192 -> 195 and 181 -> 185.
No order number of 000988 appears on two order records on either day: a re-used number waking an old queue entry is
ruled out there.

A probe note: pmtrace's single-step probes miss a hit when another thread passes the site at that moment, so a replay
of several stocks under-counts PM's takes. Per-take joins are reliable only from single-stock replays; the 46 differing
aggressors once listed for 000988 on 1204 were that artifact (7 real ones, all from the case above), and the counts above
for 002028 and 300750 are to be redone single-stock.

## Open
1. Whether the stream decoder hands the book one trade record per exchange trade or one per order number. The engine
   applies each trade to both numbers; the H2 drain makes both readings equal on the graded days.
2. Not modelled in the engine:
   - the cancel skip gate (rec+0x30, st+3)
   - the min(.., level qty, ..) clamp
   - the out-of-order H3 deferral (in the SZ stream the engine reads no trade or cancel precedes its order, so it would
     never fire there; applied to SH without the per-record flag it is wrong)
   - the 1e-6 sell market price (stored as one 0.0001 tick)
3. Leftovers in the book columns, 1204 exact SH / SZ:
   - zzow2 .959 / .936, worst in 14:30-15:00 at .925 / .901
   - zzbo.a .997 / .972
   - zzaa.a .998 / .987, worst SZ bin at the open
   - zzxt .998 / .999, worst at the open
   The three gate forms (exchange tod >= 09:30, continuous trading only, local tod >= 09:30) give identical grades on
   1204.
4. The order of ZZAA's slot 4 relative to the book's cancel handling (does a cancel that empties the order still count?).
