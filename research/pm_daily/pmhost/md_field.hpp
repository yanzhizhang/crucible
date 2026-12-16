// md_field.hpp: the two records PM's callbacks take, built from our lake ring files (research/engine/lake_rings.py
// layouts) the way the vendor BTE reader builds them (libqtapibteimpl.so BTESHMMDImpl::CopyStockMD / DeliverData, read
// from PM's build 2026-12-17). The MarketDataField offsets match the vendor OFFLINE QTApi.hpp layout; the
// ring offsets are lake_rings' MD_DTYPE. Two stores were not read cleanly from the asm and follow the field names
// (marked "inferred"); the acceptance run (alpha.parquet md5 vs a vendor-host replay) is what settles them.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pmhost {

constexpr bool md_field_calibrated = true;

// ring files: 128-byte header (<4Q total, mask, slot bytes, type>, 32 zero bytes, <Q count> at 64), then the slots
constexpr std::size_t ring_header = 128, ring_count_at = 64, ring_slot_bytes_at = 16;
constexpr std::size_t md_slot = 568, ot_slot = 120;

// field sizes in PM's build: MarketDataField ends with Vendor at 0x228 (0x230 bytes); L2OrderTransactionField = the
// 120-byte ring record (DeliverData copies 14 qwords to +0x8..+0x70)
constexpr std::size_t md_field_bytes = 0x230, l2ot_field_bytes = 120;

// local (receive) time of a ring record in ns (the merge key; PENDING: confirm against PM's received sequence)
inline std::int64_t md_local_ns(const std::uint8_t* r) {
    std::int64_t s, ns;
    std::memcpy(&s, r + 16, 8);
    std::memcpy(&ns, r + 24, 8);
    return s * 1000000000LL + ns;
}
inline std::int64_t ot_local_ns(const std::uint8_t* r) {
    std::uint64_t t;
    std::memcpy(&t, r + 16, 8);
    return static_cast<std::int64_t>(t);
}
inline const char* md_symbol(const std::uint8_t* r) { return reinterpret_cast<const char*>(r + 32); }
inline const char* ot_symbol(const std::uint8_t* r, bool trade) { return reinterpret_cast<const char*>(r + (trade ? 79 : 58)); }

// HH:MM:SS -> seconds since midnight (the vendor's ToPsSeconds; PENDING: confirm it is plain seconds)
inline int ps_seconds(const char* t) {
    if (!t || std::strlen(t) < 8) return 0;
    return ((t[0] - '0') * 10 + (t[1] - '0')) * 3600 + ((t[3] - '0') * 10 + (t[4] - '0')) * 60 + (t[6] - '0') * 10 + (t[7] - '0');
}

inline void cp8(std::uint8_t* f, std::size_t fo, const std::uint8_t* r, std::size_t ro) { std::memcpy(f + fo, r + ro, 8); }

// CopyStockMD into a field the caller keeps for the whole run (BTE fills one field per record; fields it never writes
// keep their first value: zero here)
inline void fill_md(const std::uint8_t* r, std::uint8_t* f) {
    std::strncpy(reinterpret_cast<char*>(f + 0x00), reinterpret_cast<const char*>(r + 56), 12);  // TradingDay
    std::strncpy(reinterpret_cast<char*>(f + 0x0c), reinterpret_cast<const char*>(r + 68), 8);   // ExchangeID
    std::strncpy(reinterpret_cast<char*>(f + 0x14), reinterpret_cast<const char*>(r + 32), 16);  // InstrumentID
    cp8(f, 0x30, r, 0x30);   // LastPrice
    cp8(f, 0x28, r, 0x50);   // OpenPrice
    cp8(f, 0x1a0, r, 0x58);  // HighestPrice
    cp8(f, 0x1a8, r, 0x60);  // LowestPrice (inferred: the read said R+0x30 twice)
    cp8(f, 0x40, r, 0x68);   // PreClosePrice
    cp8(f, 0x1e0, r, 0xa0);  // AveragePrice
    cp8(f, 0x208, r, 0x80);  // ClosePrice
    cp8(f, 0x1c0, r, 0x78);  // Amount
    cp8(f, 0x1b8, r, 0x70);  // Volume
    std::memcpy(f + 0x60, r + 0xa8, 80);   // AskPrice[10]
    std::memcpy(f + 0x100, r + 0xf8, 80);  // AskVolume[10]
    std::memcpy(f + 0xb0, r + 0x148, 80);  // BidPrice[10]
    std::memcpy(f + 0x150, r + 0x198, 80); // BidVolume[10]
    cp8(f, 0x1d8, r, 0x218);  // UpperLimitPrice
    cp8(f, 0x1e8, r, 0x220);  // LowerLimitPrice (inferred: the read said F+0x1c8, which is UpdateTime)
    std::strncpy(reinterpret_cast<char*>(f + 0x1c8), reinterpret_cast<const char*>(r + 0x208), 10);  // UpdateTime
    std::memcpy(f + 0x1d4, r + 0x214, 4);  // MilliSeconds
    const int ps = ps_seconds(reinterpret_cast<const char*>(f + 0x1c8));
    std::memcpy(f + 0x21c, &ps, 4);       // PsSeconds
    cp8(f, 0x1f0, r, 0x228);              // IOPV
    cp8(f, 0x1f8, r, 0x230);              // turn_num
    const std::int64_t ts = md_local_ns(r);
    std::memcpy(f + 0x220, &ts, 8);       // Timestamp = receive time, ns
    f[0x228] = 0;                         // Vendor
}

// L2OrderTransactionField = { qtapi::SHMBuffer type (u32: 1 = TypeOrder, 2 = TypeTransaction), union @8 }; the ring
// record's union @8 is copied as is (BTE: 14 qwords to +0x8), its gateway type (12 order / 13 trade, lake_rings
// --order-type / --trade-type) becomes the SHMBuffer value: PM's OnNewStockL2OT ignores any other type
inline void fill_l2ot(const std::uint8_t* r, std::uint8_t* f) {
    std::uint32_t t;
    std::memcpy(&t, r, 4);
    const std::uint32_t shm = t == 12 ? 1u : t == 13 ? 2u : t;
    std::memset(f, 0, 8);
    std::memcpy(f, &shm, 4);
    std::memcpy(f + 8, r + 8, l2ot_field_bytes - 8);
}

}  // namespace pmhost
