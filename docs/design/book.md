# Our order book (the first component to build)

Evidence: factors/book.md "What our own book must provide", docs/specs/BOOK.md (PM's book, misc::ob),
docs/specs/PM_QUIRKS.md (14, 22, 24, 26, 28, 33, 34), docs/specs/SAMPLERS.md "Book replay", tickaudit
book/CrossCheck.cpp (exchange rules verified on real data, 99.96-100 % of 10-level and full-book snapshot fields).

## Purpose

One per-order (L3) book per stock, driven only by the exchange's own order / trade / cancel records, that every
book-based factor (about 130 of the 209 model inputs: order flow, book shape, resting-order population) and every
book-based sampler reads. It is the foundation: a rule difference here moves dozens of factors at once, so it is built
and verified on its own before any factor is.

## PM's implementation (what we do not copy)

PM keeps its own model of the exchange (BOOK.md), not the exchange's book:
- market orders taken in full on arrival, fall-backs parked at sentinel prices 1e6 / 1e-6 (PM_QUIRKS 14);
- a trade purges every better level (22) and drops the orders queued ahead of a named best-own order (24, 34);
- touch prices matched with a 1e-5 float tolerance; per-family handling of a one-sided book (28);
- SH and SZ cut at different end-of-day times (26); some day statistics in 32 bits (33).
These make several factors drift for the rest of a day (zzuc, zzow2, zzro2, zzqo). For verification against PM we
switch them on as compatibility flags; our own book does not have them.

## Our definition

Data model (per stock):
- Order: id (exchange order number, per channel), side, price in integer ticks, original qty, remaining qty, arrival
  time on our engine clock, exchange stamp (kept for verification), position in its level's FIFO queue, state
  (resting, parked by the price cage, pending market order, done).
- Level: price (ticks), total qty, live order count, FIFO queue. Levels are walkable from the best outward by
  occupied-level rank ("level k" = the k-th occupied price).
- Book: two sides, best bid / ask, an explicit one-sided / empty-side state, and day-to-date counters in 64 bits.

Event rules (one handler per record, applied in the exchange's sequence order per channel):

| record | SH | SZ |
|---|---|---|
| new limit order | rests at its price, after the cage check | rests at its price, after the cage check |
| own-best order (SZ type U) | -- | rests at its own side's best price on arrival; the record's Price field is not trusted (tickaudit 300006 example) |
| market order | no book price until its first fill | no book price until its first fill |
| trade | reduces the two orders it names, nothing else; a named order we did not hold enters the book first | the same |
| cancel | removes the named order's remaining qty (SH: a delete record) | removes it (SZ: a trade record with cancel type) |
| price cage | continuous session: buy > max(ref x 102 %, ref + 10 ticks), sell < min(ref x 98 %, ref - 10 ticks) is parked, not in the book; it enters when the reference moves, queued by entry time, not by order number. Orders received 09:25-09:30 are checked at 09:30 | the same |
| call auctions | orders accumulate; the uncrossed book after the auction trades is the opening book | the same |

Event streams the factors subscribe to: new order (side, size, the part that came to rest: SH = the add record's
qty, SZ = order qty less its own aggressor fills), cancel (side, qty, the order's age), trade (qty, price, aggressor
side, both order ids, the resting order's age).

Views (read-only, no allocation on read): top-N levels, best bid / ask / mid, full-depth sums per side (qty,
notional, order count), per-level size histograms, walks over the orders of the first N levels.

Clock: every event carries our engine's receive time; the book never reads a vendor's local stamp. Arrival time and
ages are on that clock (trading-clock ages for factors that want them are a view, not stored).

## PM artefacts

| artefact | ours | reason |
|---|---|---|
| sentinel prices for market orders | drop | a market order has no price until it trades |
| purge of better levels, queue-ahead drop | drop | the exchange does not do it; it corrupts the rest of the day |
| float price compare with tolerance | drop (integer ticks) | exact level membership |
| per-family one-sided handling | drop (one explicit state) | factors decide from a defined state |
| different SH / SZ end-of-day cut | drop | both markets to the same exchange time |
| 32-bit day statistics | drop | overflow on large names |
| price cage effect | keep (exchange rule) | parked orders are not liquidity; no ZZAL / ZZHL value on HS300 changed with it, so its effect is small |

## Verification

1. Against the exchange: rebuild the 10-level snapshot and full-book totals from the book at each snapshot's sequence
   point and compare with the vendor's snapshot (tickaudit CrossCheck already reaches 99.96-100 % on DataYes and XTP).
2. Feed independence: the same day from the XTP and DataYes lakes gives the same book at every sequence point, except
   where a feed has gaps (counted, not hidden).
3. Against PM, compatibility flags on: the SCS book families (ZZAL / ZZWA / ZZHL) cell for cell. Known residual: about
   7-10 % of SZ rows concentrated in a few names (000988, 300122, 301165 on 1207) where whole orders differ; open.

## Build choice (to decide)

Two existing code bases implement most of this: tickaudit's book (CrossCheck.cpp, the verified exchange rules, batch
replay) and chrono's core/book lv3_book (sht-demo, live, optional via book.lv3.enabled). The research engine and the
live strategy should share one implementation. Options: port tickaudit's verified rules into one library that both the
research engine and chrono link, or extend chrono's lv3_book with those rules. Open: which one, decided by the user.

## Open

- The SZ residual names above: replay them through tickaudit's crosscheck to find which records our replay handles
  differently.
- Whether to keep a trading-clock age per order or compute it in views.
