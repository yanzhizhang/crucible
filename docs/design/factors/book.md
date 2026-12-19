# Factors: book shape, depth and resting-order population

Evidence: docs/specs/<FAM>.md per family, docs/specs/BOOK.md (PM's book), docs/specs/LEVELS.md (snapshot level sides),
docs/specs/PM_QUIRKS.md, docs/specs/PARAMS.md (key names; values stay on 97), docs/specs/INPUTS.md (tables),
docs/STATUS.md sections 0b, 1 and 3 (themes, match state, over-days rules), ../samplers.md (the profile tables).
Page template: ../README.md. "Match" below = STATUS.md section 1 grade of the model columns (7 days, 1201-1209).

Conventions on this page:
- imb(X) = (X_bid - X_ask) / (X_bid + X_ask), 0 when both are 0. A family that uses the opposite sign says so.
- "trading clock" = PM's lunch-free clock (09:30 = 0, 11:30-13:00 removed); every Ema half-life is on it.
- "shared Ema" = PM's one Ema object (PARAMS.md conventions): mean = s / w unless the family outputs the decayed sum s.
- "our clock" = the one engine clock of ../samplers.md (our host's receive clock); every gate, age and table seek in our
  version uses it. PM mixes local receive and exchange stamps (PM_QUIRKS 13, 23, 31, 32, 36); we never do.

## Theme 1: book shape and depth

Question for a T+0 strategy: where does the passive liquidity sit, which side is heavier near the touch and deeper in the
book, and is the queue at the touch building or draining? Over seconds to minutes this asymmetry leads price (the thin
side gives way first), and its size against the stock's own normal level says whether the current depth is unusual.
These families read three kinds of input:
- the top 10 price levels (price, qty) at each snapshot, kept in rings of the last N snapshots: ZZEF ZZEU ZZWJ ZZYG ZZPZ
  ZZCB (touch only);
- the full-depth level view of PM's own L3 book (price, qty, order count per occupied level): ZZHK ZZRI ZZRO ZZOW ZZAL
  ZZWA ZZBO;
- the per-order view of that book (each resting order with its remaining qty and arrival time): ZZMO ZZLF.
Two families normalise by history (ZZAL, ZZWA, plus ZZLF's size quantiles); the rest are self-normalised imbalances.

## Theme 2: resting-order population

Question: who is in the queue. The same depth can be a few large patient orders (institutional, slow to move) or many
small young ones (fast, likely to cancel). Size and age distributions of the resting orders per side, compared with
today's flow of new orders or with yesterday's same-time profile, separate the two. For T+0 this reads whether the
liquidity next to us is sticky (worth leaning on) or ephemeral, and which side holds the patient money.
All ten read the per-order book: per order its remaining size and arrival time; plus, for ZZOR ZZXT ZZYJ, the stream of
new-order sizes, and for ZZUC the stream of quantities that came to rest. Seven of ten compare with a prior-day table.

## What our own book must provide

PM's book is its own model of the exchange (BOOK.md), not the exchange's book. Ours is driven by the exchange's own
records (the rules tickaudit and the SCS book replay use, SAMPLERS.md "Book replay"):
- Per order: id, side, price, original qty, remaining qty, arrival time on our clock (and the exchange stamp, kept for
  verification), FIFO position in its level. Prices as integer ticks, so level membership is an exact compare (PM
  matches touch prices with a 1e-5 tolerance and skips market-order levels by exact float compare).
- Per level: price, total qty, live order count, the order queue; levels walkable from the best outward by occupied-level
  rank (PM's "level k" is the k-th occupied price, not k ticks).
- SZ own-best order: rests at its own side's best price at arrival, whatever its price field says.
- Market order: no book price until its first fill; a fill that names an order we hold puts it in the book. PM instead
  takes market orders in full at arrival and parks fall-backs at the sentinel prices 1e6 / 1e-6 (PM_QUIRKS 14).
- A trade reduces only the orders it names. PM also purges better levels (PM_QUIRKS 22) and drops orders queued ahead of
  a named best-own order (PM_QUIRKS 24, 34); these make zzuc, zzow2, zzro2, zzqo etc. wrong for the rest of a day.
- Price cage: no ZZAL / ZZHL value changes with it on HS300 (SAMPLERS.md); whether ours parks caged orders is open.
- Event streams: new order (side, size, whether and how much of it came to rest: SH = the add record's qty, SZ = order
  qty less its own aggressor fills, SAMPLERS.md ZZQO), cancel (side, qty), trade (qty, price, aggressor side, both order
  ids).
- Views: top-10 levels at each sample, best bid / ask / mid, full-depth sums per side (qty, notional, count), per-level
  size histograms, order walks within the first N levels. Day-to-date statistics in 64-bit (PM_QUIRKS 33).
- An explicit one-sided state (a side empty, e.g. a price-limit lock). PM leaves it to each family (PM_QUIRKS 1, 28).
- End of day: both markets to the same exchange time (PM cuts SH and SZ differently, PM_QUIRKS 26).

---

### ZZEF -- order-flow imbalance while the touch stands still

**Purpose.** While neither best price moves, the change of queued qty on a few chosen levels tells which side is being
added to or drained. Each snapshot gives a number in [-1, 1] (bid gain minus ask gain over total change); an Ema decayed
to output time smooths it. No history normalisation.

**PM's implementation** ([ZZEF.md](../../specs/ZZEF.md); match: solved). Terms zzef, zzef2; keys hl, lvlIdxList.
- Per snapshot: mid of the best levels; compute only if the previous mid is > 0 and moved < 1e-5.
- Over the configured level indices: dB = sum (bid qty now - bid qty before), dA likewise (a missing level counts 0).
- If |dB| + |dA| > 1e-5: push (dB - dA) / (|dB| + |dA|) into the shared Ema at the trading clock.
- Output: the Ema SUM decayed to now (not the mean), 0 past 20 half-lives.

**Our definition.** Inputs: top-level qty per side at two consecutive book samples; best bid and best ask. When both
best prices are unchanged, x = imb(change in bid qty, change in ask qty) over the chosen levels, smoothed on the trading
clock. Sampler: none.

**PM artefacts.**
- "Touch unchanged" tested on the mid, not on both bests (a symmetric narrowing passes): copy for verification; ours
  tests both prices.
- One-sided quote (PM_QUIRKS 28): the remaining side acts as the mid, every snapshot pushes +-1 at a lock. Drop: no push
  while a side is empty.
- Output is a decayed sum, so it grows with snapshot frequency: copy for verification; ours open (mean, or a fixed
  sample grid).
- Levels compared by index, not by price: keep (the touch is fixed, deeper shifts are part of the flow).

**Verification.** Reproduction column vs PM's captured inputs (solved). Second feed: snapshot cadence differs, so compare
the sum form and the mean form; the mean should transfer, the sum should rescale.

**Open.** PM's mid for a one-sided quote is not read (no effect on pushes). Sum vs mean for ours.

### ZZEU -- selected-level depth imbalance over the last N snapshots

**Purpose.** Depth over chosen levels, accumulated over a short snapshot window, each side in units of its own current
best-level size; output is an ask-minus-bid imbalance. Says whether the book behind the touch is heavier on one side than
the touch itself suggests.

**PM's implementation** ([ZZEU.md](../../specs/ZZEU.md); match: near-miss at 13:00, then fixed by PM_QUIRKS 32's gate).
Terms zzeu, zzeu2; keys bts (ring length N, PM key unread), lvlIdxList.
- Per snapshot: A = sum of one side's qty over the listed levels, B = the other side's; both into rings of N.
- Output: a = ring sum A / current best qty of that side, b likewise; out = (a - b) / (a + b), 0 if a best qty is 0.
- Ring admits snapshots by the exchange stamp; the family's other hooks gate on local time (PM_QUIRKS 32).

**Our definition.** Inputs: qty at the chosen levels per side, and best-level qty, over the last N book samples on our
clock. Sampler: none.

**PM artefacts.**
- Two clocks in one family (PM_QUIRKS 32): copy for verification; drop in ours.
- The ring runs across lunch: the 13:00 ring holds late-morning snapshots. Keep for verification; ours open (reset at
  13:00, or a time window).
- Ring length in snapshots: feed-dependent; ours open (a time window).

**Verification.** Reproduction vs PM (zzeu / zzeu2 at 0 missed cells on 7 days with the exchange-stamp ring gate).
Second feed: compare with a time-window ring.

**Open.** ZZEU.md names rec+0x50 the ASK qty and rec+0x38 the BID qty; LEVELS.md has +0x38 ASK and +0x50 BID. The sign
of the output (ask minus bid or bid minus ask) must be re-read before ours is defined.

### ZZHK -- distance of the largest bid wall from the best ask

**Purpose.** The model column zzhk.d = log(price of the bid level holding the most qty / best ask): how far below the
market the biggest resting bid sits (0 = wall at the touch, more negative = deeper support). Other outputs are depth
imbalances over an adaptive level count; not model columns.

**PM's implementation** ([ZZHK.md](../../specs/ZZHK.md); match: solved). One term; keys hl, lvlId.
- Output time: walk every level of both sides; best prices skip sentinel levels (price 1e-6 or qty 0).
- Level counts clipped by lvlId; with hl > 0 an Ema of the counts, rounded, sets n per side; a = imb over n levels.
- d: argmax of bid level qty over all walked levels, first max wins (nearest the touch); log(that price / best ask).

**Our definition.** Inputs: full-depth bid levels (price, total qty), best ask. d as above. Sampler: none.

**PM artefacts.**
- One-sided book: d keeps its previous value (PM_QUIRKS 28). Drop; ours defines it (NaN or neutral, open).
- Sentinel-price skip: drop (our book has no sentinel levels).
- Rounded Ema of level counts (only in a, not a model column): copy for verification.
- Argmax over the whole book: a far stale bid can win. Keep for now; a bounded window is a candidate.

**Verification.** zzhk.d vs PM (solved). Second feed: d depends only on the level ladder, so it should transfer
directly; check the argmax level agrees between feeds on the same stock-time.

**Open.** X in out[2]; the exact forms of b, c, e, f (count or notional). Not needed for the model column.

### ZZRI -- weighted mean depth level per side

**Purpose.** How deep each side's liquidity centre sits: the weighted mean level rank (1 = best), weights log1p(qty)
(zzri) or order count (zzri2); its price gap to the other side's best (a, b); and f = (B - A) / (A + B), positive when the
bid mass sits deeper than the ask mass. Model: zzri.f, zzri2.a, zzri2.f.

**PM's implementation** ([ZZRI.md](../../specs/ZZRI.md); match: solved). Terms zzri, zzri2; keys type, dir.
- Output time only (stateless), full book; touch = first level not at a sentinel price.
- A = floor(sum w_i i / sum w_i) on the ask side, B on the bid side (i = occupied-level rank).
- a = (ask price at level A - best bid) / best bid, b = (bid price at level B - best ask) / best ask.
- Crossed, one-sided or A, B <= 0: a = b = 0. Outputs (a, b, A, B, 0, f).

**Our definition.** Inputs: all occupied levels per side (price, qty, order count), best bid / ask. Sampler: none.

**PM artefacts.**
- floor of the mean rank: copy for verification; ours open (keep the fraction and interpolate the price).
- Rank of occupied levels, not tick distance: keep (that is what "level" means in every book family here).
- Sentinel skip: drop.

**Verification.** Three columns vs PM (solved). Second feed: identical ladders give identical values; differences
isolate book disagreements, so this is a good book-vs-book probe.

**Open.** None in the spec.

### ZZRO -- depth micro-price against the mid

**Purpose.** A micro-price D over the first lvlId levels (each side's size-weighted price, weighted by the opposite
side's size) against the best mid, and both against their Emas; plus the Ema and the day-to-date sd of D's log changes.
a = log(D / mid) > 0 when the bid side is the heavier.

**PM's implementation** ([ZZRO.md](../../specs/ZZRO.md); match: solved; zzro2.c off all day after a PM_QUIRKS 34 event).
Terms zzro, zzro2; keys hl, lvlId.
- Per snapshot: P = mid of the snapshot's best levels into Ema; D from the L3 level view into Ema; r = log(D / D_prev)
  into Ema and into a population variance since the open.
- Output: a = log(D / P), b = log(D / Ema P), c = log(Ema D / P), d = log(Ema D / Ema P), e = Ema r, f = signed sqrt var.

**Our definition.** Inputs: first N occupied levels per side (price, qty), best bid / ask, both from our one book.
Sampler: none.

**PM artefacts.**
- Mid from the vendor snapshot, D from PM's own book: two sources at one instant. Drop: both from our book.
- One-sided book: nothing pushed, the six columns freeze at the last two-sided row (PM_QUIRKS 28). Drop; ours outputs a
  defined value (open which).
- Variance since the open, not an Ema: keep (a day-to-date volatility is a sensible input).

**Verification.** Vs PM (solved). Second feed: e and f depend on the snapshot cadence (one r per snapshot); compare
per-unit-time versions.

**Open.** LEVELS.md reads the level field [+0] as price and [+8] as qty, so the spec text's f0 / f1 would weight by
price; the engine weights by qty and grades solved. The docs disagree; ours uses qty weights.

### ZZOW -- rank-discounted depth imbalance

**Purpose.** Bid-vs-ask depth with each occupied level weighted by 1 / rank: zzow on log1p(qty), zzow2 on order counts;
Ema-smoothed imbalance. A near-touch-weighted reading of the whole book.

**PM's implementation** ([ZZOW.md](../../specs/ZZOW.md); match: solved; zzow2 hit by PM_QUIRKS 34). Terms zzow, zzow2;
keys hl, dir, ls (unused), name.
- Per snapshot: S = sum_i w_i / i over all levels of a side; x = imb(S); push into the shared Ema.
- One empty side gives x = +-1; both empty gives NaN, pushed. Output: Ema mean.

**Our definition.** Inputs: all occupied levels per side (qty, count), sampled at our book samples. Sampler: none.

**PM artefacts.**
- Both sides empty -> NaN into the Ema: drop (no push).
- One empty side -> +-1: keep for verification; ours open (it is a lock, not depth information).
- Key ls: unused; drop.

**Verification.** Vs PM (solved). Second feed: Ema mean, so cadence matters little; compare directly.

**Open.** The pre-open / empty-book branch that pushes 0 is not read (not in the engine).

### ZZWJ -- multi-level step order-flow imbalance, scaled by its recent maximum

**Purpose.** Order-flow imbalance over the top 5 levels per snapshot step (adds and depletions at and through the
touch, by the touch-move cases), summed over the last L_k steps for four lookbacks, divided by the largest recent total
flow. Positive = bid side building or ask side draining. Model: zzwj.a..d.

**PM's implementation** ([ZZWJ.md](../../specs/ZZWJ.md); match: near-miss at 13:00 and on a few STAR / high-price
stocks). One term; lookbacks from rodata (private zzwj.lb.0..3, names only).
- Ring of N = max(L) + 1 snapshots; admission on the exchange stamp, morning bound inclusive at 11:32:30 (PM_QUIRKS 36).
- Output (local-time gate): per k, bid and ask step OFI summed over the last L_k consecutive pairs; v = |ask| + |bid|
  pushed into a 60-entry ring per output; M = max(0, ring max); out = (bid - ask) / M.

**Our definition.** Inputs: top-5 levels (price, qty) at consecutive book samples. Same step-OFI cases. Normaliser: the
maximum total flow over a recent window. Sampler: none.

**PM artefacts.**
- Normaliser window = the last 60 OUTPUT calls, so it depends on the scoring rule (PM_QUIRKS 21): copy for
  verification; ours a fixed time window.
- Two clocks (ring on exchange stamp, output on local): drop.
- Ring across lunch, with the extra 11:32:30 heartbeat (PM_QUIRKS 36): copy for verification; drop.

**Verification.** Vs PM; the 13:00 and STAR residuals are the checks. Second feed: lookbacks in snapshots change meaning
with cadence; compare with time lookbacks.

**Open.** The STAR / high-price residual (shared with ZZPZ) is not explained.

### ZZYG -- trend of the queue at the current touch price

**Purpose.** For the price that is the best now, the qty resting at it in each of the last L snapshots (newest first,
until a snapshot lacks the price); the series split in thirds gives an "up" and a "down" indicator per side; x1 and x2
are the side imbalances of those indicators, decayed per half-life. Says whether touch queues are building or eroding.

**PM's implementation** ([ZZYG.md](../../specs/ZZYG.md); match: near-miss at 13:00, fixed by PM_QUIRKS 36's bound).
Terms zzyg, zzyg2; list keys hls, btsList. Model: zzyg.0.a, zzyg.1.a, zzyg2.0.b.
- Ring of 50 snapshots, exchange-stamp gate. Per entry i and side: walk k = 0..L_i, match the touch price within 1e-5.
- m = n / 3; up = S2 > S1 and S3u > S2 (S3u starts one element early); down = not(S1 < S2) and not(S3 > S2); n <= 2: 0.
- x1 = (askUp - bidUp) / (askUp + bidUp), x2 = (bidDown - askDown) / (...); 0 / 0 -> 0, still pushed.
- Output: each bank's decayed SUM to now.

**Our definition.** Inputs: qty at the current best price in each of the last L book samples, per side (exact tick
match). A monotone-trend test on the three thirds. Sampler: none.

**PM artefacts.**
- S3u starting one element early (for m = 1, up reduces to S1 < S2): copy for verification; drop.
- down uses non-strict tests, so a flat queue counts as down: copy; drop (flat = neither).
- Decayed sum output, one push per snapshot: cadence-dependent; ours open (mean, or a time grid).
- Price match with a tolerance: drop (integer ticks).

**Verification.** Vs PM per column. Second feed: as ZZWJ, lags in snapshots.

**Open.** Since V is newest first, "up" (S1 < S2 < S3) means the queue was larger further back, i.e. it shrank; the
naming vs meaning is to be confirmed. PARAMS.md writes x1 = (bidUp - askUp), ZZYG.md and LEVELS.md (askUp - bidUp); the
spec is the one graded. The ctor's hls loop and the walk's start index are not re-read (ZZYG.md open 1-3).

### ZZPZ -- touch-queue growth over two lags

**Purpose.** Take the best price L snapshots ago, follow the qty resting at it forward to now: r = last / first. a / c
= imb(r_bid, r_ask) per lag; b / d = bid minus ask of decayed counts of "the queue at least doubled". Growth of the
standing queue is a proxy for support / resistance forming. Model: zzpz.a..d.

**PM's implementation** ([ZZPZ.md](../../specs/ZZPZ.md); match: near-miss on STAR / high-price stocks from
mid-morning). One term; lags and half-lives from rodata (zzpz.lag.0/1, zzpz.hl.0/1, names only).
- Ring of 10 snapshots, exchange-stamp gate (PM_QUIRKS 36).
- Output time: V = qty at the old best price in each row from L back to now, stopping at the first row without it;
  r = V[last] / V[0] (r = 1, indicator 0 when n <= 1); indicator = r >= 2.0 (code constant).
- The indicators are pushed into the banks at every OUTPUT call.

**Our definition.** Inputs: qty at a fixed price across the last L book samples, per side. Indicator pushes on our own
sample grid. Sampler: none.

**PM artefacts.**
- Indicator banks fed per output call, so their counts depend on the scoring rule (PM_QUIRKS 21): copy; drop.
- The walk stops when the price leaves the visible 10 levels and r uses the last seen value (a fully traded-through
  queue reads its last size, not 0): copy for verification; ours open (0, or end of window).
- Tolerance match: drop.

**Verification.** Vs PM; STAR stocks are the open check. Second feed: lag in snapshots, as ZZWJ.

**Open.** The STAR / high-price residual (zzpz.b / d).

### ZZBO -- net added quantity per side against visible depth

**Purpose.** Per time bin, the net qty added to each side (new orders minus qty taken by trades minus cancels) over the
depth of the first lvlId levels of that side, cube-root compressed and Ema-smoothed; c = bid minus ask. Says which side
is being replenished faster than its standing depth. Model: zzbo.a, zzbo.c.

**PM's implementation** ([ZZBO.md](../../specs/ZZBO.md); match: solved). One term; keys hl, lvlId, blen.
- New order: + qty on its side. Trade: - qty on the side the aggressor consumed. Cancel: - qty on the BUY side always.
- Once per bin, on a snapshot: x = cbrt(net / depth over nlvl levels) per side into its Ema; sums reset.
- Push time is the trading clock applied twice: before 11:00 local every push at time 0 (a plain running mean), normal
  decay from 11:00, frozen from 14:30.

**Our definition.** Inputs: per side, qty that came to rest, qty taken by trades, qty cancelled, within the bin; depth
over the first N levels. One trading clock. Sampler: none.

**PM artefacts.**
- Cancels of both sides reduce the buy sum: copy for verification; drop (a cancel reduces its own side).
- Double clock mapping: copy for verification; drop.
- A marketable new order adds its full qty to its side although it never rests there: copy; ours open (rested qty only,
  which the "came to rest" stream gives directly).

**Verification.** Vs PM (solved). Then each fix as a variant column (CRUCIBLE_VARIANTS) for an IC comparison, since the
model was trained on the quirky form. Second feed: depends on order / cancel / trade records only.

**Open.** The nlvl == 0 path (unused by the term); the Ema start time.

### ZZWA -- full-depth resting size against volume, free float and history

**Purpose.** Total resting qty per side relative to today's traded volume (a, b), to the untraded free float (c..e,
the last two as clipped ramps), and to the 22-day / 3-day same-time profiles; plus changes over short fixed windows (f..h)
and longer ones (i..k: bid notional against float value, amount against yesterday's amount profile). "How much of the
tradable float is posted, against what is normal at this time of day." Model: zzwa.a..k.

**PM's implementation** ([ZZWA.md](../../specs/ZZWA.md); match: near-miss, SH bar-end rows as ZZAL; f..k not exact).
One term; keys ptdata0, ptdata, ptdata2, dump; top-level useOb.
- Trades: cumulative amount and qty; snapshots: cumulative amount / qty fields and the mid; the larger source is used.
- Output: full-book walk (every level) sums qty and price x qty per side; formulas a..k as in the spec.
- Lag helper R_W: returns the value pushed several pushes ago within a time window, with five leading zeros (warm-up,
  PM_QUIRKS 6); windows are code constants (ZZWA.md); one push per output call.
- Tables seeked on the exchange second (PM_QUIRKS 31).

**Our definition.** Inputs: full-depth qty and notional per side; cumulative traded qty and amount; free-float shares
(any reference-data vendor); mid. Samplers: ZZWA (aq, bq, an, bn), ZZMS (n).

**PM artefacts.**
- Cumulative volume = max of the trade sum and the snapshot field: copy; ours from trades only.
- Lags counted in output calls inside a time window: copy; ours = value at a fixed lag on the trading clock.
- Warm-up outputs the raw level (PM_QUIRKS 6): copy; drop (NaN or 0 until the lag exists).
- SH snapshot timing: the row stamped X holds L3 records that arrive up to ~180 ms after the snapshot: copy for
  verification (CRUCIBLE_SNAP_HOLD); ours reads the book at the sample on our clock.

**Verification.** Vs PM per column, with the snapshot hold; then a vs b vs c across feeds, which share no snapshot
fields if ours uses trades only.

**Open.** zzwa.g's value grid (free float int vs float, ZZWA.md open 2); R_W's call cadence; the label -> time rule. The
sampler fields: ../samplers.md defines qa, qb, tq, ds; how aq / bq / an / bn map to them and how an / bn are built is
open (STATUS.md 3: ZZWA table "open").

### ZZAL -- full-depth weighted price and size against the mid and history

**Purpose.** Per side, the size-weighted mean price of all resting orders and the total size: a = ask-side weighted price
vs the mid, b = the average of both sides' weighted prices vs the mid (depth skew), c = bid minus ask notional, d / e =
notional vs yesterday's same-bin values, f / g = size log-ratio and imbalance vs yesterday's, h = size difference over
yesterday's daily mb. Model: zzal.a..h.

**PM's implementation** ([ZZAL.md](../../specs/ZZAL.md); match: near-miss, SH bar-end rows). One term; keys hl, ptdata,
ptdata2, dump.
- Per snapshot: reference = mid of the best levels (fall-backs: one side, last price); walk every level of both sides,
  skipping the market-order sentinel prices by exact compare; Q, sum p x q per side.
- Two Emas of Q (half-life hl) feed only the dump branch: no model column depends on hl.
- Output: formulas a..h, seeking the ZZAL table on the exchange second (PM_QUIRKS 31).

**Our definition.** Inputs: full-depth qty and notional per side, the mid. Samplers: ZZAL (an, bn, da, db), ZZDS (mb).

**PM artefacts.**
- b averages the two sides even when one is empty (that side's mean is 0, PM_QUIRKS 1): copy; drop.
- f = log(Q2 / 0) = inf on a one-sided book (PM_QUIRKS 28): copy; drop.
- Sentinel skip: drop.
- SH snapshot timing (as ZZWA): copy for verification; drop.
- The Ema pair: dump only; drop.

**Verification.** Vs PM with the snapshot hold; the zzal_one_side switch as a variant for an IC comparison.

**Open.** da / db: no candidate rule fits (../samplers.md); the slot 8 clock gate is assumed equal to ZZWA's.

### ZZMO -- imbalance of freshly placed resting volume near the touch

**Purpose.** Of the volume placed within the last lt seconds and still resting within the first lvlId levels: imb of
bid vs ask. Who is posting new passive liquidity near the touch right now.

**PM's implementation** ([ZZMO.md](../../specs/ZZMO.md); match: solved). One term; keys lt, lvlId, name, type.
- Output time only: walk lvlId levels of both sides together; per level, add the remaining qty of each order whose
  arrival is within lt seconds on a lunch-free session clock; out = imb(S_bid, S_ask).

**Our definition.** Inputs: per resting order in the first N levels its remaining qty and arrival time on our clock.
Sampler: none.

**PM artefacts.**
- The order's arrival time is its LOCAL receive time and the session clock is built from UTC seconds by fmod: keep the
  lunch-free age (purpose), drop the mixed clock.
- Remaining qty, not original: keep (the question is what still rests).

**Verification.** Vs PM (solved). Second feed: sensitive to arrival-time stamping; use exchange stamps on both feeds
as a control.

**Open.** None in the spec.

### ZZLF -- fresh large resting volume inside a volatility ladder around the mid

**Purpose.** Like ZZMO, but only orders at least as large as yesterday's size quantile for this time bin, and only within
a price ladder around the book mid whose rung width scales with the stock's volatility. Large new passive orders close
to the price.

**PM's implementation** ([ZZLF.md](../../specs/ZZLF.md); match: solved). One term; keys lvlId, lt, low, high, name,
type, ptdata (not read).
- s = sqrt(vr / 240) from the ZZDS 30-minute sampler's first row; m = the book's mid; rungs m (1 +- s k / 10), k = 1..8.
- Walk each side from the best while price is inside rung lvlId (1e-5 tolerance); per level add the size of orders placed
  within lt seconds with low <= size <= high (quantile codes 5..98 pick a ZZAC field; a bound <= 0 = none).
- out = imb(S_bid, S_ask).

**Our definition.** Inputs: per resting order its price, remaining qty and arrival time; the book mid; a per-stock
volatility scale; per-side size quantiles by time-of-day bin. Samplers: ZZAC (as / bs quantiles), ZZDS (vr).

**PM artefacts.**
- Size-bound row = the label after the cursor (labelled by bin end), so 09:30-09:35 uses the 09:35-09:40 row
  (PM_QUIRKS 17): copy; drop.
- Rung arithmetic in a fixed order of operations: copy for verification only.
- vr from the first row of a 30-minute sampler: keep for verification; ours open (a daily volatility scale).
- high bound not implemented (config leaves it unset): keep the hook.

**Verification.** Vs PM (solved); the samplerR decision flip rate with our own one-day table is a known sensitivity
(STATUS.md 3). Second feed: needs ZZAC and vr rebuilt on that feed.

**Open.** The f8130 path for flagged levels; where slot 7 takes t; who fills the tables (fitted, not read).

### ZZCB -- touch ask supply against selling

**Purpose.** Cumulative best-ask size (summed over snapshots) times the current best-ask price, over the cumulative
sell-side traded amount, Ema-smoothed and carried across days: offered supply at the touch per unit of actual selling.

**PM's implementation** ([ZZCB.md](../../specs/ZZCB.md); match: solved; carried state F every day since 11-09). One
term; private half-life (zzcb.r.half, name only).
- Trade (side byte = sell): sell amount += p x q. Snapshot: if best-ask size > 0, sum += size, price = best ask.
- If sell amount != 0: push sum x price / sell amount into the Ema. Output: Ema mean. Ema carried via the .jz.

**Our definition.** Inputs: best-ask size and price at each book sample, sell-aggressor traded amount, the carried Ema.
Sampler: none.

**PM artefacts.**
- Size summed per snapshot: the ratio scales with snapshot frequency. Copy; ours open (time-weighted size).
- Carried Ema age rebased by a fixed day length (PM_QUIRKS 12): copy; ours rebases by the saved day's own last clock.
- No start-of-day reset in the binary (PM_QUIRKS 5); the accumulators are members, not .jz keys. Ours resets them at the
  first event of a day.

**Verification.** Vs PM (solved); carried state vs QD's .jz is the open grade. Second feed: cadence-dependent until the
time-weighted form is used.

**Open.** Whether "sell" is the aggressor side or the record's side byte under another convention (the spec says sell
amount).

---

### ZZAG -- age profile of the resting queue

**Purpose.** lvlId == 0: mean and sd of resting-order age, for all orders, asks and bids. Otherwise: imb of old / mid /
young order counts over the first lvlId levels, against today's band mean +- sd of age over the whole book. Patient vs
fresh liquidity per side. Model: zzag2.a / c / e / f (these are mean / sd outputs, so zzag2 runs the lvlId == 0 path;
inferred from the output layout).

**PM's implementation** ([ZZAG.md](../../specs/ZZAG.md); match: near-miss, 09:30:00 row and the 11:30 boundary).
Terms zzag, zzag2; key lvlId.
- Output time only, stateless: ages of every resting order -> running mean / population variance (S2 / n - mean^2).
- Ages in wall seconds (lunch included). The band is built from ages to the row's LOCAL time, counted with ages to the
  snapshot's EXCHANGE time (PM_QUIRKS 23); the zero gate is on the exchange clock.

**Our definition.** Inputs: per resting order its arrival time on our clock; ages on the trading clock (lunch removed).
Sampler: none.

**PM artefacts.**
- Two clocks for one band (PM_QUIRKS 23): copy; drop.
- Wall-clock ages: afternoon ages carry the 5400 s lunch. Copy; ours open (trading-clock age).
- Variance as S2 / n - mean^2: copy for verification; ours uses a stable form.
- Book quirks 22 / 24 / 34 change which orders exist: copy only in the reproduction.

**Verification.** Vs PM. Second feed: ages depend on arrival stamps; compare means in seconds directly.

**Open.** zzag.c misses a few rows in 10,000. Ours: whether ages should be normalised by history (no table today).

### ZZIE -- young / mid / old resting orders against yesterday's age thresholds

**Purpose.** As ZZAG's band path, with fixed thresholds from yesterday's table (young below Lo, old above Hi), count or
qty weighted. The model reads c = imb of the YOUNG bucket (five terms): which side holds the fresh orders.

**PM's implementation** ([ZZIE.md](../../specs/ZZIE.md); match: solved). Terms zzie .. zzie5; keys lvlId, ptb (weight
mode, engine name), ptdata.
- Seek ZZQI on the snapshot's EXCHANGE time (PM_QUIRKS 31): Lo = s, Hi = m (seconds).
- Ages = LOCAL now - local arrival (wall seconds, lunch included); bucket per side over the first lvlId levels.
- a = old, b = mid, c = young, each imb; 0 when the table row is missing or clock <= 0.

