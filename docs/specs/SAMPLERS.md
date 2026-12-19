# SCS daily samplers: how each family's daily value is built

The SCS producer writes one daily file per family, /work/pm_ref/23/scs_hstats_r/HS300/<FAM>/<D>/sampler.parquet, with
columns sid, date, src_epoch, rec_epoch and the family's fields. This file states, per family, how a row is built from
market data, so our builders can produce the same rows. The 22-day roll to samplerS.nc is a separate step.

## Input and clock

- Market data: the XTP recording (SCS's book OurEpoch = XTP local_xtp truncated to the ms; row sets equal one to one).
  Sizes in SCS's own book are the XTP sizes rounded to 6 significant digits (the TDF conversion); the samplers below do
  not depend on that.
- rec_epoch is the bin label L on whole minutes (09:31:00.000 ...). src_epoch is the exchange time (ms) of the event the
  row was taken at.
- The event: the last XTP event of the stock, of any kind (SZ snapshot, order, trade; SH snapshot, tick), received before
  L + 22 ms on the XTP receive clock (RECV_CUT.md). Ceiling about .99 SH / .98 SZ; the rest are late reads (RECV_CUT.md,
  Known limits).

## Families

| family | fields | rule | status |
|---|---|---|---|
| ZZMS | q, n | the stock's last snapshot received before L + 22 ms: q = totalVolume (shares), n = totalValue (yuan) | .997 SZ / .995 SH exact |
| ZZMS | bs, bm, bl | open | open |
| ZZAL | an, bn | whole-book resting amount: an = sum over all ask price levels > 0 of price x qty, bn the same on the bid side, no price band; book read at the snapshot read (Read moments); float64, price = int / 1e3 SH / 1e4 SZ, qty = int / 1e3 SH / 1e2 SZ, summed level by level from the best price outward | 1e-6: .985 SH, .893 SZ an / .888 SZ bn; exact .947 / .970 SH, .842 / .873 SZ |
| ZZAL | da, db | open: no weighted price vs last / mid / own best fits | open |
| ZZHL | n | n_k = mean over the day's ZZHL rows 1..k (rows start at the 09:26 label, auction minutes included) of the whole-book resting bid order count x_k, the count read at the cut (Read moments). Arithmetic, bit-exact: a = 1.0 / k; n_k = (1.0 - a) * n_(k-1) + a * x_k in float64, n_0 = 0 (rebuilt from SCS's own x_k: every row of 1207, 1208, 1218) | per-row count .995 SH / .919 SZ; n at 1e-9 .653 SH / .216 SZ (a running mean carries every earlier miss), 1e-3 .895 / .553 |
| ZZQO | q | per 5-minute bar (prev label, label], the qty that came to rest on both sides: SH = the add record's qty, SZ = orderQty less the order's own aggressor fills; each order binned by its receive time - 22 ms on both exchanges (research/pm_daily/hstats_order_daily.py); call-period records dropped; the 09:30 label is 0 | exact .949 SH / .862 SZ, 1e-3 .97 / .93; misses are small and worst in the first bars (09:35 .70, 13:05 .78) |
| ZZXC | q, n | per 5-minute bar (prev label, label], the continuous-session trade volume / amount, each trade binned by its receive time - 22 ms (lunch: a morning trade received up to 60 s after 11:30 goes to 11:30); the 09:30 label = the opening call auction's trades; n accumulates price x qty one trade at a time in arrival order, float64 (research/pm_daily/hstats_trade_daily.py --source xtp --open-auction) | exact q .998 SH / .983 SZ, n .997 / .982 (a pairwise sum gives n .87); the 15:00 bar .89 is open (the closing auction makes it worse) |
| ZZTS | q | the same bars, the amount of the trades whose aggressor is the buyer, the same sequential sum; 09:30 = 0 (an auction trade has no aggressor) | exact .997 SH / .983 SZ; 15:00 .89 open |
| ZZWA | qa, qb | whole-book resting ask / bid qty (all price levels > 0), from the L3 replay of "Book replay", read at the CUT: every event received <= L + 22 ms (as ZZHL, not ZZAL's snapshot read); 49 labels 09:30..15:00 | exact SH .994 / .993, SZ .897 / .894 (SZ residual as ZZAL); read at the snapshot read .27 / .09; L + 10 / 30 ms .976 / .972 SH |
| ZZWA | tq | the day's cumulative trade qty (opening auction included), trades received <= L + 22 ms | exact .981 SH / .988 SZ |
| ZZWA | ds | free-float shares: CED daily SOD `freeshare` (the day's file), constant over the day | exact .987 |
| others | | not yet tested on SCS | open |

## Book replay

Book families replay the XTP order streams per stock (research/pm_daily/scs_loop/l3bk2.py) with tickaudit's SZSE / SSE
rules (tickaudit/book/CrossCheck.cpp): an SZ own-best order rests at its own side's best price at arrival, whatever its
Price field says; a market order has no book price until its first fill; a fill that names a held order puts it in the
book. The price cage (102 % / 98 % of the reference, 10 ticks) changes no ZZAL / ZZHL value on HS300: the replay gives
the same numbers with it on or off.

## Read moments

The producer reads the book at two different moments:

- At the cut (the event of Input and clock, received before L + 22 ms): ZZHL. Evidence: SCS's per-row count
  x_k = k n_k - (k-1) n_(k-1) is an integer, and our bid count equals it at the cut on .996 SH / .932 SZ of the rows
  where it occurs at all; 500 ms either side of the cut it matches on fewer than half the rows.
- At the snapshot read (all events received at or before the receive time of the stock's last snapshot received before
  L + 22 ms): ZZAL. SCS's value equals our running sum at that point on .984 SH / .977 SZ of the rows where it occurs at
  all, against .27 - .39 at any fixed cut from L - 3000 ms to L + 22 ms. So the book quantities of ZZAL are taken in
  the snapshot handler.

Rows where the ZZAL value is missed concentrate in a few SZ stocks (000988 .04, 300122 / 301165 .20 on 1207), in the
11:xx bins (SZ .82) and at 15:00 (SZ 0). Open. Ruled out: TDF's .6g wan-share size rounding (SCS_SOURCE.md): the
SZ ZZWA qa misses are whole orders, 98.8 % are multiples of 100 shares, median 700, p90 356000 shares, only 4 % below
1e-5 relative (`scs_loop/szr.py`, 1207); stale orders in our replay (000988's book matches its own
snapshots' 10 levels except for moments: no level gap lasts more than 9 snapshots); a shift of the order streams
against the snapshot stream (peak at 0 ms, both sides, both exchanges); another snapshot as the trigger (previous, next,
first of a new exchange time, first of a new totalVolume); sizes rounded to 6 significant digits or float32; the price
cage. About 7 % of SZ rows match no book state within 300 events of the read: SCS's SZ book content differs from ours
there for a while.

## Special bins

- 11:30, the lunch label: no row matches the L + 22 ms rule (0 / 300 on 1207); the cut there is not L + 22 ms.
- 09:31: 240 / 300 match; 15:00: 204 / 300.
