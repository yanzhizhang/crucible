// ring_export: the engine's events.bin + levels.bin straight from the MDGateway DataYes shm rings PM's runtime replays
// (97: /mnt/huge/datayes_shares_buffer = L2 snapshots, /mnt/huge/datayes_shares_order_transaction_buffer = L3 orders /
// trades), so the engine sees exactly PM's events. Same event conventions as research/engine/lake.py (kinds, f slots, sides);
// order per stock = (local receive ns, kind, exchange sequence, exchange time), as lake.py sorts.
//
//   ring_export --md <L2 data file> --ot <L3 data file> --sids <file: one sid per line> --stop <local sec of day>
//               --events <events.bin> --levels <levels.bin> [--index 399300]
//
// Layouts: sht-demo/sdk/shm (md_gateway.h, shm_ring_reader.hpp), restated here with the SDK's own size / offset asserts so
// this file is plain ASCII and a layout drift fails the build. A data file = 128-byte header + 2^k fixed-size slots.
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "event.hpp"

namespace {

// ---- ring layouts (sht-demo/sdk/shm) ----
struct ring_header {
    uint64_t total_size, mask, each_size, type;
    uint64_t pad1[4];
    uint64_t tail_index;  // the producer's publish cursor (atomic in the SDK; read once here, the day is closed)
    uint64_t pad2[7];
};
static_assert(sizeof(ring_header) == 128, "ring header 128 B");
static_assert(offsetof(ring_header, tail_index) == 64, "tail_index @64");

enum : uint32_t { t_market_data = 0, t_md_extra = 11, t_md_qts = 20, t_md_datayes = 30, t_order_extra = 12, t_trade_extra = 13 };

struct MarketData {
    unsigned long record_circle;
    long exchange_time;  // hhmmssxxx
    long timestamp_s;    // local receive time, UTC epoch seconds
    long timestamp_ns;   // its nanosecond part
    char instrument_id[16];
    double last_price;
    char trading_day[12];
    char exchange_id[8];
    double open_price, highest_price, lowest_price, pre_close_price, volume, amount;
    double close_price, settlement_price, pre_settlement_price, open_interest, average_price;
    double ask_price[10], ask_volume[10], bid_price[10], bid_volume[10];
    double average_ask_price, average_bid_price, total_ask_volume, total_bid_volume;
    char update_time[10];
    int milli_seconds;
    double upper_limit_price, lower_limit_price, iopv, turn_num;
};
static_assert(sizeof(MarketData) == 568, "MarketData 568 B");
static_assert(offsetof(MarketData, instrument_id) == 32, "instrument_id @32");
static_assert(offsetof(MarketData, last_price) == 48, "last_price @48");
static_assert(offsetof(MarketData, ask_price) == 168, "ask_price @168");
static_assert(offsetof(MarketData, ask_volume) == 248, "ask_volume @248");
static_assert(offsetof(MarketData, bid_price) == 328, "bid_price @328");
static_assert(offsetof(MarketData, bid_volume) == 408, "bid_volume @408");
static_assert(offsetof(MarketData, upper_limit_price) == 536, "upper_limit_price @536");

struct OrderExtra {
    uint64_t code, localtime, exchange_time;
    int64_t order;  // SZ: appl seq num (the key); SH: not the key
    double price;
    uint32_t volumn;
    int32_t channel_no;
    char order_kind;     // SH 'A' add / 'D' delete; SZ '1' market / '2' limit / 'U' best-own
    char function_code;  // 'B' buy / 'S' sell
    char instrument_id[16];
    char trading_day[12];
    int64_t order_no;   // SH: the original order number (the key trades refer to)
    int64_t biz_index;  // SH: business index (the sequence)
};
struct TradeExtra {
    uint64_t code, localtime, exchange_time;
    int64_t ask_order, bid_order;
    double price;
    uint64_t amount;
    uint32_t volumn;
    int32_t channel_no;
    int32_t index;  // trade number (SZ appl seq num)
    char bs_flag;   // 'B' / 'S' / 'N' (auction: no aggressor)
    char function_code;  // SH 'F'; SZ 'F' fill / 'C' cancel
    bool is_szse;
    char instrument_id[16];
    char trading_day[12];
    char order_kind;
    int64_t biz_index;  // SH only
};
struct OTExtra {
    uint32_t type;
    union {
        OrderExtra order;
        TradeExtra trade;
    };
};
static_assert(sizeof(OrderExtra) == 96, "OrderExtra 96 B");
static_assert(sizeof(TradeExtra) == 112, "TransactionExtra 112 B");
static_assert(offsetof(OTExtra, order) == 8, "union @8");
static_assert(sizeof(OTExtra) == 120, "OrderTransactionExtra 120 B");

constexpr int16_t mkt_sse = 3553, mkt_szse = 3554;  // lake.py's SSE / SZSE

struct mapped_ring {
    const char* base = nullptr;
    size_t n = 0;
    const ring_header* h = nullptr;
    explicit mapped_ring(const char* path) {
        int fd = ::open(path, O_RDONLY);
        if (fd < 0) throw std::runtime_error(std::string("cannot open ") + path);
        struct stat st {};
        ::fstat(fd, &st);
        n = static_cast<size_t>(st.st_size);
        void* p = ::mmap(nullptr, n, PROT_READ, MAP_SHARED, fd, 0);
        ::close(fd);
        if (p == MAP_FAILED) throw std::runtime_error(std::string("cannot mmap ") + path);
        base = static_cast<const char*>(p);
        h = reinterpret_cast<const ring_header*>(base);
    }
    ~mapped_ring() { ::munmap(const_cast<char*>(base), n); }
    // every record still in the ring, oldest first
    template <class F>
    void each(F&& f) const {
        const uint64_t cap = h->mask + 1, tail = h->tail_index, oldest = tail > cap ? tail - cap : 0;
        const char* data = base + sizeof(ring_header);
        for (uint64_t i = oldest; i < tail; ++i) f(data + (i & h->mask) * h->each_size, i);
    }
};

double sod(int64_t ns) { return std::fmod(static_cast<double>(ns) / 1e9 + 28800.0, 86400.0); }  // lake.py sod()
double tc(double l) { return l <= 41400 ? l - 34200 : (l < 46800 ? 7200.0 : l - 46800 + 7200); }  // dcp_build.tc
double hms(int64_t x) {  // hhmmssxxx -> seconds of day
    const int64_t ms = x % 1000, s = (x / 1000) % 100, m = (x / 100000) % 100, hh = x / 10000000;
    return static_cast<double>(hh * 3600 + m * 60 + s) + static_cast<double>(ms) / 1000.0;
}
// The exchange second of day of an ORDER / TRADE record as PM holds it: PM's rec+0x20 is an EPOCH double, D0 + ms / 1000 with
// D0 = the trading day's 00:00 China time, so the time of day is rounded to an epoch's ulp (2.4e-7 s) before the clock is
// taken (PM's runtime, 1204: bit-equal on every order / trade record probed). The value returned is fmod(epoch, 86400) + 8 h,
// i.e. the same second of day carrying that rounding, so that s - 34200 equals PM's clock bit for bit. Snapshot records
// hold the exact ms / 1000 clock in PM and keep hms().
double hms_epoch(int64_t local_ns, int64_t x) {
    const int64_t ms = x % 1000, sec = (x / 1000) % 100, mn = (x / 100000) % 100, hh = x / 10000000;
    const int64_t ms_of_day = (hh * 3600 + mn * 60 + sec) * 1000 + ms;
    const int64_t d0 = ((local_ns / 1000000000 + 28800) / 86400) * 86400 - 28800;  // 00:00 China time of the record's day
    const double e = static_cast<double>(d0) + static_cast<double>(ms_of_day) / 1000.0;
    double v = std::fmod(e, 86400.0) + 28800.0;
    if (v >= 86400.0) v -= 86400.0;
    return v;
}
int sid_of(const char* inst) {  // "600000.SH" -> 600000
    int v = 0;
    for (int i = 0; i < 6; ++i) {
        if (inst[i] < '0' || inst[i] > '9') return -1;
        v = v * 10 + (inst[i] - '0');
    }
    return v;
}
int16_t mkt_of(const char* inst) {
    const char* dot = static_cast<const char*>(std::memchr(inst, '.', 16));
    if (!dot) return 0;
    if (dot[1] == 'S' && dot[2] == 'H') return mkt_sse;
    if (dot[1] == 'S' && dot[2] == 'Z') return mkt_szse;
    return 0;
}
int amt_key(int sid, int16_t mkt) { return sid * 10 + (mkt == mkt_sse ? 1 : mkt == mkt_szse ? 2 : 0); }  // code + market: 000300.SH != 000300.SZ
bool is_index(int sid, int16_t mkt) { return (mkt == mkt_sse && sid < 1000) || (mkt == mkt_szse && sid >= 399000 && sid < 400000); }

struct ev_key {
    eng::event e;
    int64_t ls;    // local receive ns
    double sq;     // exchange sequence (SH biz_index, SZ appl seq) for ties
    int64_t lvl;   // row in the levels buffer (-1 = none)
};

}  // namespace

