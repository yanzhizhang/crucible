# factors/flow -- order flow and aggressors

Families: ZZAV ZZKP ZZHO ZZQO (new orders), ZZOE ZZSO ZZWF ZZRB (large and sweeping orders), ZZKO ZZHT ZZTS ZZXC
(trades by aggressor), ZZSF ZZAA (cancels), ZZOP (order age at fill). Page template: ../README.md.

## The question

For a T+0 strategy that rotates around a held base, the useful short-horizon question is "who is pushing this stock
right now, and how hard": are buyers or sellers placing the orders, taking the liquidity, sweeping several levels,
pulling their quotes. Every family here answers one cut of that question as a SIGNED quantity, buy minus sell, and
turns it into something comparable across stocks and across the day by one of four devices:

- a bounded imbalance (B - S) / (B + S), sometimes after a cube root of each side (ZZKP);
- a decayed count of +-1 events (one per qualifying order), clipped (ZZOE ZZSO ZZWF ZZRB);
- a ratio to the same stock's same-time-of-day value on prior days, from a sampler table (ZZQO ZZXC ZZTS; samplers.md);
- a per-stock size threshold from prior days that decides which orders count at all (ZZOE ZZSO from ZZAC, ZZWF from ZZCR).

## Shared vocabulary (used by every section below)

- Trading clock: seconds since 09:30 with the lunch removed (0..14400). All half-lives are on it.
- Shared Ema: per push w = w d + 1, s = s d + x, d = 2^(-dt / hl). A family reads either the MEAN s / w (a level) or the
  decayed SUM s (an activity-weighted level that grows with event rate). Which one a family reads is part of its meaning.
- Side: buy / sell of the order or, for a trade, of the aggressor (the order that arrived later and crossed).
- Session gate: PM admits a record when its LOCAL receive time of day lies in 09:30 .. 11:32:30 or 13:00 .. 15:02:30.
- Parameters (hl, fxs, lsq, lq, lvlId, mlc, bts, ptdata) are named only; their values stay on host 97 (specs/PARAMS.md).

Artefacts common to the theme (each section refers back to these by letter):

- (A) Ema conventions: ln 2 as the literal 0.6931472, state dropped to 0 past 20 half-lives (PM_QUIRKS 4, 11). Copy for
  verification; in ours use exact ln 2 and keep the state (the weight already says how old it is).
- (B) Mixed clocks: the session gate runs on local receive time, but some families push their Ema at the trading clock
  of the EXCHANGE stamp (ZZOE ZZSO ZZWF ZZRB), others at the local receive time (ZZAV ZZKO ZZHO). PM_QUIRKS 13. Copy for
  verification; ours runs every gate and every Ema on one clock (exchange time), with an explicit rule for the auction.
- (C) Per-output accumulators: interval sums that reset at every SCORED row, so the value depends on how often rows are
  scored, and scoring itself skips some snapshots (PM_QUIRKS 9, 21). Copy for verification; ours accumulates over a
  fixed time window or a fixed time bin.
- (D) PM's book model: no price cage, best-own orders priced at arrival, queue-ahead drops and level purges on trades
  (PM_QUIRKS 14, 22, 24, 34; specs/BOOK.md). Copy for verification; ours uses a book driven by the exchange's own records
  and reduces only the order a trade names.
- (E) Sampler receive cut: PM's daily tables bin by XTP receive time + 22 ms (specs/RECV_CUT.md), and the factor seeks
  the table on the exchange second for ZZXC ZZQO ZZTS (PM_QUIRKS 31). Copy for verification; ours bins by exchange time
  and seeks on exchange time, so the table means the same thing on any feed.
- (F) Size-bound row: the 5-minute quantile row is read as the label AFTER the cursor (09:30-09:35 judged with the
  09:35-09:40 row; lunch label has no row so q = 0 from 11:30) (PM_QUIRKS 17). Copy for verification; ours reads the
  current bin's row.