**Our definition.** Inputs: per resting order age and remaining qty in the first N levels. Sampler: ZZQI (s, m).

**PM artefacts.**
- Table on the exchange second, ages on local time: copy; drop.
- Wall-clock ages: as ZZAG.
- ZZQI is the mean of 3 days of PM's own zzie dumps (STATUS.md 3): a self-referential profile. Keep the idea (the profile
  is measured by the factor's own code, as ../samplers.md requires).

**Verification.** Vs PM (solved). ZZQI rebuilt from our engine's dump vs PM's table (rule solved, exact 0).

**Open.** Empty-side paths; the a / c register order (c = young fixed by the output); the clock <= 0 gate is not in the
listing.

### ZZPP -- resting order counts against yesterday's counts

**Purpose.** Number of resting orders in the first lvlId levels (both, asks, bids) minus yesterday's same-bin counts,
cube-rooted (a..c) and scaled by yesterday's dispersion fields (d..f). With lvlId == 0 the outputs are cbrt of the table
values alone: a pure time-of-day prior.

**PM's implementation** ([ZZPP.md](../../specs/ZZPP.md); match: solved in STATUS, though ZZPP.md says the lvlId > 0 term
fits only to about 1 %). Terms zzpp, zzpp2; keys lvlId, ptdata.
- Seek ZZQI (ab, a, b, cd, c, d); sum live order counts per side over nlvl levels; a = cbrt(T - ab), b = cbrt(asks - a),
  c = cbrt(bids - b); d..f = the same differences / cd, c, d.