int main(int argc, char** argv) {
    const char *md = nullptr, *ot = nullptr, *sids_path = nullptr, *ev_out = nullptr, *lv_out = nullptr;
    double stop = 54150.0;
    int index_code = 399300;
    // ZZFB slot 6 index amounts, keyed by code AND market (amt_key): CSI 300 / CSI 500 SZ copies (r246) + the SH CSI 300;
    // --index-amt takes Wind codes with their suffix ("399300.SZ,000300.SH"), "" disables
    std::unordered_set<int> amt_codes = {amt_key(399300, mkt_szse), amt_key(399905, mkt_szse), amt_key(300, mkt_sse)};
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string k = argv[i];
        if (k == "--md") md = argv[i + 1];
        else if (k == "--ot") ot = argv[i + 1];
        else if (k == "--sids") sids_path = argv[i + 1];
        else if (k == "--stop") stop = std::atof(argv[i + 1]);
        else if (k == "--events") ev_out = argv[i + 1];
        else if (k == "--levels") lv_out = argv[i + 1];
        else if (k == "--index") index_code = std::atoi(argv[i + 1]);
        else if (k == "--index-amt") {  // comma list of SZ index codes whose cumulative amount goes into kind-4 events
            amt_codes.clear();
            const std::string s = argv[i + 1];
            for (std::size_t p = 0; p < s.size();) {
                std::size_t q = s.find(',', p);
                if (q == std::string::npos) q = s.size();
                if (q > p) {
                    const std::string c = s.substr(p, q - p);
                    const int16_t m = mkt_of(c.c_str());
                    if (c.size() != 9 || sid_of(c.c_str()) < 0 || m == 0) {
                        std::fprintf(stderr, "--index-amt %s: need a Wind code with its suffix, e.g. 399300.SZ / 000300.SH\n", c.c_str());
                        return 2;
                    }
                    amt_codes.insert(amt_key(sid_of(c.c_str()), m));
                }
                p = q + 1;
            }
        }
    }
    if (!md || !ot || !sids_path || !ev_out || !lv_out) {
        std::fprintf(stderr, "usage: ring_export --md F --ot F --sids F --stop S --events F --levels F [--index 399300] [--index-amt 399300.SZ,399905.SZ,000300.SH]\n");
        return 2;
    }
    std::unordered_set<int> want;
    {
        std::ifstream f(sids_path);
        for (int s; f >> s;) want.insert(s);
    }
    std::vector<ev_key> evs;
    std::vector<std::array<double, 42>> levels;
    std::vector<std::pair<int64_t, std::pair<double, double>>> index_ticks;  // (local ns, (exchange s, level)) of the index
    struct amt_tick {
        int64_t ls;
        double s, amount, last;  // last: the index level (PM index record rec+0x30, QTAPI_LAYOUT.md)
        int code;
        int16_t mkt;
    };
    std::vector<amt_tick> amt_ticks;  // amt_codes records: cumulative amount (PM rec+0x30)
    long n_md = 0, n_ot = 0, skipped_type = 0, no_mkt = 0;
    std::unordered_set<int> amt_sids;  // the bare codes of amt_codes, for the cheap prefilter only
    for (int k : amt_codes) amt_sids.insert(k / 10);

    {  // L2 snapshots (+ the index)
        mapped_ring r(md);
        const uint32_t ty = static_cast<uint32_t>(r.h->type);
        if (!(ty == t_market_data || ty == t_md_extra || ty == t_md_qts || ty == t_md_datayes) || r.h->each_size < sizeof(MarketData)) {
            std::fprintf(stderr, "%s: ring type %u each_size %llu is not a MarketData ring\n", md, ty, (unsigned long long)r.h->each_size);
            return 1;
        }
        r.each([&](const char* p, uint64_t) {
            ++n_md;
            const char* inst = p + offsetof(MarketData, instrument_id);  // filter on the code before copying the record
            const int sid0 = sid_of(inst);
            if (sid0 != index_code && !amt_sids.count(sid0) && !want.count(sid0)) return;
            MarketData m;
            std::memcpy(&m, p, sizeof m);  // the base prefix of any MarketData variant
            const int sid = sid_of(m.instrument_id);
            const int16_t mkt = mkt_of(m.instrument_id);
            if (mkt == 0) {  // no .SH / .SZ suffix: index or stock cannot be told apart (000001 is both), never guess
                ++no_mkt;
                return;
            }
            const int64_t ls = static_cast<int64_t>(m.timestamp_s) * 1000000000LL + m.timestamp_ns;
            const double lsod = sod(ls);
            if (!(lsod <= stop)) return;
            const bool amt = amt_codes.count(amt_key(sid, mkt)) > 0, lvl = mkt == mkt_szse && sid == index_code;
            if (amt || lvl) {
                if (amt && (m.amount > 0 || m.last_price > 0))
                    amt_ticks.push_back({ls, hms(m.exchange_time), m.amount, m.last_price, sid, mkt});
                if (lvl && m.last_price > 0) index_ticks.push_back({ls, {hms(m.exchange_time), m.last_price}});
                return;
            }
            if (sid < 0 || is_index(sid, mkt) || !want.count(sid)) return;
            ev_key k{};
            k.e.sid = sid;
            k.e.mkt = mkt;
            k.e.kind = 0;
            k.e.t = tc(lsod);
            k.e.s = hms(m.exchange_time);
            k.e.lsod = lsod;
            k.e.price = m.last_price;
            const double f[9] = {m.bid_price[0], m.ask_price[0], m.highest_price, m.lowest_price, m.open_price, m.pre_close_price,
                                 m.amount, m.bid_volume[0], m.ask_volume[0]};
            for (int i = 0; i < 9; ++i) k.e.f[i] = f[i];
            std::array<double, 42> lv{};
            for (int i = 0; i < 10; ++i) {
                lv[i] = m.ask_price[i];
                lv[10 + i] = m.bid_price[i];
                lv[20 + i] = m.ask_volume[i];
                lv[30 + i] = m.bid_volume[i];
            }
            lv[40] = m.volume;  // cumulative qty (PM rec+0x28)
            lv[41] = m.amount;  // cumulative amount (PM rec+0x30)
            k.lvl = static_cast<int64_t>(levels.size());
            levels.push_back(lv);
            k.ls = ls;
            k.sq = 0;
            evs.push_back(k);
        });
    }
    {  // L3 orders / trades / cancels
        mapped_ring r(ot);
        if (r.h->each_size != sizeof(OTExtra)) {
            std::fprintf(stderr, "%s: each_size %llu != 120 (OrderTransactionExtra)\n", ot, (unsigned long long)r.h->each_size);
            return 1;
        }
        r.each([&](const char* p, uint64_t) {
            ++n_ot;
            uint32_t ty;  // filter on the instrument string before copying (the integer `code` field is not relied on)
            std::memcpy(&ty, p, 4);
            const size_t io = offsetof(OTExtra, order) + (ty == t_order_extra ? offsetof(OrderExtra, instrument_id)
                                                          : ty == t_trade_extra ? offsetof(TradeExtra, instrument_id) : 0);
            if (io > offsetof(OTExtra, order) && !want.count(sid_of(p + io))) return;
            OTExtra x;
            std::memcpy(&x, p, sizeof x);
            ev_key k{};
            k.lvl = -1;
            for (double& v : k.e.f) v = 0.0;
            k.e.f[9] = std::nan("");
            if (x.type == t_order_extra) {
                const OrderExtra& o = x.order;
                const int sid = sid_of(o.instrument_id);
                const int16_t mkt = mkt_of(o.instrument_id);
                if (sid < 0 || !want.count(sid)) return;
                const int64_t ls = static_cast<int64_t>(o.localtime);
                const double lsod = sod(ls);
                if (!(lsod <= stop)) return;
                const double side = o.function_code == 'B' ? 1.0 : o.function_code == 'S' ? -1.0 : 0.0;
                k.e.sid = sid;
                k.e.mkt = mkt;
                k.e.kind = 2;
                k.e.t = tc(lsod);
                k.e.s = hms_epoch(ls, static_cast<int64_t>(o.exchange_time));
                k.e.lsod = lsod;
                k.e.price = o.price;
                k.e.f[0] = o.volumn;
                k.e.f[1] = side;
                if (mkt == mkt_sse) {  // add / delete, keyed by the original order number
                    if (o.order_kind != 'A' && o.order_kind != 'D') return;
                    k.e.f[2] = static_cast<double>(o.order_no);
                    k.e.f[3] = o.order_kind == 'A' ? 1.0 : 2.0;
                    k.sq = static_cast<double>(o.biz_index);
                } else {  // SZ: always an add; ordType 1 market / 2 limit / U best-own
                    k.e.f[2] = static_cast<double>(o.order);
                    k.e.f[3] = 1.0;
                    k.e.f[4] = o.order_kind == '1' ? 1.0 : o.order_kind == '2' ? 2.0 : o.order_kind == 'U' ? 3.0 : 0.0;
                    k.sq = static_cast<double>(o.order);
                }
                k.ls = ls;
                evs.push_back(k);
            } else if (x.type == t_trade_extra) {
                const TradeExtra& t = x.trade;
                const int sid = sid_of(t.instrument_id);
                const int16_t mkt = mkt_of(t.instrument_id);
                if (sid < 0 || !want.count(sid)) return;
                const int64_t ls = static_cast<int64_t>(t.localtime);
                const double lsod = sod(ls);
                if (!(lsod <= stop)) return;
                k.e.sid = sid;
                k.e.mkt = mkt;
                k.e.t = tc(lsod);
                k.e.s = hms_epoch(ls, static_cast<int64_t>(t.exchange_time));
                k.e.lsod = lsod;
                if (mkt == mkt_szse && t.function_code == 'C') {  // SZ cancel: the cancelled order's number
                    k.e.kind = 3;
                    k.e.price = 0.0;
                    k.e.f[0] = t.volumn;
                    k.e.f[1] = t.bid_order != 0 ? 1.0 : -1.0;  // the cancelled order's side (ZZBO slot 4)
                    k.e.f[2] = static_cast<double>(t.bid_order != 0 ? t.bid_order : t.ask_order);
                    k.sq = t.index;
                } else {
                    k.e.kind = 1;
                    k.e.price = t.price;
                    k.e.f[0] = t.volumn;
                    if (mkt == mkt_sse)  // flag; an unflagged (auction) trade takes the later order's side
                        k.e.f[1] = t.bs_flag == 'B' ? 1.0 : t.bs_flag == 'S' ? -1.0 : (t.bid_order > t.ask_order ? 1.0 : -1.0);
                    else  // SZ: the leg with the larger appl seq num is the aggressor
                        k.e.f[1] = t.bid_order > t.ask_order ? 1.0 : -1.0;
                    k.e.f[2] = static_cast<double>(t.bid_order);
                    k.e.f[3] = static_cast<double>(t.ask_order);
                    k.sq = mkt == mkt_sse ? static_cast<double>(t.biz_index) : t.index;
                }
                k.ls = ls;
                evs.push_back(k);
            } else {
                ++skipped_type;
            }
        });
    }
    // the index snapshots, into every wanted stock's stream (kind 4, as lake.py)
    for (int sid : want)
        for (const auto& [ls, sp] : index_ticks) {
            ev_key k{};
            k.lvl = -1;
            k.e.sid = sid;
            k.e.mkt = mkt_szse;
            k.e.kind = 4;
            const double lsod = sod(ls);
            k.e.t = tc(lsod);
            k.e.s = sp.first;
            k.e.lsod = lsod;
            k.e.price = sp.second;
            for (double& v : k.e.f) v = 0.0;
            k.e.f[9] = std::nan("");
            k.ls = ls;
            evs.push_back(k);
        }
    // index amounts (ZZFB slot 6): separate kind-4 records with price 0 (no level), f[0] = amount, f[1] = the index code,
    // f[3] = its market (1 SH, 2 SZ: the code alone is ambiguous)
    for (int sid : want)
        for (const auto& a : amt_ticks) {
            ev_key k{};
            k.lvl = -1;
            k.e.sid = sid;
            k.e.mkt = mkt_szse;
            k.e.kind = 4;
            const double lsod = sod(a.ls);
            k.e.t = tc(lsod);
            k.e.s = a.s;
            k.e.lsod = lsod;
            k.e.price = 0.0;
            for (double& v : k.e.f) v = 0.0;
            k.e.f[0] = a.amount;
            k.e.f[1] = a.code;
            k.e.f[2] = a.last;
            k.e.f[3] = a.mkt == mkt_sse ? 1.0 : 2.0;
            k.e.f[9] = std::nan("");
            k.ls = a.ls;
            evs.push_back(k);
        }
    // A snapshot and an L3 record with the SAME receive ns (1204: SH 61 of 973,853 snapshots, SZ 73 of 549,023). PM's
    // reader hands the L3 record over first (probe, 000988 1204 10:11:39.326486765: order 13366304 entered the book before
    // the snapshot's slot 5; of 13 snapshot / tick pairs within 20 us that day the order is the stamp order, and the one
    // exact tie goes to the tick). One such tie leaves the families with memory off for the rest of the stock's day.
    // So the snapshot sorts after the L3 records of its ns (still before an index record). Graded 2026-12-09: 1204
    // 198 / 185 -> 203 / 193 (zzow2, zzbo.a / .c, zzba, zzcb to 1.000, zzro.e, zzro2.c to .9998+), 1208 195 / 144 -> 200 / 148,
    // no column down, a lake-built day (no ties) unchanged. CRUCIBLE_TIE=snap restores kind order, the snapshot first.
    // No two L3 records of one stock share a receive ns (1204: 0 of 69.3M), so nothing else can tie.
    // probe CRUCIBLE_L3_SHIFT=<sh_ms>,<sz_ms>: the L3 records' (trade / order / cancel) receive stamp is moved by that many ms
    // (signed; + = later) for the merge only; every clock the engine reads is unchanged, so only the order between the L3 and the
    // snapshot / index streams moves (a per-exchange feed lag between PM's capture and ours)
    if (const char* e = std::getenv("CRUCIBLE_L3_SHIFT"); e && *e) {
        const char* c = std::strchr(e, ',');
        const int64_t d_sh = static_cast<int64_t>(std::atof(e) * 1e6), d_sz = c ? static_cast<int64_t>(std::atof(c + 1) * 1e6) : 0;
        std::size_t n = 0;
        for (auto& k : evs)
            if (k.e.kind >= 1 && k.e.kind <= 3) {
                const int64_t d = k.e.mkt == mkt_sse ? d_sh : k.e.mkt == mkt_szse ? d_sz : 0;
                if (d != 0) k.ls += d, ++n;
            }
        std::fprintf(stderr, "CRUCIBLE_L3_SHIFT %s: %zu L3 records shifted\n", e, n);
    }
    static const bool tick_first = [] { const char* e = std::getenv("CRUCIBLE_TIE"); return !(e && std::string(e) == "snap"); }();
    // probe CRUCIBLE_SZ_TIE=seq: SZ trade / order / cancel records of one stock with the SAME receive ns go in ApplSeqNum order,
    // not kind order (300394 1209 34342.1389: trade 2422683 sorted before its own order 2422682, so the order's arrival cross took
    // the 100 shares its fill had already taken; the bid queue stayed 100 short until zzbo's bin push)
    // CRUCIBLE_SZ_TIE=all: SH trade / order records (biz_index) too. Ties only ever compare records of one stock (sid sorts
    // first), i.e. one channel, so the sequence numbers are comparable
    static const int sz_seq = [] {
        const char* e = std::getenv("CRUCIBLE_SZ_TIE");
        const std::string v(e ? e : "");
        return v == "seq" ? 1 : v == "all" ? 2 : 0;
    }();
    std::stable_sort(evs.begin(), evs.end(), [](const ev_key& a, const ev_key& b) {
        if (a.e.sid != b.e.sid) return a.e.sid < b.e.sid;
        if (a.ls != b.ls) return a.ls < b.ls;
        if (sz_seq && a.e.mkt == b.e.mkt && (a.e.mkt == mkt_szse || (sz_seq == 2 && a.e.mkt == mkt_sse)) && a.e.kind >= 1 &&
            a.e.kind <= 3 && b.e.kind >= 1 && b.e.kind <= 3 && a.sq != b.sq)
            return a.sq < b.sq;
        if (tick_first) {  // rank: trade 1, order 2, cancel 3, snapshot 3.5, index 4
            const int ra = a.e.kind == 0 ? 7 : a.e.kind * 2, rb = b.e.kind == 0 ? 7 : b.e.kind * 2;
            if (ra != rb) return ra < rb;
        }
        if (a.e.kind != b.e.kind) return a.e.kind < b.e.kind;
        if (a.sq != b.sq) return a.sq < b.sq;
        return a.e.s < b.e.s;
    });
    // A run of consecutive SH L3 records of one stock with the same exchange time is put back in biz_index order: the receive
    // ns can reverse two fills of one sweep (688396 1204), and the book then drops an order the sweep already filled. 7 days with
    // the drop erase: -27.7k misses, golden clean. CRUCIBLE_SH_SEQ=0 turns it off.
    if (const char* e = std::getenv("CRUCIBLE_SH_SEQ"); !(e && *e == '0')) {
        auto l3 = [](const ev_key& k) { return k.e.mkt == mkt_sse && (k.e.kind == 1 || k.e.kind == 2); };
        std::size_t moved = 0;
        for (std::size_t i = 0; i < evs.size();) {
            std::size_t j = i + 1;
            if (l3(evs[i]))
                while (j < evs.size() && l3(evs[j]) && evs[j].e.sid == evs[i].e.sid && evs[j].e.s == evs[i].e.s) ++j;
            if (j - i > 1 && !std::is_sorted(evs.begin() + i, evs.begin() + j, [](const ev_key& a, const ev_key& b) { return a.sq < b.sq; })) {
                std::stable_sort(evs.begin() + i, evs.begin() + j, [](const ev_key& a, const ev_key& b) { return a.sq < b.sq; });
                ++moved;
            }
            i = j;
        }
        std::fprintf(stderr, "SH runs put in biz_index order: %zu\n", moved);
    }
    // probe CRUCIBLE_SNAP_HOLD=<ms>,<sh|sz|all>[,first][,clk]: a snapshot stamped second X moves after the stock's L3 records with exch
    // time < X+1 that arrive within <ms> after it (not past the next snapshot); it keeps its own clocks (,clk: takes the last
    // passed record's -- that shifts every Ema and broke whole days, grid 2026-12-12). 601916 1209 09:34:59
    // and 601698 1207 09:39:59: PM's book-derived columns hold an order that arrives 131 / 179 ms after the snapshot (relay,
    // 2026-12-12). Default market sh.
    if (const char* e = std::getenv("CRUCIBLE_SNAP_HOLD"); e && *e) {
        const std::string spec(e);
        const std::size_t cm = spec.find(',');
        const int64_t hold_ns = static_cast<int64_t>(std::atof(spec.substr(0, cm).c_str()) * 1e6);
        std::string mk = cm == std::string::npos ? "sh" : spec.substr(cm + 1);
        // further tokens: first = stop at the first L3 record with exch >= X+1 (<ms> only caps); clk = take the clocks
        const bool first = mk.find(",first") != std::string::npos, clk = mk.find(",clk") != std::string::npos;
        // ",open": only the snapshot stamped 09:30:00 is held (PM's open row counts records arriving 0.4-1.5 s after it: zzor,
        // zzyj; 601788 1204)
        const bool open_only = mk.find(",open") != std::string::npos;
        if (const std::size_t c2 = mk.find(','); c2 != std::string::npos) mk = mk.substr(0, c2);
        auto in_mkt = [&](int16_t m) { return mk == "all" || (mk == "sh" && m == mkt_sse) || (mk == "sz" && m == mkt_szse); };
        std::size_t held = 0, passed = 0;
        for (std::size_t i = 0; i < evs.size(); ++i) {
            if (evs[i].e.kind != 0 || !in_mkt(evs[i].e.mkt)) continue;
            if (open_only && std::floor(evs[i].e.s) != 34200.0) continue;
            const double x1 = std::floor(evs[i].e.s) + 1.0;
            std::size_t last = i;
            for (std::size_t j = i + 1; j < evs.size() && evs[j].e.sid == evs[i].e.sid && evs[j].ls <= evs[i].ls + hold_ns; ++j) {
                if (evs[j].e.kind == 0) break;
                if (evs[j].e.kind >= 1 && evs[j].e.kind <= 3) {
                    if (evs[j].e.s < x1) last = j;
                    else if (first) break;
                }
            }
            if (last == i) continue;
            passed += last - i;
            std::rotate(evs.begin() + static_cast<std::ptrdiff_t>(i), evs.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                        evs.begin() + static_cast<std::ptrdiff_t>(last) + 1);
            if (clk) {  // the snapshot, now after the records it waited for, takes their clocks
                ev_key& sn = evs[last];
                sn.ls = evs[last - 1].ls;
                sn.e.t = evs[last - 1].e.t;
                sn.e.lsod = evs[last - 1].e.lsod;
            }
            ++held;
            i = last;
        }
        std::fprintf(stderr, "CRUCIBLE_SNAP_HOLD %s: %zu snapshots held past %zu records\n", spec.c_str(), held, passed);
    }
    // levels rows in event order (f[9] = row), as lake.py writes them
    std::vector<std::array<double, 42>> lv_out_rows;
    lv_out_rows.reserve(levels.size());
    for (auto& k : evs)
        if (k.e.kind == 0) {
            k.e.f[9] = static_cast<double>(lv_out_rows.size());
            lv_out_rows.push_back(levels[static_cast<size_t>(k.lvl)]);
        }
    {
        std::ofstream f(ev_out, std::ios::binary);
        eng::file_header h{};
        std::memcpy(h.magic, eng::magic, 8);
        h.n_events = evs.size();
        f.write(reinterpret_cast<const char*>(&h), sizeof h);
        for (const auto& k : evs) f.write(reinterpret_cast<const char*>(&k.e), sizeof k.e);
    }
    {
        std::ofstream f(lv_out, std::ios::binary);
        const uint64_t n = lv_out_rows.size();
        f.write("CRULV002", 8);
        f.write(reinterpret_cast<const char*>(&n), 8);
        for (const auto& r : lv_out_rows) f.write(reinterpret_cast<const char*>(r.data()), sizeof r);
    }
    std::printf("ring_export: %ld L2 records, %ld L3 records (%ld of other types), %zu index snapshots; %zu events for %zu stocks, "
                "%zu level rows\n", n_md, n_ot, skipped_type, index_ticks.size(), evs.size(), want.size(), lv_out_rows.size());
    std::printf("ring_export: index amount records %zu", amt_ticks.size());
    for (int k : amt_codes) {
        std::size_t c = 0;
        for (const auto& a : amt_ticks) c += amt_key(a.code, a.mkt) == k;
        std::printf(" | %06d.%s %zu", k / 10, k % 10 == 1 ? "SH" : "SZ", c);
    }
    std::printf("\n");
    if (no_mkt) std::printf("ring_export: WARNING %ld wanted-code L2 records without a .SH / .SZ suffix skipped\n", no_mkt);
    return 0;
}