Verification common to the theme: ours vs PM = the model-column grade (STATUS.md section 2: float32 exact on PM's
captured inputs, same rings, same seed, same tables). Second feed = run the same definition on the DataYes and the XTP
lakes for the same days, compare per stock-day (spearman, sign agreement, level ratio) and compare the IC of each column
against the next-interval return; exact cells are not expected across feeds. For the event-count families also check
that both feeds agree on the aggressor side of each trade.

## ZZAV -- order-notional imbalance at the turn of each minute

Purpose: who places orders (by notional) in the first seconds of each minute, buy minus sell, smoothed and weighted by
how often it happens. Not normalised by history; bounded per push.

PM's implementation (specs/ZZAV.md; terms zzav, zzav2; solved):
- Per new order with r = local receive time mod 60 s: if r > fxs, clear both side sums and push nothing.
- Else add price x qty to the side's sum, x = (S_buy - S_sell) / (S_buy + S_sell), NaN -> 0, clip [-3, 3].
- Push x into one shared Ema (hl) at the trading clock of the local receive time. Output = the Ema SUM decayed to now.

Our definition: inputs = new order notional, order side, our receive time (or exchange time, see B). Within the
first fxs seconds of each minute keep running buy / sell notional; on each order push their imbalance into a decayed
sum. No sampler.

PM artefacts:
- The window is cleared by the first order AFTER second fxs, not at second fxs: in a quiet minute the sums carry into
  the next minute. Copy for verification; ours resets on the clock.
- A market / best-own order (price <= 0) adds no notional but still pushes. Copy; in ours price it at its execution or
  rest price.
- The [-3, 3] clip is a no-op for a finite imbalance. Drop.
- (A), (B).

Verification: common. Open: the time the read-out decays to (row clock vs whole second, probe CRUCIBLE_DECAY_T).

## ZZKP -- decayed order-notional pressure, cube-root balanced

Purpose: buy vs sell new-order notional over a decaying window, with a cube root on each side so one huge order does
not saturate the ratio. Bounded in [-1, 1].

PM's implementation (specs/ZZKP.md; term zzkp; solved):
- Per new order push its own notional (price x qty) into the side's Ema (hl).
- Output = (A - B) / (A + B), A / B = cbrt of the buy / sell Ema SUM decayed to now; 0 when both are 0.

Our definition: inputs = new order notional and side, event time. Two decayed notional sums, cube-rooted, imbalance.
No sampler.

PM artefacts:
- Market / best-own orders carry price 0 in the record and so add nothing. Copy; ours values them at the price they
  rest or execute at.
- (A); the gate and Ema clock per (B).

Verification: common. Open: none in the spec.

## ZZHO -- depth-weighted order and cancel activity

Purpose: how much buy vs sell activity (new orders plus cancels) happens AT the touch rather than deep in the book.
Each record counts 1.0 at or through its own best, 0.1 less per better own-side level. Bounded imbalance.

PM's implementation (specs/ZZHO.md; terms zzho, zzho2; near-miss at the 13:00 afternoon open):
- New order or cancel: walk its own side from the best on the book BEFORE the record; k = levels strictly better than
  its price (at most nine); x = 1.0 - 0.1 k.
- Push x into a per-side new-order Ema or cancel Ema (hl) at the trading clock of the local receive time.
- Output = (S_buy - S_sell) / (S_buy + S_sell), S = decayed SUM of that side's order Ema plus cancel Ema; 0/0 -> 0.

Our definition: inputs = new orders and cancels with side and price, the book just before each record, event time.
Weight = linear in own-side depth rank, floored after nine levels. No sampler.

PM artefacts:
- A cancel that does not find its order (price <= 0), and an SZ priced market order's cancel, push the constant 0.9
  instead of being walked (PM_QUIRKS 29, 35). Copy for verification; ours skips such a cancel or walks it at the
  order's last known price.
- A third per-side Ema (trade count) is pushed and never read (PM_QUIRKS 15). Drop.
- Cancels and new orders share one side sum, so a cancel adds buy pressure on the side it removes. Keep as PM does
  while verifying; whether ours should sign cancels negative is a design choice to test by IC, not a fix.
- (A), (B), (D).

