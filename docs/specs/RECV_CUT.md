# The receive-time cut of PM's sampler (the "22 ms")

PM's hstats sampler puts market data into its time bins by RECEIVE time, not by exchange time. In our data, the cut sits
a fixed ~22 ms after the bin label on the XTP recorder's clock. This file records how the number was found and why we
use it. The code constants: research/pm_daily/hstats_trade_daily.py OFFSETS_BY_SOURCE (ZZXC, ZZTS) and
research/pm_daily/hstats_order_daily.py SH_SHIFT_BY_SOURCE (ZZQO); both keyed by the lake source.

## Definition

For a bin with label L (wall clock, e.g. 09:31:00.000), the sampler's value is built from the events whose receive time
t_recv satisfies t_recv - d <= L, i.e. received before L + d. Here t_recv is our recorder's local stamp (XTP lake
local_xtp, DataYes lake local_datayes), and d is the offset below.

## Evidence, in the order it was found

| # | date | test | source | result |
|---|---|---|---|---|
| 1 | 12-18 | ZZXC q, our daily values vs PM's 224 samplerS, d grid 1 ms, row exact share, median over 22 days | XTP lake | peak at d = +22 ms on BOTH exchanges: SH .9950, SZ .9714 |
| 2 | 12-18 | same, DataYes lake | DataYes lake | SH peak +25 ms (.9775), SZ +31 ms (.9468): a different d per exchange, lower peak |
| 3 | 12-18 | ZZTS q, 5 ms grid | XTP / DataYes | XTP +20 ms on both (SH .8547, SZ .8668); DataYes +25 / +30 ms |
| 4 | 12-19 | exchange time + constant instead of receive time | both | SH best .6407: PM does NOT bin on exchange time |
| 5 | 12-19 | best d fitted per day, 22 days | XTP | .018-.026 s, mostly exactly .022; gain over the fixed .022 <= .0009 SH / .0026 SZ: one constant, no day-to-day drift |
| 6 | 12-19 | SCS daily sampler.parquet (PM-format producer, XTP input): its src_epoch per (sid, bin) = the last XTP event received before L + d | XTP lake | peak at d = +22 ms on both: SZ .979, SH .984 (1207) |
| 7 | 12-19 | CUT2 (`scs_loop/cut2.py`): per (sid, bin) the feasible receive-cut interval that reproduces SCS's ZZXC q (cumulative trade qty) and ZZMS q (snapshot totalVolume); per-bin intersection; rules (a) constant d, (b) d per exchange, (c) seal at the arrival of the last trade stamped <= L (this stock / market), (d) coverage seal, (e) exchange time <= L | XTP / DataYes, 1207 | XTP: every one of 49 ZZXC bins and 241 ZZMS bins has a non-empty common interval, median [+21.2, +25.0) ms; (a) best +23 ms .9958 (+22 .9954), ZZMS .9969; (b) .9959; (c) .888 / .716; (d) <= .50; (e) .886 (SH .826, SZ .987), ZZMS snapshot exchange time .69 / .009. DataYes: 15 of 49 bins have an empty intersection, (a) best +27 ms .9898 |
| 8 | 12-19 | CUT3 (`scs_loop/cut3.py`): per-bin common interval; seal = first market-wide XTP event (trades of the 300 + all snapshots) received at or after L + d, d = 0..25 ms | XTP, 1207 | ZZXC (49 five-minute bins): common lo p05/50/95 +9.0 / +21.2 / +31.2 ms, hi +22.2 / +25.8 / +59.8; most bins sit in [+21, +23); a few need a later seal: 09:30 [+64.9, +65.1), 09:35 [+29.7, +29.9), 10:30 [+32.1, +32.2); 10 bins narrower than 1 ms; no drift with time of day (corr -.21). ZZMS (241 one-minute bins): lo p50 +5.1, hi p50 +26.3. Event-triggered seal: best .9948 at d = 22 (ZZXC), .9959 (ZZMS), never above the constant cut (.9958 / .9959). Late cells concentrate in 11:30 (ZZXC 28 of 65, ZZMS 178 of 295), 14:55, 13:05 and 15:00 (ZZMS) |

Test 6 is the strongest: SCS stores, per row, the exchange time of the event the producer used, so the fit there
checks "which event was taken", not a derived value. Test 7 answers whether the cut is one point: on XTP receive time all
stocks of a bin share one cut, and no seal rule (wait for the feed, wait for coverage) or exchange-time rule comes close.
On DataYes receive time the same cells have no common cut in 15 bins: the rule is "XTP receive time + 22 ms", and a
DataYes build can only approximate it.

## Why 22 ms, and why it is one constant

