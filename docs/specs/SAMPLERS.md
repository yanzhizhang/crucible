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
| ZZAL | an, bn, da, db | not a snapshot field at any scale (no snapshot column matches above 2 %; totalQty x wavgPx misses by 1e-5 .. 2e-4, also with 6-digit and float32 roundings): built from the full order book | open: book build |
| ZZHL | n | not a snapshot field (totalBidNumber .02): built from the order book | open: book build |
| others | | not yet tested on SCS | open |

## Special bins

- 11:30, the lunch label: no row matches the L + 22 ms rule (0 / 300 on 1207); the cut there is not L + 22 ms.
- 09:31: 240 / 300 match; 15:00: 204 / 300.