Verification: common; cancels are checked push for push against PM, new orders not yet.
Open: which book helper is which side (spec Open 1, 5); why "at most nine" levels; role of the unused 1.0 constant.

## ZZQO -- orders coming to rest, per interval

Purpose: the passive side of order flow: how many orders, how much qty and notional came to rest on the bid vs the ask
since the last row, and the qty difference against what is usual for this stock at this time of day.

PM's implementation (specs/ZZQO.md; term zzqo, outputs a..f; near-miss: one order on STAR stocks, zzqo.c on one day):
- Per new order, the remainder that comes to rest after the cross (own price, own side) is added to per-side interval
  sums (count, qty, notional) and to day counts.
- Outputs: a = count diff, b = count imbalance, c = day count diff, d = qty diff / table q, e = notional diff,
  f = notional imbalance. Interval sums reset after every output.
- Table q: ZZQO samplerS, both sides' rested qty per 5-minute bin, 22-day median (STATUS.md section 3: rule known,
  +-1 % per cell, parked).

Our definition: inputs = each new order's rested remainder (qty, price, side) from our book, event time. Sum per side
over a fixed window; d divides by our ZZQO sampler for the current bin (samplers.md).

PM artefacts:
- (C): the interval is "since the previous scored row", while the table is a 5-minute total, so d is a small fraction
  whose scale depends on row density. Copy; ours divides a fixed-window sum by the matching fraction of the bin total.
- Table bins are END-labelled and the 09:30 cell is the call period; there is no 13:00 cell. Copy for verification;
  ours labels by bin start and decides the auction explicitly.
- (D) changes which orders rest (zzqo.c off all day after one queue-ahead drop, PM_QUIRKS 34). (E).

Verification: common; the dump probe (CRUCIBLE_ZZQO_DUMP) checks the raw interval sum against PM's.
Open: slot 8 resets at 09:30 / 11:30 / 13:00 (not in the engine); b and f least exact, cause not found; slot 2's own
session test; the ctor binding of the table field.

## ZZOE -- large new orders that rest near the touch

Purpose: count of unusually large new orders, +1 buy / -1 sell, that rest within the first levels of their own side
(or do not rest at all because they crossed). "Large" is relative to the stock's own size distribution for the time
of day. Decayed, clipped.

PM's implementation (specs/ZZOE.md; term zzoe; solved .9999+):
- Per new order: q = the side's ZZAC quantile (column by lsq) for the 5-minute bin; require q > 0 and qty > q.
- c = own-side index of the level the order came to rest on (-1 if it rested nothing); require lvlId < 0 or c <= lvlId.
- Push +-1 into an Ema (hl) at the trading clock of the exchange stamp. Output = decayed SUM, clip [-5, 5].
- Table ZZAC samplerR: per stock, side and 5-minute bin, order-size quantiles (STATUS.md section 3: open).

Our definition: inputs = new order qty, side, the level it rests on in our book, event time; sampler = our order-size
quantiles per stock, side and time bin (ZZAC, samplers.md). Decayed signed count, clipped.

PM artefacts:
- (F) the row after the cursor. Copy for verification; ours reads the current bin.
- A best-own order rests at its side's best (c = 0) whatever its price field says; a market order rests nowhere and
  always passes the gate. Keep the meaning (both are aggressive intent); in ours derive c from the exchange's book.
- (A), (B), (D).

Verification: common; the table decision flips with a one-day table at .029 (STATUS.md section 3), so test ours with
our own ZZAC against PM's table on the same days. Open: the bid-side twin of the rest-level loop; term dispatch order
(book before slot 2) is inferred, not read.

## ZZSO -- large new orders priced near the mid

Purpose: as ZZOE, but the qualifying large order must be priced within a volatility-scaled band around the mid on its
passive side (a buy not far below the mid, a sell not far above): large orders that mean to trade soon.

