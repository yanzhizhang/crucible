# Samplers: per stock x time-of-day profiles

Evidence: docs/specs/SAMPLERS.md (daily rows), docs/specs/RECV_CUT.md (the cut), docs/specs/SCS_SOURCE.md (the input),
docs/STATUS.md section 3 (over-days rules, match per table), docs/PM_DATA.md sections 3-4 (formats).

## Purpose (all samplers)

Intraday quantities (volume, book depth, order counts, order sizes) have a strong time-of-day shape and differ by stock.
A factor that compares a live value with "what is normal for this stock at this time of day" removes that shape. A
sampler is that normal level: one value per (stock, time-of-day label), measured on the previous trading days and fixed
for the whole of the use day. Consumers read it as `(live - profile) / profile`, `live / profile` or a log ratio, at the
label covering the current time (docs/specs/TABLES.md for the seek rule).

PM confirms this design itself: several samplers ARE the consumer factor's own internal state dumped at each label
(ZZQI = ZZIE's order-age stats, ZZUG = ZZUC's rested-size mean / sd, ZZVC = ZZHI's level-size stats, ZZGW = ZZFQ's
per-price-bucket Ema sums; median ratio 1.000 on 1207, exact pending the XTP rerun), then rolled over days.

So the one requirement on a sampler: the profile value at label L must be measured the same way the live factor measures
its own value at time L. Everything below follows from that.

## Two steps

1. Daily value: from one day's market data, the quantity at each label (one row per stock x label).
2. Over-days roll: combine the last N daily values into the profile used the next day.

| over-days rule (STATUS.md 3) | tables |
|---|---|
| median of ~22 days | ZZDS (h l c o ms msr), ZZVC, ZZAC, ZZCR (the last two being refit) |
| mean of 3 days | ZZQI, ZZUG / ZZUG samplerSS, ZZGW, ZZSQ (per fill), ZZHL |
| median of 22 days, window ending at D-1 (confirmed on 25 SCS daily days, 2026-12-19) | ZZXC, ZZTS, ZZQO, ZZAL, ZZMS |
| open | ZZWA (pearson .57-.74 for every median / mean candidate) |

## Our definition (all samplers)

The daily value at label L = the state our own live engine holds at label time L, for that stock, recorded by the same
code that computes the live factor. In practice: replay the day through our engine (same book, same trade and order
handlers), and at each label take a snapshot of the quantities the factors will later compare against.

- Clock: the label is crossed on our host's receive clock, the same clock the live engine runs on. No vendor-specific
  offset is configured: whatever our feed's latency is, live and profile see it identically.
- Inputs by meaning: snapshots (cumulative volume / value), the per-order book (resting orders with size, price, side,
  arrival time), trades (qty, price, aggressor side), orders (new / cancel). Any vendor that supplies these works.
- Roll: per table as in the table above, written next to the daily values, versioned by the last data day.

## PM artefacts (all samplers)

| artefact | what PM does | ours | why |
|---|---|---|---|
| receive-time seal | one sharp seal per label (often under 1 ms wide), shared by all stocks and both exchanges, mostly at L + 21-23 ms on the XTP receive clock. A few bins seal later for every stock at once (09:30 +65, 09:35 +30, 10:30 +32 ms). 11:30 waits for the lunch-close event and the ZZMS 15:00 row for the closing-auction snapshot (RECV_CUT.md tests 7-8, CUT2 / CUT3). Not triggered by the observed stream, and not an exchange-time cut (.886) | copy only to verify against PM; ours seals at L on our own engine clock | it is the producer's own timing on its feed, not a design choice: on DataYes no single cut exists in 15 of 49 bins |
| input feed | the producer ran on our XTP recording converted to Wind TDF (SCS_SOURCE.md) | any feed | the profile only has to match how our live engine sees our feed |
| TDF size rounding | book sizes written as wan-shares with 6 significant digits | drop | a storage format, not a measure; it may explain part of the SZ residual (being tested) |
| two read moments | ZZAL's book sums are read when the stock's last snapshot arrived; ZZHL / ZZWA at the seal | copy for verification; in ours, read each quantity where its live factor reads it | the profile must match its consumer, so the read moment follows the consumer's handler |
| special labels | 09:30 = opening auction (ZZXC) or 0 (ZZTS, ZZQO); 11:30 takes morning trades up to 60 s late; 15:00 open | keep the auction rule (it is a definition); decide 11:30 / 15:00 once their rule is known | the auction is part of the day's flow; the lunch and close labels are still open |
| float summation | ZZXC n summed trade by trade in arrival order (pairwise sums give .87); ZZHL a bit-exact running mean | copy for verification only | bit-level order matters for cell-exact checks, not for the purpose |
| HS300 universe | tables exist only for HS300 names | build for the whole universe the model trains on | training needs the profiles for every stock (STATUS.md lane C) |

## Per table

Match rates are SCS daily rows, XTP input, 1207 unless noted (SAMPLERS.md).

### ZZMS q, n (snapshot cumulative volume / value)
- Purpose: the day's cumulative traded volume and value up to each minute; the denominator that makes ZZWA / ZZDW
  quantities relative to activity.
- PM: the stock's last snapshot before the seal; q = totalVolume, n = totalValue. Exact .997 SZ / .995 SH.
- Ours: cumulative volume / value at L from our engine. bs / bm / bl: no consumer reads them (ZZWA binds only n), so
  ours does not build them.

### ZZAL an, bn (whole-book resting notional), da, db
- Purpose: yesterday's full-depth ask / bid notional at this minute; ZZAL's d / e compare today's full-depth notional
  with it (docs/specs/ZZAL.md).