**Our definition.** Inputs: live order count per level. Sampler: ZZQI (ab, a, b, cd, c, d).

**PM artefacts.**
- The table-only mode (lvlId == 0): keep (a prior is a legitimate feature), but as its own named input.
- Seek clock: the engine seeks on the local second; PM_QUIRKS 31 does not list ZZPP. Copy what grades; ours one clock.

**Verification.** Vs PM; the lvlId > 0 residual first. ZZQI as for ZZIE.

**Open.** The ZZQI row / seek time may be off by a bin (ZZPP.md open 1); what cd / c / d measure for counts.

### ZZHI -- typical resting order size against yesterday's

**Purpose.** Mean and median resting order size in the first lvlId levels (both, asks, bids) as ratios to yesterday's
same-bin mean / median (a..f) and as z-scores with yesterday's day-mean dispersion (g..l), clipped to [-10, 10].

**PM's implementation** ([ZZHI.md](../../specs/ZZHI.md); match: solved). Terms zzhi, zzhi2; keys lvlId, ptdata.
- Seek ZZVC on the LOCAL second (PM_QUIRKS 31); walk the first nlvl levels, skipping a level within 1e-8 of the previous
  counted one; per level a histogram of (size in shares truncated to int, number of orders of that size).
- Weighted mean and weighted median (even total weight: average of the two middle values).

