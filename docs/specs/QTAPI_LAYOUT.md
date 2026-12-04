# pslite 4.0 SDK layout (what PM's policyserver_bin is built against)

Source: sht-demo `sdk/pslite_4.0/{ONLINE,OFFLINE}/dev/include/QTApi.hpp` (read-only vendor reference; never modify,
never copy to 224). PM on 97 is the BTE build (`BTESHMMDImpl` in its log) = the **OFFLINE** headers: their interfaces
carry extra virtuals (Start / Finished / Next, SwitchTradingDay / EndTradingDay, StockMDProcessed), so vtable slot
numbers differ from ONLINE. Data structs are identical across the copies chrono compared (ONLINE vs chrono's vendored
copy field by field; OFFLINE not checked field by field).

## qtapi::MarketDataField (offsetof printed by clang, x86_64, 2026-12-04)
| field | off | | field | off |
|---|---|---|---|---|
| TradingDay char[12] | 0x000 | | HighestPrice | 0x1a0 |
| ExchangeID char[8] | 0x00c | | LowestPrice | 0x1a8 |
| InstrumentID char[16] | 0x014 | | Volume (cum) | 0x1b8 |
| OpenPrice | 0x028 | | Amount (cum) | 0x1c0 |
| LastPrice | 0x030 | | UpdateTime char[10] | 0x1c8 |
| PreClosePrice | 0x040 | | MilliSeconds | 0x1d4 |
| AskPrice[10] | 0x060 | | UpperLimitPrice | 0x1d8 |
| BidPrice[10] | 0x0b0 | | AveragePrice | 0x1e0 |
| AskVolume[10] | 0x100 | | LowerLimitPrice | 0x1e8 |
| BidVolume[10] | 0x150 | | turn_num | 0x1f8 |
| | | | ClosePrice | 0x208 |
| | | | IsIndex | 0x210 |
| | | | Timestamp (ns) | 0x220 |
| | | | Vendor | 0x228 |

sizeof = 0x230 (560); MarketDataExtraField = 0x2f0. The DataYes ring record is 568 B = an 8-byte ring header + 560.

The decoded families' `rec+0x60 / 0x70 / 0x78 / 0x80` (ZZPK last / open / high / low) do NOT match this struct
(0x60 here is AskPrice[0]): the Terms read a cte-side record of PM's own, not MarketDataField. Use this table for the
SDK boundary (listener callbacks, ring decode), not for Term internals.

## Entry points into PM (IMarketDataListener, declaration order)
OnFutureMarketData(const MarketDataField*), OnStockMarketData(const MarketDataField*),
OnStockHFMD(const MarketDataExtraField*), OnStockL2OrderTransaction(const L2OrderTransactionField*), then (OFFLINE)
SwitchTradingDay(const int&), EndTradingDay(const int&).