- It is where every independent fit peaks: two families (ZZXC, ZZTS), two targets (224's rolled tables, SCS dailies), both
  exchanges.
- It is stable day to day (test 5), so it is a fixed latency, not clock drift. A drifting clock would move the best d by
  tens of ms between days.
- With XTP the SAME d fits SH and SZ (tests 1, 3, 6). With DataYes the best d differs per exchange (test 2). Our XTP
  recorder and PM's sampler see the data with the same relative timing on both exchanges, so the transit cancels. The
  DataYes recorder sits on another path.
- SCS's book OurEpoch = floor(XTP local_xtp to ms) (12-19 C2 check), so SCS's producer runs on XTP's clock. The 22 ms is
  then the producer's own delay between receiving an event and the bin closing, not a clock offset between hosts.
  What the 22 ms physically is (a timer, a queue, a batch flush) is not known.

## Per family (SCS dailies, XTP lake, 1207)

Score: share of (sid, bin) rows whose src_epoch equals the exchange ms of the last XTP event (snapshot, order or trade;
SH snapshot or tick) received before L + d, with the receive time at microsecond resolution (a millisecond cut leaves
same-ms ties to the join and costs SH about .005).

| family | d grid peak | SZ at 22 ms | SH at 22 ms | value at that event |
|---|---|---|---|---|
| ZZMS | +22 ms on both | .9789 | .9897 | q = snapshot totalVolume, n = totalValue (.9969 SZ / .9953 SH; SH .9986 as of src_epoch) |
| ZZAL, ZZHL | +22 ms (same rows as ZZMS) | same | same | not a snapshot field: built from the order book (SAMPLERS.md) |

| ZZQO | 22 ms on SZ receive time (10 ms .781, 40 ms .719; the exchange clock .839) | .842 | .929 | each order's rested qty binned by its receive time - 22 ms (SAMPLERS.md) |

On the XTP lake ZZQO is built with hstats_order_daily.py --local-source xtp --snap-source xtp --sz-clock recv
--sz-shift 0.022; the feitu / datayes lakes keep the 25 ms SH proxy and the SZ exchange clock.

What was ruled out as the source of the residual (1207 unless noted, all at the microsecond cut):
- a per-bin cut (best d per bin): .971 against .964 fixed (millisecond cut, both exchanges);
- a per-channel or per-(channel, sid) d, fitted on alternate days of 16 and scored on the others: best d is 22 ms on every
  channel (SH 1001-1008, SZ 2011-2014); per-sid d scores lower out of sample;
- a FIFO processing queue with per-kind cost (snapshot 0-200 us, tick 0-20 us, one queue or one per exchange): flat, best
  SZ .9790 / SH .9898; a FIFO queue delays events but never reorders them;
- snapshots on a separate path (snapshot receive time shifted -20..+20 ms): peak at 0; SZ does not move at all;
- SZ trades shifted against orders (-5..+5 ms): peak at 0;
- delivery in channel sequence order: our recorder already receives every channel strictly in sequence order;
- other src definitions: the largest exchange time so far (SH .9134 / SZ .9716) and the last non-snapshot event
  (.8538 / .9621) both lose to "last received";
- a producer loop over stocks: within a bin the lateness of late rows does not rise with sid order, SH-before-SZ order or
  SCS's own row order (rank correlations -.23 .. .14).

## Not cuts

research/engine/lake_rings.py --sz-order-shift-ms is a probe knob that moves SZ order stamps in the rings fed to PM's own
exec; PM's exec applies its own cut, so the knob stays 0 in every grading run.

## Vendor latency context (tickaudit latency tables, 12-19)

tickaudit's result/latency_channel / latency_symbol / latency_minute (22 DataYes lake, 1008-1218, xtp via --also) give
d = local receive - exchange time per channel. On 1217 (median over channels, p10 / p50 / p90 ms):
- SZ order / trade: DataYes 22.9 / 29.0 / 39.4, XTP 12.0 / 16.5 / 20.9: XTP lands ~12.5 ms earlier on SZ, the same size
  as SCS OurEpoch (= XTP clock) vs our DataYes stamps on SZ snapshots (-8 to -9 ms, C2).
- SH tick: DataYes 59.5 / 188.8 / 259.7, XTP 49.6 / 181.7 / 254.3: ~180 ms behind exchange time for BOTH vendors, i.e.
  upstream of the vendors (how SSE stamps the tick stream); the vendor gap on SH is ~7 ms.
- Snapshot "latency" (~0.5-0.8 s) mostly measures snapshot cadence, not transport.
So the 22 ms cut is not a network delay to the producer: it is measured from the XTP recorder's own stamp, which the
producer shares (OurEpoch = floor(local_xtp)). The DataYes per-exchange offsets (24 / 31 ms) are this vendor gap plus
the 22 ms.

## Known limits

- Ceiling of the fixed rule: about .99 SH / .98 SZ of cells take the same event as PM's producer.
- The misses are late reads: on an SZ miss, the producer's event is 30 / 90 / 565 ms (p25 / p50 / p75) later in exchange
  time than the last event we received by L + 22 ms. Their rate is a property of the stock (per-sid miss rate correlates
  .97 between alternate days; worst SH 600584, 600176, 601138, 600183 at .27-.35), their size is not (one best cut per sid
  moves the share by .001). Busier stocks are late more often. Nothing in our data times them; they are left as jitter.
- Special bins: 11:30 (lunch label), 09:31, 15:00 behave differently; see SAMPLERS.md. In 11:30 the late cells need a cut
  60-80 ms (ZZXC) to 30-500 ms (ZZMS) after L: a trade or snapshot that arrives after the lunch break starts. 15:00 ZZMS
  late cells need the closing-auction snapshot, received about 0.5 s after 15:00.
- Some bins seal later than +22 ms for every stock at once (test 8: 09:30 +65 ms, 10:30 +32 ms, 09:35 +30 ms). The cut is
  per bin, not per stock, and the bin-level delay is not explained by the market event stream.
- DataYes offsets (24-31 ms per exchange) are kept in the code for DataYes-lake builds only; they fit worse and are a
  proxy, not PM's rule.