**Our definition.** Inputs: per resting order its remaining qty in the first N levels. Sampler: ZZVC (ab, a, b, ef, e,
f per bin; cd, c, d as day means).

**PM artefacts.**
- Duplicate-level skip within 1e-8: copy; drop (our levels are unique ticks).
- Table seek on local time: copy; drop.
- Dispersion from the day mean, not the bin: keep for verification; ours open.

**Verification.** Vs PM (solved). ZZVC built from our book: medians exact .43-.54 (one lot step), sd rule solved.

**Open.** That the level's second array is the count of orders of that size.

### ZZLK -- count of large resting orders

**Purpose.** imb of the number of resting orders larger than yesterday's size threshold, over the first lvlId levels:
which side holds the big orders. Three terms.

**PM's implementation** ([ZZLK.md](../../specs/ZZLK.md); match: solved). Keys lvlId, ptdata.
- Threshold = ZZUG samplerSS m (a size in shares; STATUS.md 3: m = p90 of rested size); count remaining > m (strict).
- A stock missing from the table: no write, output stays 0.

**Our definition.** Inputs: per resting order its remaining qty in the first N levels. Sampler: ZZUG daily (the p90 of
the size of orders that came to rest).

**PM artefacts.**
- Remaining qty, not original: a partly filled large order stops counting. Copy; ours open.
- Missing stock -> 0: drop (NaN, the model should know).