- PM: sum of price x qty over every resting level, read when the last snapshot arrived. Exact SH .947 / .970, SZ .842 /
  .873; about 7 % of SZ rows match no book state (open; size rounding being tested).
- Ours: full-depth notional per side from our per-order book at L. da / db: the consumer uses f = log(Q2/Q1) - da and
  g = (Q2 - Q1)/(Q2 + Q1) - db with Q1 / Q2 the full-depth ask / bid QTY, so da / db are profiles of log(bid qty / ask
  qty) and of the qty imbalance (candidate, being tested; price-weighted forms did not fit).

### ZZHL n (resting bid order count, day-so-far mean)
- Purpose: the normal number of resting bid orders by minute; ZZDW compares today's count with it.
- PM: count at the seal, running mean from the 09:26 label, then mean of 3 days. Arithmetic bit-exact; per-row count .995
  SH / .919 SZ.
- Ours: the same running mean over our book's count at each label.

### ZZQO q (qty coming to rest per 5-minute bar)
- Purpose: the normal amount of new passive liquidity per bar; ZZQO compares today's bar with it.
- PM: SH the add qty, SZ orderQty less the order's own aggressor fills, binned by receive time (seal offset), call-period
  records dropped, 09:30 = 0. Exact .949 SH / .862 SZ, worst in the first bars.
- Ours: qty that came to rest in (L-5min, L] from our order handler.

### ZZXC q, n and ZZTS q (traded volume / amount per bar; buyer-initiated amount)
- Purpose: normal traded volume and buy-initiated amount per 5-minute bar; ZZXC / ZZTS normalise today's flow by it.
- PM: trades binned by receive time; n summed trade by trade; 09:30 = opening auction trades (ZZXC) or 0 (ZZTS). Exact q
  .998 SH / .983 SZ, n .997 / .982; 15:00 bar .89 open.
- Ours: per-bar sums from our trade handler, aggressor side from the trade record.

### ZZWA qa, qb, tq, ds
- Purpose: full-depth resting qty per side, cumulative traded qty and free float at each label; ZZWA scales today's
  depth by volume and free float against these.
- PM: qa / qb whole-book qty at the seal (SH .994 / .993, SZ .897 / .894); tq cumulative qty incl. the auction (.981 /
  .988); ds = CED start-of-day freeshare (.987). 15:00 (.63) and 11:30 (.84) open.
- Ours: the same quantities from our book and trade state at L; ds from our CED. The rolled fields the consumer reads
  are RATIOS (ZZWA a = askQ/Q/aq, b = bidQ/Q/bq, c = bidQ/(FS-Q)/bn, d from askQ/(FS-Q)/an): aq ~ qa/tq, bq ~ qb/tq,
  bn ~ qb/(ds-tq), an ~ qa/(ds-tq), so the roll forms the ratio per day before combining days (being tested).

### ZZGW qab, qa, qb, nab, na, nb
- Purpose: a smoothed per-minute traded volume / amount profile by side; ZZFQ compares its volume-at-price Ema sums with it.
- PM: 09:26-09:29 rows = opening auction volume split by side (100 %); from 09:31 a bias-corrected Ema (pandas
  adjust=True), half-life about 5 rows; the input series is open (bar trade volume gives .02 exact).
- Ours: open until the input is known.

### ZZQI, ZZUG (S and SS), ZZVC, ZZSQ
- Purpose: profiles of the resting-order population: counts by level (ZZQI, for ZZPP / ZZIE), rested order sizes and
  their quantiles (ZZUG, for ZZUC / ZZYJ / ZZXT / ZZLK), resting size statistics per side (ZZVC, for ZZHI), order age at
  fill (ZZSQ, for ZZOP).
- PM: over-days rules known (table above); daily rules being worked on the SCS loop (ZZQI / ZZUG / ZZVC next after ZZGW).
- Ours: open per table until its daily rule is pinned.

### ZZDS (daily h l c o ms msr mb vr)
- Purpose: per-stock daily scale constants (range, volatility, size measures) used by ZZQF, ZZEL, ZZAL, ZZSO / ZZLF.
- PM: 22-day median; h l c o ms msr exact. mb close (15:00 row .45), vr parked.
- Ours: the same daily statistics from our daily bars.

### ZZAC, ZZCR (samplerR: order-size quantiles)
- Purpose: per-stock (ZZCR) and per-bin (ZZAC) order-size quantiles that define "large order" for ZZSO / ZZOE / ZZLF /
  ZZWF.
- PM: quantiles of a random sample of submitted order sizes (about 40 per bin / 100 per stock), seed = day; over-days
  step being refit.
- Ours: quantiles over all submitted orders of the window (no sampling) once the over-days step is known; PM's sampling
  is an artefact to copy only for verification.

## Verification

- Against PM: our daily rows vs SCS sampler.parquet cell by cell, then our roll vs PM's samplerS / samplerR (cell exact,
  then 1e-6 relative).
- Feed independence: build the same day from two feeds (XTP and DataYes lakes) with our definition; profiles must agree
  as closely as the two feeds agree on the underlying events, with no per-feed constant.
- Consumer check: the factor's value with our profile vs with PM's profile on the same day (STATUS.md section 7 G3).

## Open

- Over-days roll for ZZXC, ZZTS, ZZQO, ZZAL, ZZMS, ZZWA.
- 11:30 and 15:00 labels (several tables), ZZMS bs / bm / bl, ZZAL da / db, ZZGW input, ZZQI / ZZUG / ZZVC / ZZSQ daily
  rules.
- SZ book residual (ZZAL / ZZWA ~7-10 %): size rounding test pending.
