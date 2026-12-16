// md_field.hpp: the two records PM's callbacks take, built from our lake ring files (research/engine/lake_rings.py
// layouts) the way the vendor BTE reader (libqtapibteimpl.so BTESHMMDImpl::CopyStockMD / DeliverData) builds them.
//
// NOT CALIBRATED YET: the CopyStockMD store table (ring offset -> MarketDataField offset), sizeof(MarketDataField) in
// PM's build, the L2OrderTransactionField size and the BTE merge rule are being read from PM's libqtapibteimpl.so.
// Until then pmhost refuses to feed (md_field_calibrated = false).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pmhost {

constexpr bool md_field_calibrated = false;

// ring files: 128-byte header (<4Q total, mask, slot bytes, type>, 32 zero bytes, <Q count> at 64), then the slots
constexpr std::size_t ring_header = 128, ring_count_at = 64, ring_slot_bytes_at = 16;
constexpr std::size_t md_slot = 568, ot_slot = 120;

// PENDING: sizes in PM's build
constexpr std::size_t md_field_bytes = 0x240, l2ot_field_bytes = 0x78;

// local (receive) time of a ring record, in ns, as BTE's arranged_by=local merge compares them (PENDING: confirm fields)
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

// PENDING: CopyStockMD's store table; zero-filled until calibrated
inline void fill_md(const std::uint8_t* rec, std::uint8_t* field) {
    (void)rec;
    std::memset(field, 0, md_field_bytes);
}

// the OT field is the ring record itself if BTE's 14-qword copy lands at +8 with the type at +0 (PENDING: confirm)
inline void fill_l2ot(const std::uint8_t* rec, std::uint8_t* field) { std::memcpy(field, rec, l2ot_field_bytes); }

}  // namespace pmhost