**Verification.** Vs PM (solved), then ZZUG m from our rested-size stream.

**Open.** The compare is matched to output, not read; [0x110] unknown. PARAMS.md describes a band [m, s] of day means;
ZZLK.md (graded) uses only m. The spec's side labels (A = bids) differ from LEVELS.md (A = asks); the sign is fixed by
the grade.

### ZZOR -- resting orders above / inside / below today's order-size band

**Purpose.** Band = mean +- sd of the sizes of today's new orders (since the open). imb of resting-order counts above
(a), inside (b) and below (c) it, over the first lvlId levels. Model: zzor.a, zzor2.a (large resting orders).

**PM's implementation** ([ZZOR.md](../../specs/ZZOR.md); match: near-miss, the 09:30:00 row only). Terms zzor, zzor2;
key lvlId.
- New order (deletes excluded, size > 0): running mean and population var S2 / n - mean^2 since the open.
- Output: sd = signed sqrt(var); count remaining size per zone and side; NaN var (no order yet) puts every order inside.

**Our definition.** Inputs: the new-order size stream since the open; per resting order its remaining qty. Sampler:
none.

**PM artefacts.**
- Negative var (rounding) inverts the band: drop (stable variance).
- Before the first order everything is "inside": copy; ours outputs NaN.

**Verification.** Vs PM; the 09:30:00 row (which orders the stats hold there) is the open case.

