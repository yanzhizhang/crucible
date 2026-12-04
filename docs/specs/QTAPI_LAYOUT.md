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

## PM's internal event record = the `.mp` record behind a 0x10 header (user's lead, 2026-12-04)
Field i of the `.mp` array (research/decode_pm_mp.py docstring) sits at rec + 0x10 + 8 i, except that a snapshot's four
level arrays live out of line behind the pointer at rec+0x48 (block L, docs/specs/LEVELS.md, same order as `.mp`: ask px,
bid px, ask qty, bid qty). Every offset read so far agrees:

| kind | field -> offset | read in |
|---|---|---|
| all | code 0x10, local ts 0x18, exchange ts 0x20 | every slot-5 clock |
| trade | buy order 0x28, sell order 0x30, price 0x38, qty 0x40 | aggressor = rec+0x28 >= rec+0x30; price * qty = 0x38 * 0x40 (ZZBT, ZZFQ, ZZKO, ZZHT) |
| order | seq 0x28, price 0x30, qty 0x38 | qty * price = 0x30 * 0x38 (ZZAV, ZZKP) |
| index | pre close 0x28, last 0x30, volume 0x38, amount 0x40 | rec+0x30 of the index instruments (ZZFB) |
| snap | cum volume 0x28, cum amount 0x30, levels ptr 0x48, pre close 0x58, last 0x60, n trades 0x68, open 0x70, high 0x78, low 0x80 | ZZPK, ZZXU, ZZZS, ZZUC, ZZBS, LEVELS.md |

Consequences: ZZBS's crossed-book rec+0x58 = pre close (the engine already uses tp.pc); ZZJA's [0x128] = rec+0x30 =
cumulative AMOUNT (its back-solve assumed volume -- redo with turnover). Unread so far: snap 0x38 / 0x40 / 0x50 (trade /
order side bytes sit in the tail, e.g. BYTE rec+0x50 / 0x41).