PM's implementation (specs/ZZSO.md; term zzso; solved):
- Per new order: q from ZZAC (as ZZOE), require qty > q.
- Band: delta = lvlId x sqrt(vr / 240) / 10, vr = the stock's ZZDS 'vr' (30-minute sampler, first row, previous day);
  mid from the book with the order applied (one-sided book: that side's price; crossed or empty: NaN, no push).
- Buy requires price >= mid (1 - delta), sell requires price <= mid (1 + delta); lvlId < 0 skips the band.
- Push +-1 at the exchange-stamp trading clock; output = decayed SUM, clip [-5, 5].

Our definition: inputs = new order qty, side, price; our book mid; a per-stock volatility scale from prior days; event
time. Samplers: ZZAC size quantiles and a ZZDS-like volatility scale (samplers.md).

PM artefacts:
- (F), (A), (B), (D).
- vr is read once from the first time row of a 30-minute table, so the band width is constant all day. Keep a
  per-day scale; whether vr is the right one is open (ZZDS vr is parked, PM-side spikes not reproducible).
- A one-sided book makes the mid one side's price. Copy; ours treats a one-sided book explicitly (no band, no push).

Verification: common, plus the vr input checked against our ZZDS build. Open: the table key and grid date source; the
slot 7 clip read from output, not the listing; whether the 15:00 label is in the grid; what vr measures.

## ZZWF -- taker orders that sweep a large cumulative size

Purpose: +1 / -1 once per aggressive order whose cumulative filled qty reaches a large per-stock size, i.e. a taker
that consumed several resting orders. Decayed, clipped.

PM's implementation (specs/ZZWF.md; term zzwf; solved):
- Per trade, key = the taker's order (larger order id); cum += trade qty (int-truncated).
- From the order's second trade on, once cum >= the side's ZZCR threshold (column by lq): push +-1 once per order at
  the exchange-stamp trading clock. Entries idle >= 5 s are evicted.
- Output = decayed SUM, clip [-5, 5]. Table ZZCR samplerR: per-stock cumulative-fill quantiles, buy / sell groups.

Our definition: inputs = trade qty, the aggressor's order id and side, event time. Sampler = our per-stock taker
cumulative-fill quantiles (ZZCR, samplers.md; PM's rule open).

PM artefacts:
- No test on the first trade: a large taker filled by one trade never counts (PM_QUIRKS 19; switch zzwf_first_trade).
  Copy for verification; test it in ours as a variant and keep whichever has the better IC.
- mlc is read and never used (PM_QUIRKS 16). Drop.
- The 5 s idle eviction bounds what one order is. Keep as a parameter.
- Taker = the larger order id. Keep in meaning; on a feed with an aggressor flag use the flag and check they agree.
- (A), (B).

Verification: common. Open: which ZZCR group is the buy threshold (column order says ps, PM's output says ab).

## ZZRB -- taker orders that hit many resting orders

Purpose: +1 / -1 once per aggressive order that has produced at least mlc fills: a count of multi-level sweeps,
independent of size. Decayed, clipped.

PM's implementation (specs/ZZRB.md; term zzrb; solved):
- Per trade: key = the larger order id (the aggressor), sign +1 if it is the bid order, else -1; count += 1.
- When count reaches mlc, push the sign once per order (exchange-stamp trading clock). Entries idle >= 1 s are evicted.
- Output = decayed SUM, clip [-5, 5].

Our definition: inputs = trades with the aggressor's order id and side, event time. Count fills per aggressor within a
short idle window; signed decayed count of those passing the threshold. No sampler.

PM artefacts:
- The map is shared with other terms through a spin-locked registry: implementation detail. Drop.
- Taker by order id; (A), (B). As ZZWF.

Verification: common. Open: none in the spec.

## ZZKO -- trade-notional imbalance at the turn of each minute

Purpose: the trade twin of ZZAV: who takes liquidity (by notional) in the first seconds of each minute.

PM's implementation (specs/ZZKO.md; term zzko; solved):
- Per trade with r = local receive time mod 60 s: if r > fxs clear the sums and return.
- Else add price x qty to the aggressor side's sum; x = (S1 - S0) / (S1 + S0), NaN -> 0, clip [-3, 3]; push into an
  Ema (hl) at the local trading clock, also for trades with no side code.
- Output = decayed SUM.

Our definition: inputs = trade notional, aggressor side, event time; as ZZAV. No sampler.

PM artefacts: as ZZAV (clear on the first late record, no-op clip); trades with no side push the running x again,
which adds weight without new information: copy for verification, drop in ours. (A), (B).

Verification: common. Open: none in the spec.

## ZZHT -- trade-notional imbalance over the last N snapshots

Purpose: buy vs sell aggressor notional over a window measured in snapshot intervals, bounded in [-1, 1].

PM's implementation (specs/ZZHT.md; term zzht; solved):
- Per trade: add notional to the aggressor side's accumulator; per snapshot push both into rings of length bts and
  reset.
- Output = (SA - SB) / (SA + SB) over the ring; 0 until the ring is full or when |SA + SB| <= 1e-5.

Our definition: inputs = trade notional, aggressor side, event time. Sum over a fixed TIME window rather than N
snapshots (snapshot cadence differs by exchange and vendor). No sampler.

PM artefacts:
- The window is N snapshot intervals; its length in seconds depends on the feed's snapshot cadence. Copy for
  verification; ours uses time.
- The ring admits snapshots by exchange stamp while the other hooks gate on local time, so the 13:00 ring holds a
  different set of morning snapshots (PM_QUIRKS 32); the first entry of the day holds all trades before the first
  snapshot. Copy; ours gates on one clock and starts empty.
- Sums of squares maintained, unused. Drop.

Verification: common. Open: none in the spec.

## ZZTS -- buy-initiated trade notional against its usual level

Purpose: how much aggressive BUYING happened since the last row, relative to the stock's usual buy-initiated amount
at this time of day.

PM's implementation (specs/ZZTS.md; term zzts; solved):
- Per trade in session: add notional to the buy or sell accumulator by aggressor side (all trades to a total).
- Output = (BUY - q) / q, q = ZZTS samplerS 'q' at this time (0 when q is 0 / NaN); accumulators reset at every output.
- Table q: per 5-minute bar, buy-aggressor trade amount, 22-day median (STATUS.md section 3: close, exact .95).

Our definition: inputs = trade notional, aggressor side, event time; sampler = our ZZTS buy-aggressor amount per bin
(samplers.md). Ours compares a fixed-window buy amount with the same window's share of the bin median.

PM artefacts:
- (C) the interval is "since the previous output" (PM_QUIRKS 9) while q is a 5-minute total, so the output sits near
  -1 and moves with row density. Copy for verification; fix in ours.
- Only the buy side enters the normal output; the sell accumulator is used in dump mode only.
- (E).

Verification: common; dump mode gives the raw sums for a direct check.
Open: slot 8 not read. Output settled (3d4df47): (BUY - q) / q, BUY = buy notional since the previous output; PARAMS.md
fixed.

## ZZXC -- per-interval trade counts, qty and amount by aggressor

Purpose: aggressor balance since the last row in counts, qty and amount, with qty and amount scaled by the stock's
usual traded volume / amount at this time of day.

PM's implementation (specs/ZZXC.md; term zzxc, model columns a..d; near-miss on SH bar-end rows):
- Per trade (no time gate: auction trades count): per-side interval and day sums of count, qty and amount.
- a = count diff, b = qty diff / q, c = amount imbalance, d = amount diff / (n x n); interval sums reset per output.
- Table q, n: ZZXC samplerS, continuous-session trade volume / amount per 5-minute bar, 22-day median (close, .97).

Our definition: inputs = trade qty, price, aggressor side, event time; sampler = our ZZXC volume / amount per bin.

PM artefacts:
- (C) and (E) as ZZTS.
- d divides by n squared, which is not scale-free. Copy for verification; in ours divide by n once (test by IC).
- No session gate on trades: the 09:25 auction match enters the first interval. Copy; ours handles the auction apart.
- SH rows: the snapshot stamped X already holds L3 records up to ~180 ms later. Copy for verification; ours aligns
  trades to the snapshot by exchange time.

Verification: common. Open: n divided twice vs n x n (probe CRUCIBLE_ZZXC=dseq); e / f forms (not model columns);
the listing's mapping of quotients to b / c / d; ctor binding of q / n; the unused third accumulator.

## ZZSF -- how far from the market cancelled orders were

Purpose: whether the orders being pulled sat close to the market (pulled liquidity at the touch) or far away. Per side,
the relative distance of each cancelled live order from the opposite best, averaged with decay.

PM's implementation (specs/ZZSF.md; term zzsf, model columns c, d; solved):
- Per cancel that hit a live order, at price p: sell -> x = max(0, (p - best bid) / best bid) into c; buy ->
  x = max(0, (best ask - p) / best ask) into d. Ema (hl) at the trading clock.
- Outputs c, d = Ema MEANS (s / w, not decayed to now).

Our definition: inputs = cancels of live orders (side, price), our book's best bid / ask, event time. Decayed mean
relative distance per side. No sampler.

PM artefacts:
- The mean is not decayed to the output time: after a quiet spell the value is the last level, not a fading one.
  Keep (a mean is a level), but note it in ours.
- (A), (D) (zzsf.c, zzsf.d move with PM_QUIRKS 24 / 34).

Verification: common. Open: which best each helper returns and where the floor sits (fixed from PM's output); what
feeds the other four Emas (outputs a, b and 4, 5; not model columns, not built).

## ZZAA -- all-day cancel age and count, buy minus sell

Purpose: over the whole day so far, are buy or sell orders being cancelled more, and after how long a rest.

PM's implementation (specs/ZZAA.md; term zzaa, model columns a, b; near-miss: all-day counts off by 1-3 from one event):
- Per cancel of an order in the book: age = cancel time - order time (exchange); per side day sums of age and count.
- a = age sum buy - sell, b = count buy - sell; 0 before the open.

Our definition: inputs = cancels with side, the cancelled order's placement time, exchange time. Day sums per side.
No sampler. In ours scale by the day's activity (raw day sums grow with the stock's order rate and time of day).

PM artefacts:
- Raw, unnormalised day sums. Copy for verification; normalise in ours.
- A cancel whose order is not in the book adds nothing; (D) decides which orders are there (PM_QUIRKS 24, 34).

Verification: common. Open: the engine's reading (all-day copy, "other" side = buy) is marked guessed in the code;
what is added to the fourth pair of sums.

## ZZOP -- age of the order at fill

Purpose: how long the orders that trade had been resting: young fills point to fresh quoting at the touch, old fills to
a queue being eaten. Per side and overall, smoothed, with the last fill's deviation and a buy / sell imbalance.

PM's implementation (specs/ZZOP.md; terms zzop, zzop2; model zzop.a, zzop2.b, zzop.i, zzop.j; solved):
- Three shared Emas (all / buy / sell, hl), each seeded at t = 0 with a prior from ZZSQ samplerS (ab / a / b;
  per-fill mean of 3 days, STATUS.md section 3: parked, ratio .977-.979).
- Per trade: x = trade exchange time - the order's placement time (order read before the fill is applied).
- Outputs: a, b, c = means; d, e, f = last x minus mean, over the mean; g = (b - a) / (a + b); h, i, j = the priors.

Our definition: inputs = trades, the named order's placement time, exchange time; sampler = our order-age-at-fill
prior per stock (ZZSQ, samplers.md). Emas of age, seeded with the prior.

PM artefacts:
- The prior counts as one observation of weight 1. Keep as a design choice; its weight is a parameter in ours.
- A trade whose order is not found makes no update; (D) decides which orders are found (zzop.a, PM_QUIRKS 24 / 34).
- (A); the Ema clock is the local receive time's trading clock while x is in exchange seconds (B).

Verification: common, plus our ZZSQ build against PM's table.
Open: zzop2's own table is not read (the engine seeds it from zzop's). Settled (3d4df47): rec+0x28 is the ASK order
(BOOK.md), so a buy-initiated fill takes the RESTING ask order's age and a sell-initiated fill the resting bid's; the
aggressor's age is far off. ZZOP measures how long liquidity rested before it was taken.