**Open.** PARAMS.md says (ask - bid) and order PRICE band; ZZOR.md says bid - ask (fixed by the grade) and order SIZE.
The size field offset in slot 2; whether deletes reach slot 2.

### ZZXT -- large resting orders against a smoothed order-size band, or the size drift itself

**Purpose.** lvlId != 0: imb of resting orders larger than Ema(mean) + Ema(sd) of today's new-order sizes. lvlId == 0:
today's running mean order size minus its own Ema, in units of yesterday's dispersion cd (is the order size drifting).
The size statistics start from yesterday's typical size as one observation.

**PM's implementation** ([ZZXT.md](../../specs/ZZXT.md); match: solved). Terms zzxt .. zzxt6; keys lvlId (sign selects
the mode), hl, ls (unread), name. Model: STATUS.md lists zzxt3, zzxt5; PARAMS.md zzxt, zzxt2, zzxt3, zzxt5, zzxt6.
- Ctor: running stats seeded with ZZUG ab as one observation; both Emas with one push (ab, cd) at session time 0.
- New order (deletes and pre-open excluded): incremental mean, var = ssq / n - mean^2; Ema push of mean and signed sqrt
  of var.

**Our definition.** Inputs: the new-order size stream; per resting order remaining qty. Sampler: ZZUG daily (ab, cd).

