# SCS market data source

SCS's book file (23 `/data/share/scs/book/<D>/{SH,SZ}_HS300_snap.gz`, columns Sid, OurEpoch, SrcEpoch, CumVol, CumTo,
Ask/BidPrice1..10, Ask/BidSize1..10, PrevClose, LastPrice, CumNumTrade, OpenPrice, HighPrice, LowPrice) is our own
XTP -> TDF export: the sht-demo prototype-landed writer (format xtp, mode convert), sub 0 (snapshots) of
23 `/data/share/datayes_2_tdf/xtp/<WindCode>/<sub>/<D>.zip`. Every SCS book row is one TDF snapshot row, in the same order.

| SCS column | TDF sub 0 column | rule |
|---|---|---|
| row set | rows | same count, same order |
| OurEpoch | LocalTime (XTP local receive time, `YYYYMMDD-HH:MM:SS.nnnnnnnnn`, CST) | OurEpoch x 1000 = LocalTime floored to the ms |
| AskSize k, BidSize k | AskVol k, BidVol k (wan-shares, `{:.6g}`) | size = round(vol x 10000), so sizes carry the 6-significant-digit rounding |
| Ask/BidPrice k | Ask/BidPrice k (`{:.4f}`) | equal |
| LastPrice, CumVol, CumTo, CumNumTrade | Match, Volume, Turnover, NumTrades | equal |
| OpenPrice, HighPrice, LowPrice, PrevClose | Open, High, Low, PreClose | equal |

Evidence: 20261207, 000001 / 000002 / 000333.SZ and 600000 / 600519 / 601318.SH (4973-5303 rows each): row counts equal
and every check above holds on 100 % of rows (`research/pm_daily/scs_loop/scsx2.py`). SCS's samplers therefore read the
same XTP feed as our XTP lake; the level-size rounding of the TDF text format is part of SCS's input.