**PM artefacts.**
- Prior as one pseudo-observation: keep (a shrinkage start for the day).
- Mode chosen by the sign of lvlId: drop (two named terms in ours).
- Signed sqrt of a negative var: drop.

**Verification.** Vs PM (solved; mode 0 not bit-equal on every row).

**Open.** The "above m + s" compare is fitted, not read; what ls sets; the model-column list.

### ZZYJ -- resting-order age sums by size bucket

**Purpose.** Sums of resting-order ages per side: all (a), small (b), mid (c), large (d) orders, each as imb. Which side
holds the old orders, and among which sizes. Band: hl > 0 = Ema(mean) +- Ema(sd) of today's new-order sizes; hl = 0 =
yesterday's ZZUG (hi = m = p90, lo = s = p50 of rested size, STATUS.md 3).

**PM's implementation** ([ZZYJ.md](../../specs/ZZYJ.md); match: near-miss, 11:30 and the band columns). Terms zzyj ..
zzyj5; keys hl, lvlId, ptdata.
- New order (local session windows, clock > 0, deletes excluded): running stats, Emas as ZZXT (prior unconfirmed).
- Output: per resting order in the first lvlId levels, age = local now - local arrival (lunch included) added to ALL and
  to its size bucket.

**Our definition.** Inputs: per resting order age and remaining qty; the new-order size stream. Sampler: ZZUG daily
(m, s).

**PM artefacts.**
- Wall-clock ages (afternoon + 5400 s): copy; ours open (trading-clock ages).
- A missing stock leaves outputs at 0: drop.

**Verification.** Vs PM; the probes "prior" and "lunch" (ZZYJ.md open 3) settle the 11:30 row.

**Open.** Which band an hl > 0 term uses before its first order; slot 7's time argument; the band columns' residual.

### ZZUC -- mean size of today's rested orders against yesterday's

**Purpose.** The mean size of the orders that came to rest today so far (both / asks / bids, a running day mean)
minus yesterday's same-bin value, Ema-smoothed: raw (a..c, cube root) and scaled by yesterday's day-mean dispersion,
clipped (d..f). Is today's passive flow made of larger or smaller orders than usual. Model: zzuc.c, zzuc.d, zzuc.f.

**PM's implementation** ([ZZUC.md](../../specs/ZZUC.md); match: near-miss, 002384 on 1201 / 1207). One term; keys type,
hl, blen, ptdata.
- An order-size histogram fed by every order that comes to rest (the remainder after PM's order-time cross), gated on
  local tod windows, never cleared; the size sum is int32 (PM_QUIRKS 33).
- Once per bin (on a snapshot): seek ZZUG samplerS on local time; push M - F and clip((M - F) / D, +-10) into Emas.

**Our definition.** Inputs: the "came to rest" stream (SH: the add record's qty; SZ: order qty less its own aggressor
fills). Sampler: ZZUG per bin (ab, a, b) and day means (cd, c, d).

**PM artefacts.**
- int32 size sum wraps negative on the heaviest flow (PM_QUIRKS 33): copy; drop (64-bit).
- Rested remainder after PM's own cross, and book quirks 24 / 34: copy; ours from the exchange records.
- Local-time gate and seek (PM_QUIRKS 31): copy; drop.
- Alternatives refuted (BOOK.md): counting market / best-own orders in full, never, or as 0 all break the match. The
  rested-remainder definition is the one.

**Verification.** Vs PM, with CRUCIBLE_AOS_INT32=0 as the improved variant. ZZUG samplerS: open (3-day mean of zzuc
dumps fits the shape, level .94-.98).

**Open.** The near-miss rows; the unit of the order size.

### ZZDW -- resting bid order count against yesterday's

**Purpose.** cbrt of an Ema (one push per bin) of the total resting bid order count minus yesterday's value for the
minute: are there more or fewer resting bids than usual. Bids only.

**PM's implementation** ([ZZDW.md](../../specs/ZZDW.md); match: solved). One term; keys type, hl, blen, ptdata.
- Snapshot hook: on a new bin, seek ZZHL n on the LOCAL second (PM_QUIRKS 31); count every resting bid order (full
  walk); push count - n into the Ema. Output: cbrt(Ema mean).

**Our definition.** Inputs: whole-book bid order count. Sampler: ZZHL (n).

**PM artefacts.**
- ZZHL n is a day-so-far mean of the count from the 09:26 label (auction minutes included), then a mean of 3 days: the
  live count is compared with a running mean, not with the same minute. Keep for verification; ours open (same-minute
  profile).
- Local-time seek: copy; drop.
- Bid side only: keep for verification; ours open (an ask twin).

**Verification.** Vs PM (solved). ZZHL from our book: running mean bit-exact, per-row count .995 SH / .919 SZ.

**Open.** The once-per-bin trigger is guessed in the engine.

---

## Cross-family notes

- Signs: four families have a sign question between docs (ZZEU, ZZYG / PARAMS, ZZOR / PARAMS, ZZLK sides). Ours fixes
  one convention (imb = bid minus ask) and records the mapping to PM's columns.
- Snapshot-count dependence: rings by snapshot count (ZZEU ZZWJ ZZYG ZZPZ), decayed sums per snapshot (ZZEF ZZYG ZZCB)
  and per-output-call state (ZZWJ ZZPZ ZZWA) tie values to the feed's snapshot cadence and to PM's scoring rule
  (PM_QUIRKS 21). Ours samples the book on its own grid.
- One-sided book: undefined in PM per family (PM_QUIRKS 1, 28); ours defines it once, in the book's view.
