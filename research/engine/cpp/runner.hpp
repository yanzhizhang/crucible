// The engine as a reusable type: the input readers, one --marks / --rows row (mark_values), the shared read-only context
// of a run (engine_ctx: options, rules, seeds, tables, column map, env knobs read once) and one stock's event loop
// (stock_runner: construct = seeding, feed = one event, finish = the tail). main.cpp (the batch binary) and capi.cpp (the
// shared library behind research/engine/pyengine.py) are both built on it; each is one translation unit.
// The key lists (seed_keys, sod_keys, the tables, pm_alias, held_idx, the rule indices) are process globals and several
// env knobs are read once into statics: one engine_ctx per process.
#pragma once

#include <unordered_set>
#include <algorithm>
#include <cstdlib>
#include <array>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "event.hpp"
#include "rules.hpp"
#include "inline_grade.hpp"
#include "param_check.hpp"
#include "hostinfo.hpp"
#include "knobs.hpp"

namespace eng {

// prev.bin: 16-byte header "CRUPV001" + count, then (sid, rule index, sum, wgt) records.
struct prev_record {
    std::int32_t sid, rule;
    double sum, wgt;
};
static_assert(sizeof(prev_record) == 24, "prev record layout");

struct mapped {
    const char* p = nullptr;
    std::size_t n = 0;
    explicit mapped(const char* path) {
        int fd = ::open(path, O_RDONLY);
        if (fd < 0) throw std::runtime_error(std::string("cannot open ") + path);
        struct stat st {};
        ::fstat(fd, &st);
        n = static_cast<std::size_t>(st.st_size);
        p = static_cast<const char*>(::mmap(nullptr, n, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd, 0));
        ::close(fd);
        if (p == MAP_FAILED) throw std::runtime_error(std::string("cannot mmap ") + path);
    }
    ~mapped() { if (p) ::munmap(const_cast<char*>(p), n); }
};

// CRUCIBLE_BOOK_DUMP=<sid>:<exchange second of day>[,...]: at the first snapshot of that stock with exchange time >= the
// second, print our top 10 levels per side to stderr: BOOKDUMP sid exch_s local side k px qty count
template <class ST>
inline void book_dump(const ST& st, double s, double lsod) {
    static std::vector<std::pair<long, double>> want = [] {
        std::vector<std::pair<long, double>> o;
        const char* e = std::getenv("CRUCIBLE_BOOK_DUMP");
        for (const char* q = e; q && *q;) {
            char* end = nullptr;
            const long sid = std::strtol(q, &end, 10);
            if (!end || *end != ':') break;
            o.emplace_back(sid, std::strtod(end + 1, &end));
            q = end && *end == ',' ? end + 1 : nullptr;
        }
        return o;
    }();
    for (auto& w : want) {
        if (w.first != st.sid || !(s >= w.second)) continue;
        w.first = -1;  // once per entry
        for (int sd = 0; sd < 2; ++sd) {
            int k = 0;
            st.book.levels(sd == 0 ? hob::bid : hob::ask, 10, [&](double px, double qty, int cnt, const auto&) {
                std::fprintf(stderr, "BOOKDUMP %ld %.3f %.3f %s %d %.4f %.0f %d\n", static_cast<long>(st.sid), s, lsod, sd == 0 ? "bid" : "ask", k++, px, qty, cnt);
            });
        }
    }
}

inline std::vector<rule> read_rules(const char* path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error(std::string("cannot open ") + path);
    std::vector<rule> out;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string name, clock, what, seed;
        double half;
        if (!(std::getline(ss, name, '\t') && std::getline(ss, clock, '\t') && (ss >> half) && ss.ignore() && std::getline(ss, what, '\t') && (ss >> seed)))
            throw std::runtime_error("bad rules line: " + line);
        out.push_back(make_rule(name, clock, half, what, seed));
    }
    return out;
}

inline std::unordered_map<std::int32_t, std::vector<prev_record>> read_prev(const char* path) {
    std::unordered_map<std::int32_t, std::vector<prev_record>> out;
    if (!path) return out;
    mapped m(path);
    if (m.n < 16 || std::memcmp(m.p, "CRUPV001", 8) != 0) throw std::runtime_error("bad prev.bin header");
    std::uint64_t n;
    std::memcpy(&n, m.p + 8, 8);
    auto* rec = reinterpret_cast<const prev_record*>(m.p + 16);
    for (std::uint64_t i = 0; i < n; ++i) out[rec[i].sid].push_back(rec[i]);
    return out;
}

// chan.bin: 16-byte header "CRUCH001" + count, then (sid, pad, high, low) records: the previous 3 days' channel (zzeg.c).
struct chan_record {
    std::int32_t sid, pad;
    double high, low;
};
static_assert(sizeof(chan_record) == 24, "chan record layout");

inline std::unordered_map<std::int32_t, chan_record> read_chan(const char* path) {
    std::unordered_map<std::int32_t, chan_record> out;
    if (!path) return out;
    mapped m(path);
    if (m.n < 16 || std::memcmp(m.p, "CRUCH001", 8) != 0) throw std::runtime_error("bad chan.bin header");
    std::uint64_t n;
    std::memcpy(&n, m.p + 8, 8);
    auto* rec = reinterpret_cast<const chan_record*>(m.p + 16);
    for (std::uint64_t i = 0; i < n; ++i) out[rec[i].sid] = rec[i];
    return out;
}

// band.bin: 16-byte header "CRUBD001" + count, then (sid, pad, upper, lower, dir) records: yesterday's zzxu band.
struct band_record {
    std::int32_t sid, pad;
    double upper, lower, dir;
};
static_assert(sizeof(band_record) == 32, "band record layout");

inline std::unordered_map<std::int32_t, band_record> read_band(const char* path) {
    std::unordered_map<std::int32_t, band_record> out;
    if (!path) return out;
    mapped m(path);
    if (m.n < 16 || std::memcmp(m.p, "CRUBD001", 8) != 0) throw std::runtime_error("bad band.bin header");
    std::uint64_t n;
    std::memcpy(&n, m.p + 8, 8);
    auto* rec = reinterpret_cast<const band_record*>(m.p + 16);
    for (std::uint64_t i = 0; i < n; ++i) out[rec[i].sid] = rec[i];
    return out;
}

// levels.bin: 16-byte header + count, then per snapshot 40 doubles (CRULV001) or 42 (CRULV002: + cumulative volume, amount).
struct levels_file {
    std::unique_ptr<mapped> m;
    const double* rows = nullptr;
    std::uint64_t n = 0, w = 40;
    explicit levels_file(const char* path) {
        if (!path) return;
        m = std::make_unique<mapped>(path);
        if (m->n >= 16 && std::memcmp(m->p, "CRULV002", 8) == 0) w = 42;
        else if (m->n < 16 || std::memcmp(m->p, "CRULV001", 8) != 0) throw std::runtime_error("bad levels.bin header");
        std::memcpy(&n, m->p + 8, 8);
        rows = reinterpret_cast<const double*>(m->p + 16);
    }
    const double* row(double idx) const {
        if (!rows || !(idx >= 0)) return nullptr;
        auto i = static_cast<std::uint64_t>(idx);
        return i < n ? rows + i * w : nullptr;
    }
};

// sod.bin (research/engine/sod.py): "CRUSD001", n_keys (u32), pad, keys length (u64), keys, n_sids (u64), then sid (i64) + values.
// Start-of-day constants under PM's output names; each is a --marks / --rows column, 0 before the open (slot 8), NaN for a missing stock.
inline std::vector<std::string> sod_keys;
inline std::unordered_map<std::int32_t, std::vector<double>> read_sod(const char* path) {
    std::unordered_map<std::int32_t, std::vector<double>> out;
    if (!path) return out;
    mapped m(path);
    if (m.n < 24 || std::memcmp(m.p, "CRUSD001", 8) != 0) throw std::runtime_error("bad sod.bin header");
    std::uint32_t nk;
    std::uint64_t kl, ns;
    std::memcpy(&nk, m.p + 8, 4);
    std::memcpy(&kl, m.p + 16, 8);
    std::istringstream ks(std::string(m.p + 24, kl));
    for (std::string x; std::getline(ks, x);) sod_keys.push_back(x);
    if (sod_keys.size() != nk) throw std::runtime_error("sod.bin key count");
    const char* p = m.p + 24 + kl;
    std::memcpy(&ns, p, 8);
    p += 8;
    if (m.n != static_cast<std::size_t>(p - m.p) + ns * (8 + 8 * nk)) throw std::runtime_error("sod.bin size");
    for (std::uint64_t i = 0; i < ns; ++i, p += 8 + 8 * nk) {
        std::int64_t sid;
        std::memcpy(&sid, p, 8);
        std::vector<double> v(nk);
        std::memcpy(v.data(), p + 8, 8 * nk);
        out[static_cast<std::int32_t>(sid)] = std::move(v);
    }
    return out;
}

// tab.bin (sod.py write_tables): prior-day time tables, installed as the global eng::tables() before the stocks run.
inline void read_tables(const char* path) {
    if (!path) return;
    mapped m(path);
    if (m.n < 16 || std::memcmp(m.p, "CRUTB001", 8) != 0) throw std::runtime_error("bad tab.bin header");
    const char* p = m.p + 8;
    auto u64 = [&] { std::uint64_t v; std::memcpy(&v, p, 8); p += 8; return v; };
    auto u32 = [&] { std::uint32_t v; std::memcpy(&v, p, 4); p += 4; return v; };
    auto str = [&] { const auto n = u64(); std::string s(p, n); p += n; return s; };
    auto& ts = tables_mut();
    for (std::uint64_t k = u64(); k > 0; --k) {
        day_table t;
        t.name = str();
        const auto nr = u32(), nf = u32();
        t.lab.resize(nr);
        std::memcpy(t.lab.data(), p, 8 * nr);
        p += 8 * nr;
        std::istringstream fs(str());
        for (std::string x; std::getline(fs, x);) t.fields.push_back(x);
        if (t.fields.size() != nf) throw std::runtime_error("tab.bin field count");
        for (std::uint64_t n = u64(); n > 0; --n) {
            std::int64_t sid;
            std::memcpy(&sid, p, 8);
            std::vector<double> v(static_cast<std::size_t>(nr) * nf);
            std::memcpy(v.data(), p + 8, 8 * v.size());
            p += 8 + 8 * v.size();
            t.v[static_cast<std::int32_t>(sid)] = std::move(v);
        }
        ts.push_back(std::move(t));
    }
    if (static_cast<std::size_t>(p - m.p) != m.n) throw std::runtime_error("tab.bin size");
}

// seed.bin (run_cpp from --prev): yesterday's carried values the decoded families seed from, sod.bin's layout; keys -> seed_keys().
inline std::unordered_map<std::int32_t, std::vector<double>> read_seed(const char* path) {
    std::unordered_map<std::int32_t, std::vector<double>> out;
    if (!path) return out;
    mapped m(path);
    if (m.n < 24 || std::memcmp(m.p, "CRUSD001", 8) != 0) throw std::runtime_error("bad seed.bin header");
    std::uint32_t nk;
    std::uint64_t kl, ns;
    std::memcpy(&nk, m.p + 8, 4);
    std::memcpy(&kl, m.p + 16, 8);
    std::istringstream ks(std::string(m.p + 24, kl));
    for (std::string x; std::getline(ks, x);) seed_keys().push_back(x);
    const char* p = m.p + 24 + kl;
    std::memcpy(&ns, p, 8);
    p += 8;
    for (std::uint64_t i = 0; i < ns; ++i, p += 8 + 8 * nk) {
        std::int64_t sid;
        std::memcpy(&sid, p, 8);
        std::vector<double> v(nk);
        std::memcpy(v.data(), p + 8, 8 * nk);
        out[static_cast<std::int32_t>(sid)] = std::move(v);
    }
    return out;
}

// Per rule, the PM key a "<key>|<tag>" rule also dumps under: when it is the only rule with that base and no plain rule has it.
inline const std::vector<std::string>& pm_alias(const std::vector<rule>& rules) {
    static const std::vector<std::string> a = [&] {
        std::map<std::string, int> n;
        for (const auto& r : rules) ++n[r.name.substr(0, r.name.find('|'))];
        std::vector<std::string> out(rules.size());
        for (std::size_t i = 0; i < rules.size(); ++i) {
            auto bar = rules[i].name.find('|');
            if (bar != std::string::npos && n[rules[i].name.substr(0, bar)] == 1) out[i] = rules[i].name.substr(0, bar);
        }
        return out;
    }();
    return a;
}

// Stock::dump, under PM's key names: the averages, then each family's own keys.
// A decoded family that carries an Ema under a rule's name (zzpk.p, zzab2.r, zzeg.c.rEma, zzxu.p / a, zzmh.r) writes it
// itself (put_ema): that Ema is the one its outputs use, so the rule Ema of the same name is not written.
inline std::string dump(stock& st, const std::vector<rule>& rules) {
    std::string f;
    f.reserve(1 << 15);
    st.fams_dump(f);
    std::unordered_set<std::string> fam_keys;  // put() writes "key":value, -- the keys are the quoted names
    for (std::size_t i = 0; i < f.size();) {
        const std::size_t e = f.find('"', i + 1);
        fam_keys.emplace(f, i + 1, e - i - 1);
        i = f.find(',', e) + 1;
    }
    std::string o;
    o.reserve(1 << 16);
    o += '{';
    auto put_rule = [&](const std::string& nm, const ema& m) {
        if (fam_keys.count(nm + ".sum")) return;
        put(o, nm + ".sum", m.s);
        put(o, nm + ".wgt", m.w);
        if (m.has_t) put(o, nm + ".t", m.t);
    };
    for (std::size_t i = 0; i < rules.size(); ++i) {
        put_rule(rules[i].name, st.emas[i]);
        const std::string& pm = pm_alias(rules)[i];  // a lone tagged rule is also PM's own key
        if (!pm.empty()) put_rule(pm, st.emas[i]);
    }
    o += f;
    if (o.size() == 1) o += ' ';
    o.back() = '}';
    return o;
}

// CRUCIBLE_ROW_GRID (probe): 0 = every in-window snapshot is a scored row, 1 / 2 / 3 = one per 3-second bin of the local
// trading clock / the exchange clock / the local second of day
inline const bool row_dedup = [] { const char* e = std::getenv("CRUCIBLE_ROW_DEDUP"); return e && *e == '1'; }();
// improvement score_all (PM_QUIRKS.md #21) = CRUCIBLE_ROW_ALL=1: every in-window snapshot is a scored row
inline const bool row_all = [] { const char* e = std::getenv("CRUCIBLE_ROW_ALL"); return (e && *e == '1') || improve("score_all"); }();
inline const bool row_l1px = [] { const char* e = std::getenv("CRUCIBLE_ROW_L1PX"); return e && *e == '1'; }();
// CRUCIBLE_ROW_FORCE: (sid << 32 | exch sod in ms) of the snapshots to score besides the rule; read once, empty when unset
inline const std::unordered_set<std::int64_t>& row_force() {
    static const std::unordered_set<std::int64_t> s = [] {
        std::unordered_set<std::int64_t> o;
        const char* p = std::getenv("CRUCIBLE_ROW_FORCE");
        if (!p || !*p) return o;
        std::ifstream f(p);
        long long sid;
        double sod;
        while (f >> sid >> sod) o.insert((static_cast<std::int64_t>(sid) << 32) | static_cast<std::int64_t>(std::llround(sod * 1000.0)));
        return o;
    }();
    return s;
}
inline const int row_grid = [] {
    const char* e = std::getenv("CRUCIBLE_ROW_GRID");
    const std::string v(e ? e : "");
    return v == "local" ? 1 : v == "exch" ? 2 : v == "lsod" ? 3 : 0;
}();
inline int zzmh_rule = -1;  // index of zzmh.r in the rule table, set by mark_keys
inline int rix_ba_p = -1, rix_ba_r = -1, rix_eg = -1, rix_up_f = -1, rix_up_s = -1;  // rule indices the slot-7 outputs below read

inline double ema_mean(const stock& st, int i, double& w) {  // sum / wgt of rule i (0 with no weight); w = its weight
    if (i < 0) {
        w = 0;
        return 0.0;
    }
    const auto& e = st.emas[static_cast<std::size_t>(i)];
    w = e.w;
    return e.w != 0 ? e.s / e.w : 0.0;
}

// ZZBA slot 7 (docs/specs/ZZBA.md): A = zzba.p, B = zzba.r; B / A when both have weight and A > 0, else whichever has weight.
inline double zzba_out(const stock& st) {
    double wa, wb;
    const double a = ema_mean(st, rix_ba_p, wa), b = ema_mean(st, rix_ba_r, wb);
    if (wa != 0 && wb != 0) return a > 0 ? b / a : b;
    if (wa == 0 && wb != 0) return b;
    if (wb == 0 && wa != 0) return a;
    return 0.0;
}

// ZZEG slot 7 (docs/specs/ZZEG.md): families/zzeg_pm.hpp (PM slots 5 / 7).
inline double zzeg_out(const stock& st, double tm) { return std::get<zzeg_pm>(st.fams).out(tm); }

// ZZCB slot 7 (docs/specs/ZZCB.md): the zzcb.r mean, 0 with no weight.
inline double zzcb_out(const stock& st) {
    const auto& cb = std::get<decoded>(st.fams).cb;
    return cb.w != 0 ? cb.s / cb.w : 0.0;
}

// ZZUP slot 7 (docs/specs/ZZUP.md): one Ema mean over the other, 0 before the open or with a zero weight / mean.
// Guessed orientation: fast (zzup.pf) over slow (zzup.ps), the earlier fit; the spec's member order is not mapped yet.
inline double zzup_out(const stock& st, double tm) {
    if (!(tm > 0)) return 0.0;
    double wf, ws;
    const double f = ema_mean(st, rix_up_f, wf), sl = ema_mean(st, rix_up_s, ws);
    return (wf != 0 && ws != 0 && sl != 0) ? f / sl : 0.0;
}

// ZZMH's output comes from zzxu_pm::mh_out (PM's Ema, seeded from yesterday's .jz); the zzmh.r rule stays as state only.

// Order numbers ride in f[2..4] (lake.py): trade f2 buy / f3 sell order; order f2 own number, f3 1 add / 2 delete,
// f4 type 1 market / 2 limit / 3 best-own (0 = limit); cancel f2 the cancelled order. Number 0 = no book (catalog export).
inline void book_event(hob& b, const event& e) {
    const auto no = [](double x) { return std::isfinite(x) && x > 0 ? static_cast<std::int64_t>(x) : std::int64_t{0}; };  // NaN -> no book
    b.now_s = e.s;
    if (e.kind == 1) b.trade(no(e.f[2]), no(e.f[3]), e.price, e.f[0]);
    else if (e.kind == 3) b.cancel(no(e.f[2]), e.f[0], e.s);
    else if (e.kind == 2 && e.f[3] == 2) b.cancel(no(e.f[2]), e.f[0], e.s);
    else if (e.kind == 2 && e.f[3] == 1 && e.f[1] != 0) {
        const int type = e.f[4] == 1 ? hob::market : e.f[4] == 3 ? hob::best_own : hob::limit;
        b.add(no(e.f[2]), e.price, e.f[0], e.f[1] > 0, type, e.t, e.s, e.s >= 34200, e.lsod);  // the cross gate: exchange tod >= 09:30:00
    }
}

// Keys of one --marks row: each rule's value (sum / wgt), then the running scalars, then event counts from 09:30.
inline std::vector<std::string> mark_keys(const std::vector<rule>& rules) {
    std::vector<std::string> k;
    for (const auto& r : rules) k.push_back(r.name + ".sum");
    for (const char* x : {"zzpk.high", "zzvx.high", "zzxu.high", "zzpk.low", "zzvx.low", "zzxu.low", "zzpk.open", "zzxu.last", "zzxo.last",
                          "cdc.lp", "zzqj.v", "zzvm.c.v", "zzqj.tpv", "zzvm.c.tpv", "zzgh.nb", "zzgh.nb|vol", "zzgh.nb|cnt", "zzgh.nb|snappx",
                          "zzgh.nb|ord", "zzgh.nb|ordvol", "zzmh.hm", "zzgh.nsnap", "zzgh.ntrade", "zzgh.norder", "zzgh.ncancel",
                          "zzeg.c.high", "zzeg.c.low", "zzeg.c.span", "zzjb.b", "zzjb.a", "zzjb2.b", "zzjb.at", "zzhj.o1", "zzhj.o2", "zzhj.out1", "zzhj.out2", "zzhj"})
        k.emplace_back(x);
    for (const auto& nm : zzqf_terms()) {  // ZZQF slot-7 outputs the model reads: a, b, c1..c5 per configured term
        k.push_back(nm + ".a");
        k.push_back(nm + ".b");
        for (int i = 1; i <= zzqf_nc; ++i) k.push_back(nm + ".c" + std::to_string(i));
    }
    for (const auto& nm : outs::out_names()) k.push_back(nm);  // the decoded slot-7 outputs (families/outs.hpp)
    for (const auto& nm : zzro::out_names()) k.push_back(nm);  // book-based outputs (families/zzro.hpp)
    for (const auto& nm : zzag::out_names()) k.push_back(nm);
    for (const auto& nm : zzmo::out_names()) k.push_back(nm);
    for (const auto& nm : zzlf::out_names()) k.push_back(nm);
    for (const auto& nm : zzal::out_names()) k.push_back(nm);
    for (const auto& nm : zzhi::out_names()) k.push_back(nm);
    for (const auto& nm : zzxu_pm::out_names()) k.push_back(nm);
    for (const auto& nm : zzyj::out_names()) k.push_back(nm);
    for (const auto& nm : zzjx::out_names()) k.push_back(nm);
    for (const char* x : {"zzgh.a", "zzgh.b", "zzgh2.a", "zzgh2.b"}) k.emplace_back(x);
    for (const auto& nm : zzdw::out_names()) k.push_back(nm);  // ZZDW (families/zzdw.hpp)
    k.emplace_back("zzxo");  // ZZXO slot 7 (families/zzxo.hpp)
    for (const auto& nm : zzie::out_names()) k.push_back(nm);  // ZZIE / ZZXC (families/zzie.hpp)
    for (const auto& nm : zzor::out_names()) k.push_back(nm);  // ZZOR (families/zzor.hpp)
    for (const auto& nm : zzrg::out_names()) k.push_back(nm);
    for (const auto& nm : zzbt::out_names()) k.push_back(nm);  // ZZBT (families/zzbt.hpp)
    for (const auto& nm : zzwa::out_names()) k.push_back(nm);  // ZZWA (families/zzwa.hpp)
    for (const auto& nm : zzri::out_names()) k.push_back(nm);  // ZZRI (families/zzri.hpp)
    for (const auto& nm : zzzl::out_names()) k.push_back(nm);  // ZZZL (families/zzzl.hpp)
    for (const auto& nm : zzko::out_names()) k.push_back(nm);  // ZZKO / ZZOW (families/zzko.hpp)
    for (const auto& nm : zzuc::out_names()) k.push_back(nm);  // ZZUC / ZZHX.d (families/zzuc.hpp)
    for (const auto& nm : zzbo::out_names()) k.push_back(nm);  // ZZBO (families/zzbo.hpp)
    for (const auto& nm : zzts::out_names()) k.push_back(nm);  // ZZTS (families/zzts.hpp)
    for (const auto& nm : zzfq::out_names()) k.push_back(nm);  // ZZFQ (families/zzfq.hpp)
    for (const auto& nm : zzef::out_names()) k.push_back(nm);  // ZZEF (families/zzef.hpp)
    for (const auto& nm : zzbs::out_names()) k.push_back(nm);  // ZZBS (families/zzbs.hpp)
    for (const auto& nm : zzso::out_names()) k.push_back(nm);  // ZZSO (families/zzso.hpp)
    for (const auto& nm : zzwf::out_names()) k.push_back(nm);  // ZZWF (families/zzwf.hpp)
    for (const auto& nm : zzoe::out_names()) k.push_back(nm);  // ZZOE (families/zzoe.hpp)
    for (const auto& nm : zzhk::out_names()) k.push_back(nm);  // ZZHK (families/zzhk.hpp)
    for (const auto& nm : zzyg::out_names()) k.push_back(nm);  // ZZYG / ZZQO.e (families/zzyg.hpp)
    for (const auto& nm : zzrb::out_names()) k.push_back(nm);  // ZZRB (families/zzrb.hpp)
    for (const auto& nm : zzxt::out_names()) k.push_back(nm);  // ZZXT (families/zzxt.hpp)
    for (const auto& nm : zzpz::out_names()) k.push_back(nm);  // ZZPZ (families/zzpz.hpp)
    for (const auto& nm : zzwj::out_names()) k.push_back(nm);  // ZZWJ (families/zzwj.hpp)
    for (const auto& nm : zzho::out_names()) k.push_back(nm);  // ZZHO (families/zzho.hpp)
    for (const auto& nm : zzop::out_names()) k.push_back(nm);  // ZZOP intraday a..g (families/zzop.hpp)
    for (const auto& nm : zzfb_pm::out_names()) k.push_back(nm);  // ZZFB a / b (families/zzfb_out.hpp)
    for (const auto& nm : zzeg2_pm::out_names()) k.push_back(nm);  // term zzeg2 (families/zzeg_pm.hpp)
    for (const auto& nm : zzvx_pm::out_names()) k.push_back(nm);  // ZZVX (families/zzvx_pm.hpp)
    for (const auto& nm : zzpk_pm::out_names()) k.push_back(nm);  // ZZPK intraday (families/zzpk_pm.hpp)
    for (const auto& nm : zzab_pm::out_names()) k.push_back(nm);  // ZZAB zzab / zzab2 (families/zzab_pm.hpp)
    for (const auto& nm : zzja::out_names()) k.push_back(nm);  // ZZJA (families/zzja.hpp)
    for (const auto& nm : zzsa_pm::out_names()) k.push_back(nm);  // ZZSA a / b (families/zzsa_pm.hpp)
  // ZZRG / ZZZS (families/zzrg.hpp)  // ZZGH slot 7 (families/zzgh.hpp)  // ZZJX / ZZSF (families/zzjx.hpp)  // ZZYJ / ZZLK (families/zzyj.hpp): book vs ZZUG band  // ZZXU as decoded (families/zzxu_pm.hpp)  // ZZHI / ZZPP (families/zzhi.hpp): book vs ZZVC / ZZQI  // ZZAL (families/zzal.hpp): book sizes vs yesterday's profile  // book order ages (families/zzag.hpp: ZZAG, ZZAA)
    zzmh_rule = -1;  // ZZMH slot 7 (docs/specs/ZZMH.md) reads the zzmh.r average
    for (std::size_t i = 0; i < rules.size(); ++i)
        if (rules[i].name == "zzmh.r") zzmh_rule = static_cast<int>(i);
    k.emplace_back("zzmh");
    for (std::size_t i = 0; i < rules.size(); ++i) {
        const auto& n = rules[i].name;
        const int ix = static_cast<int>(i);
        if (n == "zzba.p") rix_ba_p = ix;
        else if (n == "zzba.r") rix_ba_r = ix;
        else if (n == "zzeg.c.rEma|c0") rix_eg = ix;
        else if (n == "zzup.pf") rix_up_f = ix;
        else if (n == "zzup.ps") rix_up_s = ix;
    }
    for (const char* x : {"zzba", "zzeg", "zzcb", "zzup"}) k.emplace_back(x);  // slot-7 outputs on existing state
    k.emplace_back("idx.last");  // diagnostic: the latest index level seen (not a model column)
    for (const auto& s : sod_keys) k.push_back(s);  // start-of-day constants (--sod)
    for (const auto& nm : variants<zzlf>::out_names()) k.push_back(nm);  // CRUCIBLE_VARIANTS columns, last (families/variants.hpp)
    for (const auto& nm : variants<zzxt>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzho>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzwf>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzop>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzso>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzpz>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzwa>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzuc>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzbt>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzjx>::out_names()) k.push_back(nm);
    for (const auto& nm : variants<zzfq>::out_names()) k.push_back(nm);
    return k;
}

inline double ratio(const double* v) { return v[0] + v[1] ? (v[0] - v[1]) / (v[0] + v[1]) : qnan; }

// One --marks row in mark_keys order; cnt = events per kind with t >= 0.
// Families HELD until every guessed detail is confirmed from the asm (user, 2026-12-03: "no guesses, just facts"): their
// columns are NaN (= not built in the grade). Remove a stem here once its confirm-list items are read exactly.
inline const char* const held_families[] = {"zzqo", "zzoe", "zzso", "zzbs", "zzwf", "zzxt",
                                     // flagged guesses in older families (user 2026-12-03: "flagged guess till solved")
                                     "zzbo", "zzwa", "zzzl", "zzow", "zzhi", "zzpp", "zzuc", "zzro", "zzag", "zzaa", "zzal",
                                     "zzgh", "zzdw", "zzie", "zzxo", "zzyj", "zzlk", "zzfb", "zzui", "zzqf", "zzmh",
                                     "zzef", "zzop", "zzpk", "zzhj", "zzab"};  // ZZOP intraday: lookup moment / side offset / age unit to grade; ZZEF: re-check its slot 5 against LEVELS.md before unholding
// columns of held families that already grade bit-exact against PM (rings7, 1202 capture): solved by evidence, not held
inline const char* const exact_columns[] = {"zzbt.a", "zzbt2.a", "zzzl.d", "zzzl.f", "zzzl2.b", "zzzl2.c", "zzzl2.d", "zzzl2.e",
                                     "zzzl2.f", "zzzl2.g", "zzzl2.i", "zzxo", "zzvm2", "zzop.h", "zzop.i", "zzop.j"};
inline std::vector<std::size_t> held_idx;  // column indices of the held families, filled once from the key list
inline std::string family_stem(const std::string& key) {  // "zzxt3" -> "zzxt", "zzri2.a" -> "zzri", "zzqo.e" -> "zzqo"
    std::string s = key.substr(0, key.find('.'));
    while (!s.empty() && std::isdigit(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}
inline void set_held(const std::vector<std::string>& keys) {
    held_idx.clear();
    if (const char* u = std::getenv("CRUCIBLE_UNHOLD"); u && *u == '1') return;  // port tests only: check the held code against its reading
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        bool exact = false;
        for (const char* x : exact_columns) exact = exact || keys[i] == x;
        if (exact) continue;
        for (const char* h : held_families)
            if (family_stem(keys[i]) == h) held_idx.push_back(i);
    }
}

// A segment = one family's output block (seg below): every row runs every block; the block starts (widths)
// are measured once (calibrate) on a fresh stock. NOT side-effect free: outputs() may update mutable state, so only the ema block is cut.
struct seg_plan {
    std::vector<std::size_t> start;      // first column of each segment, filled by calibration
    std::vector<std::uint8_t> need;      // run the segment for this row (empty = run all)
    std::vector<std::uint8_t> ema_need;  // per ema column (empty = all)
    bool calibrating = false;
};

// CRUCIBLE_PROFILE=1: time spent per family block in --rows rows, plus row vs event time per thread, printed at the end.
inline bool g_prof = false;
struct prof_acc {
    std::vector<std::int64_t> seg_ns;
    std::int64_t row_ns = 0, all_ns = 0, flat_ns = 0;  // flat_ns: the per-row flat copy of the book, inside row_ns
};
inline prof_acc& prof_local() {
    thread_local prof_acc a;
    return a;
}
inline std::int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// CRUCIBLE_LAT=1: how long ONE event and ONE scored row take, as a distribution (the live question: the tail, not the sum).
// Three histograms per thread, merged at the end: "event" = applying one event to the book and the families, "row" = one
// mark_values call, "tick" = a snapshot that is scored, from its arrival to the finished row. Buckets are 8 per power of
// two (12 % wide), so a quantile is its bucket's upper edge; the maximum is exact and keeps where it happened.
inline bool g_lat = false;
struct lat_hist {
    std::array<std::uint64_t, 360> n{};
    std::uint64_t cnt = 0, max_ns = 0;
    std::int64_t max_sid = 0;
    double max_lsod = 0;
    static std::size_t bucket(std::uint64_t ns) {
        if (ns < 8) return static_cast<std::size_t>(ns);
        const int e = 63 - __builtin_clzll(ns);  // floor(log2 ns), >= 3
        const std::size_t b = 8 + static_cast<std::size_t>(e - 3) * 8 + static_cast<std::size_t>((ns >> (e - 3)) & 7);
        return b < 360 ? b : 359;
    }
    static double upper(std::size_t b) {  // the bucket's upper edge, ns
        if (b < 8) return static_cast<double>(b);
        const std::size_t e = (b - 8) / 8, sub = (b - 8) % 8;
        return static_cast<double>((8 + sub + 1) << e);
    }
    void add(std::int64_t ns, std::int64_t sid, double lsod) {
        const std::uint64_t u = ns > 0 ? static_cast<std::uint64_t>(ns) : 0;
        ++n[bucket(u)];
        ++cnt;
        if (u > max_ns) max_ns = u, max_sid = sid, max_lsod = lsod;
    }
    void merge(const lat_hist& o) {
        for (std::size_t i = 0; i < n.size(); ++i) n[i] += o.n[i];
        cnt += o.cnt;
        if (o.max_ns > max_ns) max_ns = o.max_ns, max_sid = o.max_sid, max_lsod = o.max_lsod;
    }
    double quantile(double q) const {
        if (!cnt) return 0;
        const double want = q * static_cast<double>(cnt);
        std::uint64_t acc = 0;
        for (std::size_t i = 0; i < n.size(); ++i) {
            acc += n[i];
            if (static_cast<double>(acc) >= want) return upper(i);
        }
        return static_cast<double>(max_ns);
    }
    void print(const char* name) const {
        const int h = static_cast<int>(max_lsod) / 3600, m = static_cast<int>(max_lsod) / 60 % 60;
        std::printf("latency: %-5s n %11llu  p50 %9.1f us  p90 %9.1f  p99 %9.1f  p99.9 %9.1f  max %10.1f us (sid %lld at local %02d:%02d:%06.3f)\n",
                    name, static_cast<unsigned long long>(cnt), quantile(.5) * 1e-3, quantile(.9) * 1e-3, quantile(.99) * 1e-3,
                    quantile(.999) * 1e-3, static_cast<double>(max_ns) * 1e-3, static_cast<long long>(max_sid), h, m,
                    max_lsod - h * 3600 - m * 60);
    }
};
struct lat_acc {
    lat_hist ev, row, tick;
};
inline lat_acc& lat_local() {
    thread_local lat_acc a;
    return a;
}

inline void mark_values(const stock& st, const double* cnt, double* o, double tm, const std::vector<double>* sod, seg_plan* pl = nullptr) {
    double* const o0 = o;
    if (g_prof && pl && !pl->calibrating) {
        const auto t0 = now_ns();
        st.flat.build(st.book);
        prof_local().flat_ns += now_ns() - t0;
    } else
        st.flat.build(st.book);  // one walk of the book for this row, shared by the book families (hob.hpp book_flat)
    struct flat_off {  // invalid again once the row is done: outside mark_values the families walk the book themselves
        const stock& s;
        ~flat_off() { s.flat.valid = false; }
    } flat_guard{st};
    std::size_t k = 0;  // segment counter
    auto seg = [&](auto&& f) {  // run (or skip by its measured width) the next family block
        if (pl && pl->calibrating) pl->start.push_back(static_cast<std::size_t>(o - o0));
        if (!pl || pl->calibrating || pl->need.empty() || pl->need[k]) {
            if (g_prof && pl && !pl->calibrating) {
                const auto t0 = now_ns();
                f(o);
                auto& a = prof_local().seg_ns;
                if (a.size() <= k) a.resize(k + 1, 0);
                a[k] += now_ns() - t0;
            } else
                f(o);
        } else
            o = o0 + (k + 1 < pl->start.size() ? pl->start[k + 1] : pl->start.back());
        ++k;
    };
    if (pl && !pl->ema_need.empty()) {
        for (std::size_t i = 0; i < st.emas.size(); ++i, ++o)
            if (pl->ema_need[i]) *o = st.emas[i].w != 0 ? st.emas[i].s / st.emas[i].w : qnan;
    } else
        for (const auto& e : st.emas) *o++ = e.w != 0 ? e.s / e.w : qnan;
    const double buy_sell[2] = {st.buy, st.sell};
    for (double x : {st.high, st.high, st.high, st.low, st.low, st.low, st.open, st.last, st.last, st.last, st.vol, st.vol, st.amt, st.amt,
                     ratio(buy_sell), ratio(st.nb_vol), ratio(st.nb_cnt), ratio(st.nb_snappx), ratio(st.nb_ord), ratio(st.nb_ordvol), st.hm,
                     cnt[0], cnt[1], cnt[2], cnt[3], chan_high(st), chan_low(st), chan_span(st)})
        *o++ = x;
    const auto& jb = std::get<zzjb>(st.fams);
    const auto& jb2 = std::get<zzjb2>(st.fams);
    // zzjb.b / zzjb2.b = slot 7 (0xf5a60) out[1] = r = [0xf8] / [0x100] - 1: the last trade price (slot 5) over the previous close,
    // independent of blen (PM 0.010487 for both on 1202); 0 before the open. out[0] is the band / bin code (not a model column).
    // The price is the SNAPSHOT's last price (slot 5 is the snapshot slot), not the trade stream's: on rows where trades have
    // moved since the snapshot PM and the trade-stream form differ by whole ticks (2:1, 2:3, 14:11 on 1204). The row at clock
    // 0 (09:30:00.000) already carries the value in PM.
    const double jpx = st.snap_px;
    const double jr = tm < 0 ? 0.0 : ((jpx > 0 && st.pc > 0) ? jpx / st.pc - 1.0 : qnan);
    (void)jb2;
    *o++ = jr;
    *o++ = jb.out_a(st);
    *o++ = jr;
    *o++ = (st.last > 0 && st.pc > 0) ? st.last / st.pc - 1.0 : qnan;  // the return on the last trade price (slot 5 writes [+0xf8])
    const auto& dz = std::get<decoded>(st.fams);
    *o++ = dz.hj_out_last();
    *o++ = dz.hj_out_now();
    *o++ = dz.hj_out1();
    *o++ = dz.hj_out2();
    *o++ = dz.hj_model(tm);
    seg([&](double*& o) {
        double q[2 + 2 * zzqf_nc + 1];
        for (auto g : std::get<zzqf>(st.fams).g) {  // a copy: outputs() counts overflows on the instance it runs on
            g.outputs(q);
            for (int i = 0; i < 2 + zzqf_nc; ++i) *o++ = q[i];
        }
    });
    seg([&](double*& o) { o = std::get<outs>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzro>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzag>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzmo>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzlf>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzal>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzhi>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzxu_pm>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzyj>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzjx>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { std::get<zzgh>(st.fams).out(o, tm); });
    seg([&](double*& o) { std::get<zzgh2>(st.fams).out(o, tm); });
    seg([&](double*& o) { o = std::get<zzdw>(st.fams).outputs(o); });
    seg([&](double*& o) { std::get<zzxo>(st.fams).out(o, tm); });
    seg([&](double*& o) { o = std::get<zzie>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzor>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzrg>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzbt>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzwa>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzri>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzzl>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzko>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzuc>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzbo>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzts>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzfq>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzef>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzbs>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzso>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzwf>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzoe>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzhk>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzyg>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzrb>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzxt>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzpz>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzwj>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzho>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzop>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzfb_pm>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzeg2_pm>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzvx_pm>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzpk_pm>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzab_pm>(st.fams).outputs(o, tm); });
    seg([&](double*& o) { o = std::get<zzja>(st.fams).outputs(o, st, tm); });
    seg([&](double*& o) { o = std::get<zzsa_pm>(st.fams).outputs(o, tm); });
    if (pl && pl->calibrating) pl->start.push_back(static_cast<std::size_t>(o - o0));  // end of the last segment
    *o++ = std::get<zzxu_pm>(st.fams).mh_out(tm);  // ZZMH from the carried PM Ema (families/zzxu_pm.hpp), not the rule
    *o++ = zzba_out(st);
    *o++ = zzeg_out(st, tm);
    *o++ = zzcb_out(st);
    *o++ = zzup_out(st, tm);
    *o++ = st.idx_last;
    for (std::size_t i = 0; i < sod_keys.size(); ++i) *o++ = !(tm > 0) ? 0.0 : sod ? (*sod)[i] : qnan;
    o = std::get<variants<zzlf>>(st.fams).outputs(o, st, tm);  // CRUCIBLE_VARIANTS, in mark_keys order
    o = std::get<variants<zzxt>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzho>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzwf>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzop>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzso>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzpz>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzwa>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzuc>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzbt>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzjx>>(st.fams).outputs(o, st, tm);
    o = std::get<variants<zzfq>>(st.fams).outputs(o, st, tm);
    for (std::size_t i : held_idx) o0[i] = qnan;  // held families: not built until confirmed
}

// The command line after "engine": <events.bin> <rules.tsv | -> <out.json> [options]. The paths point into argv.
struct run_opts {
    const char* events_path = nullptr;  // "-" = no event file (library only: the caller feeds the events)
    const char* rules_path = nullptr;
    const char* state_out = nullptr;
    const char* prev_path = nullptr;
    const char* chan_path = nullptr;
    const char* eg_open_path = nullptr;  // --eg-open: zzeg's open channel the day after an ex-date (lake.eg_open, chan.bin format)
    const char* band_path = nullptr;
    const char* levels_path = nullptr;
    const char* sod_path = nullptr;
    const char* tab_path = nullptr;
    const char* seed_path = nullptr;
    const char* marks_out = nullptr;
    const char* rows_out = nullptr;
    const char* cols_path = nullptr;
    const char* grade_path = nullptr;  // --grade pm.bin: compare each row with PM's in place (needs --cols, --grade-out, --grade-date)
    const char* grade_out = nullptr;
    int grade_date = 0;
    double grade_close = 1e-9;
    bool no_state = false;  // --no-state: skip the day-end state dump (grade rounds only need --rows)
    double row_lo = 34200.0, row_hi = 53820.0;  // exchange seconds 09:30:00 .. 14:57:00 (PM's alpha window ends 14:56:59)
    std::vector<double> marks;
    int threads = crucible::usable_cpus();  // the container's CPUs (cpuset + quota), not the host's
    // the shared library: rows and marks go to the caller's memory, so --cols alone asks for rows ("*" = every mark key)
    // and --marks needs no --marks-out
    bool lib = false;

    // argv as main's (argv[1..3] the three positionals); 0, or 2 with the line for stderr in err
    int parse(int argc, char** argv, std::string& err) {
        events_path = argv[1];
        rules_path = argv[2];
        state_out = argv[3];
        for (int i = 4; i < argc; ++i) {
            if (!std::strcmp(argv[i], "--prev") && i + 1 < argc) prev_path = argv[++i];
            else if (!std::strcmp(argv[i], "--chan") && i + 1 < argc) chan_path = argv[++i];
            else if (!std::strcmp(argv[i], "--eg-open") && i + 1 < argc) eg_open_path = argv[++i];
            else if (!std::strcmp(argv[i], "--band") && i + 1 < argc) band_path = argv[++i];
            else if (!std::strcmp(argv[i], "--levels") && i + 1 < argc) levels_path = argv[++i];
            else if (!std::strcmp(argv[i], "--sod") && i + 1 < argc) sod_path = argv[++i];
            else if (!std::strcmp(argv[i], "--tab") && i + 1 < argc) tab_path = argv[++i];
            else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed_path = argv[++i];
            else if (!std::strcmp(argv[i], "--threads") && i + 1 < argc) threads = std::atoi(argv[++i]);
            else if (!std::strcmp(argv[i], "--marks-out") && i + 1 < argc) marks_out = argv[++i];
            else if (!std::strcmp(argv[i], "--rows") && i + 1 < argc) rows_out = argv[++i];
            else if (!std::strcmp(argv[i], "--cols") && i + 1 < argc) cols_path = argv[++i];
            else if (!std::strcmp(argv[i], "--no-state")) no_state = true;
            else if (!std::strcmp(argv[i], "--grade") && i + 1 < argc) grade_path = argv[++i];
            else if (!std::strcmp(argv[i], "--grade-out") && i + 1 < argc) grade_out = argv[++i];
            else if (!std::strcmp(argv[i], "--grade-date") && i + 1 < argc) grade_date = std::atoi(argv[++i]);
            else if (!std::strcmp(argv[i], "--grade-close") && i + 1 < argc) grade_close = std::atof(argv[++i]);
            else if (!std::strcmp(argv[i], "--rows-window") && i + 1 < argc) {
                if (std::sscanf(argv[++i], "%lf,%lf", &row_lo, &row_hi) != 2) {
                    err = "--rows-window wants a,b (exchange seconds of day)";
                    return 2;
                }
            }
            else if (!std::strcmp(argv[i], "--marks") && i + 1 < argc) {
                std::istringstream ss(argv[++i]);
                for (std::string x; std::getline(ss, x, ',');) marks.push_back(std::stod(x));
            }
        }
        if (!lib && marks.empty() != (marks_out == nullptr)) {
            err = "--marks and --marks-out go together";
            return 2;
        }
        if (!lib && (rows_out || grade_path) != (cols_path != nullptr)) {
            err = "--cols goes with --rows and / or --grade";
            return 2;
        }
        if (grade_path && (!grade_out || grade_date <= 0)) {
            err = "--grade needs --grade-out and --grade-date YYYYMMDD";
            return 2;
        }
        return 0;
    }
};

// Everything the stocks of one run share, built once (load) and read-only after it, except the grader (it locks) and the
// two seeding counters.
struct engine_ctx {
    run_opts o;
    bool want_rows = false;  // scored rows are built for the file, the in-place grade, or both
    std::vector<rule> rules;
    std::unique_ptr<compiled_rules> cr;
    std::unordered_map<std::int32_t, std::vector<prev_record>> prev;
    std::unordered_map<std::int32_t, chan_record> chan;
    std::unordered_map<std::int32_t, chan_record> eg_open;  // --eg-open (CRUCIBLE_EG_OPEN)
    std::unordered_map<std::int32_t, band_record> bandseed;
    std::unordered_map<std::int32_t, std::vector<double>> sod, seeds;
    std::unordered_set<std::int32_t> noseed;
    std::unique_ptr<levels_file> levels;
    std::unique_ptr<mapped> m;  // events.bin
    file_header h{};
    const event* ev = nullptr;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> ranges;  // stocks are contiguous in the file: one (begin, end) range each
    std::vector<std::string> mkeys;  // the keys of one mark row
    std::size_t nk = 0, nm = 0;      // mark keys, marks
    // --rows: each requested column's index into mark_keys (-1 = the engine has no such key, written as NaN).
    std::vector<std::string> cols;
    std::vector<int> col_at;
    seg_plan plan;  // --rows: which family blocks a row must run (measured once on a fresh stock)
    inline_grader grader;
    std::size_t nc = 0, rec_len = 4;  // row columns; doubles per row record: sid (i64), exchange second, trading clock, local second, the values
    double end_sh = 1e300, end_sz = 1e300;
    bool end_snap = false, prefault = false, day_reset = false;
    std::atomic<std::size_t> n_rule_seeded{0}, n_rule_stocks{0};  // rule Emas loaded from seed.bin (logged once at the end)

    // Reads every input, in main's old order (so stderr reads the same). 0, or main's exit code with the line for stderr
    // in err; an unreadable file throws std::runtime_error as before.
    int load(std::string& err) {
        if (const int pc = param_check(err)) return pc;  // unread config keys that disagree with the engine (param_check.hpp)
        if (const int kc = knob_check(err)) return kc;   // CRUCIBLE_* names the engine does not know (knobs.hpp)
        want_rows = o.rows_out || o.grade_path || (o.lib && o.cols_path);
        rules = std::strcmp(o.rules_path, "-") ? read_rules(o.rules_path) : builtin_rules();  // "-" = the families' own table
        cr = std::make_unique<compiled_rules>(rules);
        prev = read_prev(o.prev_path);
        chan = read_chan(o.chan_path);
        eg_open = read_chan(o.eg_open_path);
        bandseed = read_band(o.band_path);
        sod = read_sod(o.sod_path);  // sets sod_keys, which mark_keys appends
        sod_key_list() = sod_keys;  // families look their start-of-day inputs up by name (daytab.hpp)
        read_tables(o.tab_path);  // before any stock object exists: family constructors may look tables up
        seeds = read_seed(o.seed_path);
        // probe CRUCIBLE_NOSEED=<sid,sid,...>: these stocks start the day with no carried state at all (seed, rule Emas, the zzhj
        // reference; with CRUCIBLE_NOSEED_CHAN=1 also the channel and band seeds) -- the ex-rights day hypothesis
        if (const char* e = std::getenv("CRUCIBLE_NOSEED")) {
            std::istringstream is(e);
            for (std::string x; std::getline(is, x, ',');)
                if (!x.empty()) noseed.insert(static_cast<std::int32_t>(std::atol(x.c_str())));
            const bool ch = std::getenv("CRUCIBLE_NOSEED_CHAN") && *std::getenv("CRUCIBLE_NOSEED_CHAN") == '1';
            for (const std::int32_t x : noseed) {
                seeds.erase(x);
                prev.erase(x);
                if (ch) chan.erase(x), bandseed.erase(x);
            }
            std::fprintf(stderr, "CRUCIBLE_NOSEED: %zu stocks start without carried state%s\n", noseed.size(), ch ? " (channel and band too)" : "");
        }
        levels = std::make_unique<levels_file>(o.levels_path);
        if (!(o.lib && !std::strcmp(o.events_path, "-"))) {
            m = std::make_unique<mapped>(o.events_path);
            if (m->n < sizeof(file_header) || std::memcmp(m->p, magic, 8) != 0) {
                err = "bad events header";
                return 1;
            }
            std::memcpy(&h, m->p, sizeof h);
            if (m->n != sizeof h + h.n_events * sizeof(event)) {
                err = "events file size mismatch";
                return 1;
            }
            ev = reinterpret_cast<const event*>(m->p + sizeof h);
        }
        for (std::uint64_t i = 0; i < h.n_events;) {
            std::uint64_t j = i;
            while (j < h.n_events && ev[j].sid == ev[i].sid) ++j;
            ranges.emplace_back(i, j);
            i = j;
        }
        mkeys = mark_keys(rules);
        set_held(mkeys);
        nk = mkeys.size();
        nm = o.marks.size();
        if (want_rows && o.lib && !std::strcmp(o.cols_path, "*")) {  // every mark key, in mark_keys order
            cols = mkeys;
            for (std::size_t i = 0; i < nk; ++i) col_at.push_back(static_cast<int>(i));
        } else if (want_rows) {
            std::ifstream cf(o.cols_path);
            if (!cf) throw std::runtime_error(std::string("cannot open ") + o.cols_path);
            for (std::string x; std::getline(cf, x);) {
                if (!x.empty() && x.back() == '\r') x.pop_back();
                cols.push_back(x);
            }
            for (const auto& nm : variants<zzlf>::out_names()) cols.push_back(nm);  // variant columns ride after the model columns
            for (const auto& nm : variants<zzxt>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzho>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzwf>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzop>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzso>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzpz>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzwa>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzuc>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzbt>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzjx>::out_names()) cols.push_back(nm);
            for (const auto& nm : variants<zzfq>::out_names()) cols.push_back(nm);
            std::unordered_map<std::string, int> at;
            for (std::size_t i = 0; i < nk; ++i) at.emplace(mkeys[i], static_cast<int>(i));
            for (const auto& c : cols) {
                auto it = at.find(c);
                col_at.push_back(it == at.end() ? -1 : it->second);
            }
        }
        if (o.grade_path) grader.load(o.grade_path, cols, o.grade_date, o.grade_close);
        if (want_rows && !(std::getenv("CRUCIBLE_ALLCOLS") && *std::getenv("CRUCIBLE_ALLCOLS") == '1')) {
            stock cal(rules);
            std::vector<double> tmp(nk);
            const double cnt0[4] = {0, 0, 0, 0};
            plan.calibrating = true;
            mark_values(cal, cnt0, tmp.data(), 0.0, nullptr, &plan);
            plan.calibrating = false;
            // Every family block runs on every scored row: several outputs() update mutable state (zzpz banks, zzwj ring, zzhk Emas,
            // zzho cache, zzyg resets zzqo.e), as PM's slot 7 does, so skipping one would change later values. Only the plain ema
            // block (a read of st.emas) is cut to the requested columns. calibrate still measures the block starts (profile names).
            const std::size_t ne = cal.emas.size();
            plan.need.clear();  // empty = run all blocks
            plan.ema_need.assign(ne, 0);
            for (int c : col_at)
                if (c >= 0 && static_cast<std::size_t>(c) < ne) plan.ema_need[static_cast<std::size_t>(c)] = 1;
        }
        nc = cols.size();
        rec_len = 4 + nc;
        g_prof = std::getenv("CRUCIBLE_PROFILE") && *std::getenv("CRUCIBLE_PROFILE") == '1';
        // probe CRUCIBLE_SEED_SCALE="<sid>:<ratio>:<pat>|<pat>|..." (several, ';'-separated): multiply that stock's seed values
        // whose key matches a pattern (exact name, or a prefix ending in '*') by the ratio; ratio 0 writes NaN = key not carried
        if (const char* e = std::getenv("CRUCIBLE_SEED_SCALE")) {
            std::istringstream all(e);
            for (std::string one; std::getline(all, one, ';');) {
                const auto a = one.find(':'), b = one.find(':', a + 1);
                if (a == std::string::npos || b == std::string::npos) continue;
                const std::int32_t sid = static_cast<std::int32_t>(std::atol(one.substr(0, a).c_str()));
                const double ratio = std::atof(one.substr(a + 1, b - a - 1).c_str());
                auto it = seeds.find(sid);
                if (it == seeds.end()) continue;
                std::istringstream ps(one.substr(b + 1));
                std::size_t hit = 0;
                for (std::string pat; std::getline(ps, pat, '|');) {
                    if (pat.empty()) continue;
                    const bool pre = pat.back() == '*';
                    if (pre) pat.pop_back();
                    for (std::size_t k = 0; k < seed_keys().size() && k < it->second.size(); ++k) {
                        const std::string& key = seed_keys()[k];
                        if (pre ? key.compare(0, pat.size(), pat) != 0 : key != pat) continue;
                        it->second[k] = ratio == 0.0 ? std::nan("") : it->second[k] * ratio;
                        ++hit;
                    }
                }
                std::fprintf(stderr, "CRUCIBLE_SEED_SCALE: sid %d x %.9g on %zu keys\n", sid, ratio, hit);
            }
        }
        // Ex-rights day (docs/specs/EX_RIGHTS.md): a stock whose first snapshot pre_close differs from the close its state
        // carries (seed zzxu.last) has its carried price levels, price Emas and range Emas moved to the new price base,
        // x r = pre_close / carried close. Returns, volumes and amounts are not touched. On by default (CRUCIBLE_EXR=0 = off);
        // CRUCIBLE_EXR_KEYS="<pat>|<pat>" adds patterns to the list (probe). It reads the event file: a run fed by the caller
        // with no file (library, events "-") gets no ex-rights rescale.
        if (const char* e = std::getenv("CRUCIBLE_EXR"); !(e && *e == '0')) {
            std::vector<std::string> pats = {"zzxu.last", "zzxu.high", "zzxu.low", "zzxu.upper", "zzxu.lower", "zzxu.a.sum", "zzxu.p.sum",
                                             "zzpk.open", "zzpk.high", "zzpk.low", "zzpk.p.sum",
                                             "zzvx.high", "zzvx.low", "zzvx.trEmaO.sum", "zzvx.trDEmaO.sum", "zzvx.trEmaD.sum", "zzvx.trDEmaD.sum",
                                             "zzmh.hm", "zzeg.c.low", "zzup.pf.sum", "zzup.ps.sum", "zzhj.c.*", "zzxo.last", "zzxo.r.*",
                                             "zzab.r.sum", "zzab2.r.sum",  // 2026-12-12: zzab2 exact on every ex-rights stock-day
                                             "zzba.p.sum", "zzba.r.sum"};  // 2026-12-12: zzba exact, only BOTH together (each alone is worse)
            if (const char* x = std::getenv("CRUCIBLE_EXR_KEYS")) {
                std::istringstream ps(x);
                for (std::string pat; std::getline(ps, pat, '|');)
                    if (!pat.empty()) pats.push_back(pat);
            }
            // a CRUCIBLE_EXR_KEYS pattern may carry a scaling prefix: "sq:" = x r^2 (variances, sums of squares), "log:" = + log r (log
            // prices), "logw:" = + wgt x log r for the .sum of an Ema of log price (wgt = the paired .wgt key; zzbd.pEmaS / pEmaT);
            // none = x r (prices, ranges, price x volume sums)
            std::vector<std::size_t> cols;  // the seed columns the patterns name
            std::vector<int> mode;          // per column: 1 = x r, 2 = x r^2, 3 = + log r, 4 = + wgt log r
            std::vector<std::size_t> wcol;  // per column: the paired .wgt column (mode 4), else npos
            std::size_t k_last = seed_keys().size();
            for (std::size_t k = 0; k < seed_keys().size(); ++k) {
                const std::string& key = seed_keys()[k];
                if (key == "zzxu.last") k_last = k;
                for (std::string pat : pats) {
                    int md = 1;
                    if (pat.rfind("sq:", 0) == 0) md = 2, pat = pat.substr(3);
                    else if (pat.rfind("logw:", 0) == 0) md = 4, pat = pat.substr(5);
                    else if (pat.rfind("log:", 0) == 0) md = 3, pat = pat.substr(4);
                    if (pat.empty()) continue;
                    const bool pre = pat.back() == '*';
                    if (pre ? key.compare(0, pat.size() - 1, pat, 0, pat.size() - 1) == 0 : key == pat) {
                        cols.push_back(k);
                        mode.push_back(md);
                        std::size_t wk = std::string::npos;
                        if (md == 4 && key.size() > 4 && key.compare(key.size() - 4, 4, ".sum") == 0) {
                            const std::string wn = key.substr(0, key.size() - 4) + ".wgt";
                            for (std::size_t q = 0; q < seed_keys().size(); ++q)
                                if (seed_keys()[q] == wn) wk = q;
                        }
                        wcol.push_back(wk);
                        break;
                    }
                }
            }
            std::size_t n_exr = 0;
            for (const auto& rg : ranges) {
                const std::int32_t sid = ev[rg.first].sid;
                auto it = seeds.find(sid);
                if (it == seeds.end() || k_last >= it->second.size()) continue;
                const double last = it->second[k_last];
                double pc = 0;
                for (std::size_t i = rg.first; i < rg.second; ++i)
                    if (ev[i].kind == 0 && ev[i].f[5] > 0) {
                        pc = ev[i].f[5];
                        break;
                    }
                if (!(last > 0) || !(pc > 0) || std::fabs(pc / last - 1.0) <= 1e-6) continue;
                const double ratio = pc / last;
                for (std::size_t c = 0; c < cols.size(); ++c) {
                    const std::size_t k = cols[c];
                    if (k >= it->second.size()) continue;
                    double& v = it->second[k];
                    if (mode[c] == 4) {  // + wgt log r: the Ema's mean moves by log r
                        if (wcol[c] < it->second.size()) v += it->second[wcol[c]] * std::log(ratio);
                    } else
                        v = mode[c] == 2 ? v * ratio * ratio : mode[c] == 3 ? v + std::log(ratio) : v * ratio;
                }
                // the previous days' channel (chan.bin, zzeg2's start) moves to the new base too: PM's zzeg2 on 601816 1203
                // starts from 5.25909 / 5.11136 = 5.34 / 5.19 x 65/66 (probe). CRUCIBLE_EXR_CHAN=0 leaves it.
                static const bool exr_chan = [] { const char* e = std::getenv("CRUCIBLE_EXR_CHAN"); return !(e && *e == '0'); }();
                if (exr_chan)
                    if (auto c = chan.find(sid); c != chan.end()) c->second.high *= ratio, c->second.low *= ratio;
                // probe CRUCIBLE_EXR_PREV=<rule>,<rule>,... (exact or prefix*; rule names contain '|', so ',' separates): the prev.bin
                // Ema seeds of these rules (sum x r; the tagged |c0 rules seed from prev.bin, which the rescale above never touched)
                static const std::vector<std::string> exr_prev = [] {
                    std::vector<std::string> o;
                    const char* e = std::getenv("CRUCIBLE_EXR_PREV");
                    std::string s(e ? e : "");
                    for (std::size_t a = 0, b; a < s.size(); a = b + 1) {
                        b = s.find(',', a);
                        if (b == std::string::npos) b = s.size();
                        if (b > a) o.push_back(s.substr(a, b - a));
                    }
                    return o;
                }();
                if (!exr_prev.empty())
                    if (auto pv = prev.find(sid); pv != prev.end())
                        for (auto& rec : pv->second) {
                            if (rec.rule < 0 || static_cast<std::size_t>(rec.rule) >= rules.size()) continue;
                            const std::string& rn = rules[static_cast<std::size_t>(rec.rule)].name;
                            for (const std::string& pat : exr_prev)
                                if (pat.back() == '*' ? rn.compare(0, pat.size() - 1, pat, 0, pat.size() - 1) == 0 : rn == pat) {
                                    rec.sum *= ratio;
                                    break;
                                }
                        }
                ++n_exr;
                std::fprintf(stderr, "ex-rights: sid %d pre_close / carried close = %.17g, %zu seed keys rescaled\n", sid, ratio, cols.size());
            }
            std::fprintf(stderr, "ex-rights: %zu of %zu stocks\n", n_exr, ranges.size());
        }
        g_lat = std::getenv("CRUCIBLE_LAT") && *std::getenv("CRUCIBLE_LAT") == '1';
        const auto env_sec = [](const char* k) { const char* v = std::getenv(k); return v && *v ? std::atof(v) : 1e300; };
        end_sh = env_sec("CRUCIBLE_END_SH");
        end_sz = env_sec("CRUCIBLE_END_SZ");
        end_snap = std::getenv("CRUCIBLE_END_SNAP") && *std::getenv("CRUCIBLE_END_SNAP") == '1';
        // CRUCIBLE_PREFAULT=1 (a jitter knob, no effect on any output): with the flat book (-DCRUCIBLE_HOB_FLAT) the book is
        // sized for the stock's whole day and its pages written before the first event; main also keeps freed memory.
        prefault = std::getenv("CRUCIBLE_PREFAULT") && *std::getenv("CRUCIBLE_PREFAULT") == '1';
        day_reset = std::getenv("CRUCIBLE_DAY_RESET") && *std::getenv("CRUCIBLE_DAY_RESET") == '1';  // only for grading against 224's .jz
        return 0;
    }
};

// One stock's day: the constructor seeds it (seed / prev / chan / band / sod; the ex-rights rescale is already in the
// context's seed map), feed applies one event, finish closes the day. Not shared between threads; several runners of one
// context may run on different threads.
struct stock_runner {
    engine_ctx& cx;
    stock st;
    double cnt[4] = {0, 0, 0, 0};  // events per kind with t >= 0
    const std::vector<double>* sodv = nullptr;
    std::size_t j = 0;          // the next mark
    std::vector<double> mout;   // --marks: nm rows of nk values (NaN until the mark is passed)
    double* mrow = nullptr;
    long row_bin = std::numeric_limits<long>::min();
    std::vector<double> prev_lv;
    double prev_px = qnan;
    double prev_f[9] = {qnan, qnan, qnan, qnan, qnan, qnan, qnan, qnan, qnan};
    double q_amt = 0, q_b1 = 0, q_a1 = 0;  // the previous snapshot's cumulative amount, bid1 qty, ask1 qty
    double q_bp = 0, q_ap = 0;  // the previous snapshot's bid1 / ask1 price (levels row)
    std::vector<double> q_lv;   // CRUCIBLE_ROW_REF lv: the reference snapshot's 10 levels
    bool row_1130 = false;  // a snapshot stamped >= 11:30:00 has been scored
    std::vector<double> all;  // one full mark row
    double end_cut = 1e300;
    std::int64_t stock_t0 = 0;

    static inline std::atomic<long> peek_rows_total{0};  // rows read from the peek book, all stocks (main.cpp prints it)
    // probe CRUCIBLE_PEEK=<ms>,<sh|sz|all>: at a scored row stamped X the outputs read a second book that has run ahead over the
    // stock's L3 records with exch < X+1 arriving within <ms> (stopping at the first one with exch >= X+1 or at the next
    // snapshot); the families' event hooks, clocks and the main book keep arrival order. The peek book takes the same records in
    // the same order, only earlier, so it never rolls back. 601916 / 601698 / 600183 / 300122: PM's book at row X looks
    // exch-time complete (relay, 2026-12-12).
    struct peek_cfg_t {
        double cap_s = -1;
        int mkt = 1;  // 1 sh, 2 sz, 3 all
    };
    static const peek_cfg_t& peek_cfg() {
        static const peek_cfg_t c = [] {
            peek_cfg_t o;
            const char* e = std::getenv("CRUCIBLE_PEEK");
            if (!e || !*e) return o;
            const std::string s(e);
            const std::size_t cm = s.find(',');
            o.cap_s = std::atof(s.substr(0, cm).c_str()) / 1e3;
            const std::string m = cm == std::string::npos ? "sh" : s.substr(cm + 1);
            o.mkt = m == "all" ? 3 : m == "sz" ? 2 : 1;
            return o;
        }();
        return c;
    }
    // probe CRUCIBLE_OPEN_ROW=<ms>[,sh|all]: the row of the snapshot stamped 09:30:00 is computed later, just before the
    // stock's first L3 record with exch >= 09:30:01 (or the next snapshot, or <ms> of local time after it), while the snapshot
    // itself is applied on arrival. PM's open row counts records arriving 0.4-1.5 s after the snapshot (zzor / zzyj, 601788
    // 1204), yet holding the snapshot itself breaks zzbo / zzba / zzow2 / zzfq / zzro all day (SNAP_HOLD ,open grid). The
    // deferred row is handed out by take_pending() after the feed call that flushed it.
    struct open_row_t {
        double cap_s = -1;
        bool all = false;
        bool snap_only = false;  // ",snap": flush only at the next snapshot (or the cap)
        int l3n = 0;             // ",l3n=N": flush after the stock's Nth L3 record since the snapshot (or the next snapshot / cap)
    };
    static const open_row_t& open_row_cfg() {
        static const open_row_t c = [] {
            open_row_t o;
            const char* e = std::getenv("CRUCIBLE_OPEN_ROW");
            if (!e || !*e) return o;
            o.cap_s = std::atof(e) / 1e3;
            o.all = std::strstr(e, "all") != nullptr;
            o.snap_only = std::strstr(e, "snap") != nullptr;
            if (const char* q = std::strstr(e, "l3n=")) o.l3n = std::atoi(q + 4);
            return o;
        }();
        return c;
    }
    bool open_row_mkt() const { return open_row_cfg().all || (st.sid >= 600000 && st.sid < 700000); }
    bool pend = false, pend_ready = false;
    int pend_l3 = 0;  // L3 records of the stock since the deferred snapshot
    event pend_e{};
    std::vector<double> pend_buf;
    void open_flush() {
        pend_buf.assign(cx.rec_len, 0.0);
        write_row(pend_e, pend_buf.data());
        pend = false;
        pend_ready = true;
    }
    // the deferred open row, once (true when it was copied into out)
    bool take_pending(double* out) {
        if (!pend_ready) return false;
        if (out) std::memcpy(out, pend_buf.data(), pend_buf.size() * sizeof(double));
        pend_ready = false;
        return true;
    }
    // one scored row: the outputs as of now, stamped with e's clocks
    void write_row(const event& e, double* row_out) {
        const bool peeked = peek_on && peek_row(e);
        mark_values(st, cnt, all.data(), e.t, sodv, &cx.plan);
        if (peeked) std::swap(st.book, peek);  // back: the main book goes on in arrival order
        const std::int64_t sid64 = e.sid;  // the record's first 8 bytes are an int64, not a double
        double* w = row_out;
        std::memcpy(w, &sid64, 8);
        w[1] = e.s;
        w[2] = e.t;
        w[3] = e.lsod;
        w += 4;
        for (int c : cx.col_at) *w++ = c >= 0 ? all[static_cast<std::size_t>(c)] : qnan;
        if (cx.o.grade_path) cx.grader.row(sid64, e.s, row_out + 4, cx.col_at);
    }
    const event* day_ = nullptr;
    std::size_t n_day_ = 0;
    hob peek;
    std::size_t pk = 0;  // the next record of day_ the peek book takes
    bool peek_on = false;
    long n_peeked = 0;
    // brings the peek book up to and past the row's event; true when it differs from the main book (then it is swapped in)
    bool peek_row(const event& e) {
        if (&e < day_ || &e >= day_ + n_day_) return false;
        const std::size_t idx = static_cast<std::size_t>(&e - day_);
        auto take = [&](const event& f) {
            if (f.kind >= 1 && f.kind <= 3 && !(f.lsod > end_cut)) {
                book_event(peek, f);
                peek.lvl_log.clear();  // traces are the main book's
            }
        };
        for (; pk <= idx; ++pk) take(day_[pk]);  // catch up with the main book (the row's own snapshot included)
        const double x1 = std::floor(e.s) + 1.0, cap = e.lsod + peek_cfg().cap_s;
        bool ahead = false;
        for (; pk < n_day_; ++pk) {
            const event& f = day_[pk];
            if (f.lsod > cap || f.kind == 0) break;
            if (f.kind >= 1 && f.kind <= 3) {
                if (f.s >= x1) break;
                take(f);
                ahead = true;
            }
        }
        if (!ahead) {  // nothing late: the peek book equals the main book's records; read the main one
            return false;
        }
        ++n_peeked;
        std::swap(st.book, peek);
        st.book.now_s = e.s;
        return true;
    }

    // day / n_day: the stock's whole day when it is known up front (the batch program); only the flat book's
    // CRUCIBLE_PREFAULT sizing reads it.
    stock_runner(engine_ctx& ctx, std::int32_t sid, const event* day = nullptr, std::size_t n_day = 0) : cx(ctx), st(ctx.rules) {
        st.sid = sid;
        st.book.sid = sid;  // for the book's own traces (CRUCIBLE_TRACE_UNMATCHED + CRUCIBLE_TRACE_SIDS)
#ifdef CRUCIBLE_HOB_FLAT
        if (cx.prefault) {  // the book sized for the day: every order record, the price band around the pre-close
            std::size_t n_ord = 0;
            double pc = 0;
            for (std::size_t i = 0; day && i < n_day; ++i) {
                n_ord += day[i].kind == 2;
                if (pc <= 0 && day[i].kind == 0 && day[i].f[5] > 0) pc = day[i].f[5];
            }
            if (pc > 0) {
                st.book.init(pc * 0.69, pc * 1.31, 100, n_ord + 16);  // the widest daily band is 30 %
                st.book.prefault();
            }
        }
#else
        (void)day;
        (void)n_day;
#endif
        const auto& rules = cx.rules;
        const bool day_reset = cx.day_reset;
        {
            const auto sd = cx.seeds.find(st.sid);
            const std::vector<double>* row = sd == cx.seeds.end() ? nullptr : &sd->second;
            std::get<zzxu_pm>(st.fams).seed(row, !day_reset);
            std::get<zzxu_pm>(st.fams).seed_mh(row);
            std::get<zzgh>(st.fams).seed(row, "zzgh");
            std::get<zzgh2>(st.fams).seed(row, "zzgh2");
            std::get<zzxo>(st.fams).seed(row);
            std::get<zzpk_pm>(st.fams).seed(row, !day_reset);
            std::get<zzbd>(st.fams).seed(row);
            std::get<zzrg>(st.fams).seed(row);
            std::get<zzuc>(st.fams).seed(row);
            std::get<zzvx_pm>(st.fams).seed(row, !day_reset);
            std::get<decoded>(st.fams).seed_hj(row);
            std::get<decoded>(st.fams).seed_emas(row);
            std::get<zzab_pm>(st.fams).seed(row);
            std::get<zzsa_pm>(st.fams).seed(row);
            std::get<zzeg_pm>(st.fams).seed(row);
            std::get<zzfb_pm>(st.fams).seed(row);
            if (!day_reset) std::get<outs>(st.fams).seed_vm(row);
            if (!day_reset) {  // PM has no start-of-day reset: the seed's day totals carry into today (docs/specs/INPUTS.md)
                const auto pos = [&](const char* k) { const double x = seed_of(row, k); return x > 0 ? x : qnan; };
                if (const double v = pos("zzvm.c.v"); v > 0) st.vol = v;
                if (const double v = pos("zzvm.c.tpv"); v > 0) st.amt = v;
                if (const double v = pos("zzqj.v"); v > 0) st.vol_all = st.vol_o = st.vol_loc = v;
                if (const double v = pos("zzqj.tpv"); v > 0) st.amt_all = st.amt_o = st.amt_loc = v;
                st.hm = pos("zzmh.hm");
            }
        }
        if (auto c = cx.chan.find(sid); c != cx.chan.end()) {
            st.ch_h = st.ch0_h = c->second.high;
            st.ch_l = st.ch0_l = c->second.low;
        }
        if (!day_reset) {  // PM's zzeg channel is a running max / min that starts from the seed (dump == max(seed, today) on 1.000 of stocks)
            const auto sd = cx.seeds.find(st.sid);
            const std::vector<double>* row = sd == cx.seeds.end() ? nullptr : &sd->second;
            if (const double h = seed_of(row, "zzeg.c.high"); h > 0) st.ch_h = h;
            if (const double l = seed_of(row, "zzeg.c.low"); l > 0) st.ch_l = l;
        }
        // --eg-open: the day after an ex-date PM opens the zzeg channel at min / max(seed, yesterday's high / low x r), the
        // ex-day's own post-ex bar adjusted again (601816 1204: low 5.15 x 65/66 = 5.0719697, PM exact)
        if (auto g = cx.eg_open.find(sid); g != cx.eg_open.end()) {
            if (!(st.ch_h >= g->second.high)) st.ch_h = g->second.high;
            if (!(st.ch_l <= g->second.low)) st.ch_l = g->second.low;
            // CRUCIBLE_EG_OPEN2 (default 1 since 2026-12-13): zzeg2's channel (chan.bin) is widened by the eg-open bar (601816 1204 zzeg2 1,726 -> 119); 2 = replace (breaks 1201: 10 -> 1,386), 0 = off
            static const int eg2 = [] { const char* v = std::getenv("CRUCIBLE_EG_OPEN2"); return v ? std::atoi(v) : 1; }();
            if (eg2 == 1) {
                if (!(st.ch0_h >= g->second.high)) st.ch0_h = g->second.high;
                if (!(st.ch0_l <= g->second.low)) st.ch0_l = g->second.low;
            } else if (eg2 == 2) {  // replace: the double-adjusted ex-day bar stands in for the channel
                st.ch0_h = g->second.high;
                st.ch0_l = g->second.low;
            }
        }
        if (auto b = cx.bandseed.find(sid); b != cx.bandseed.end()) {
            st.band_seed[0] = b->second.upper;
            st.band_seed[1] = b->second.lower;
            st.band_seed[2] = b->second.dir;
        }
        auto it = cx.prev.find(sid);
        if (it != cx.prev.end())
            for (const auto& p : it->second) st.seed(p.rule, rules[p.rule].seed, p.sum, p.wgt);
        if (const auto sd = cx.seeds.find(st.sid); sd != cx.seeds.end())  // PM's loadCp for the rule Emas: sum / wgt verbatim, t = saved - 14220 (decoded.hpp carry_time)
            for (std::size_t i = 0; i < rules.size(); ++i) {
                if (rules[i].name.find('|') != std::string::npos) continue;  // tagged variants keep their own seeding
                const double s = seed_of(&sd->second, rules[i].name + ".sum"), w = seed_of(&sd->second, rules[i].name + ".wgt"), t = seed_of(&sd->second, rules[i].name + ".t");
                if (std::isnan(s) || std::isnan(w) || std::isnan(t)) continue;
                st.emas[i].s = s;
                st.emas[i].w = w;
                st.emas[i].t = t - 14220.0;
                st.emas[i].has_t = true;
                ++cx.n_rule_seeded;
            }
        ++cx.n_rule_stocks;
        if (auto s = cx.sod.find(sid); s != cx.sod.end()) sodv = &s->second;
        st.sod = sodv;
        for (std::size_t q = 0; sodv && q < sod_keys.size(); ++q) {
            if (sod_keys[q] == "zzwa.fs") st.wa_fs = (*sodv)[q];  // ZZWA's FS
            if (sod_keys[q] == "zzop.h") st.op_prior[0] = (*sodv)[q];  // ZZOP priors (ZZSQ ab / a / b)
            if (sod_keys[q] == "zzop.i") st.op_prior[1] = (*sodv)[q];
            if (sod_keys[q] == "zzop.j") st.op_prior[2] = (*sodv)[q];
        }
        if (cx.nm) {
            mout.assign(cx.nm * cx.nk, qnan);
            mrow = mout.data();
        }
        all.resize(cx.want_rows ? cx.nk : 0);
        end_cut = st.sid >= 600000 && st.sid < 700000 ? cx.end_sh : cx.end_sz;  // 6xxxxx = Shanghai
        day_ = day;
        n_day_ = n_day;
        if (peek_cfg().cap_s >= 0 && day) {
            const bool sh = st.sid >= 600000 && st.sid < 700000;
            peek_on = peek_cfg().mkt == 3 || (peek_cfg().mkt == 1) == sh;
            if (peek_on) peek = st.book;  // the empty (prefaulted) book: it takes every L3 record itself
        }
        stock_t0 = g_prof ? now_ns() : 0;
    }
    stock_runner(const stock_runner&) = delete;
    stock_runner& operator=(const stock_runner&) = delete;

    // One event, in arrival order. True when the snapshot was scored: its row record (cx.rec_len doubles: sid as int64,
    // exchange second, trading clock, local second, then the cx.nc columns) is in row_out. row_out is only written when
    // the context builds rows (cx.want_rows).
    bool feed(const event& e, double* row_out) {
        const std::size_t nm = cx.nm, nk = cx.nk;
        const std::vector<double>& marks = cx.o.marks;
        const compiled_rules& cr = *cx.cr;
        for (; j < nm && marks[j] < e.t; ++j) mark_values(st, cnt, mrow + j * nk, marks[j], sodv);  // every event at or before the mark is in
        // probe CRUCIBLE_END_SH / CRUCIBLE_END_SZ = <local second of day>: order, trade and cancel records that arrive
        // after it are not handled (PM's probes: no SH record after about 14:57:00 local, no SZ record after about
        // 15:00:00; docs/specs/BOOK.md). Snapshots and index records still are; CRUCIBLE_END_SNAP=1 drops snapshots too.
        if (pend) {  // CRUCIBLE_OPEN_ROW: flush the open row as of just before this event when its trigger fires
            const auto& oc = open_row_cfg();
            const bool l3 = e.kind >= 1 && e.kind <= 3;
            bool fire = e.kind == 0 || e.lsod > pend_e.lsod + oc.cap_s;
            if (!oc.snap_only) fire = fire || (oc.l3n > 0 ? (l3 && pend_l3 >= oc.l3n) : (l3 && e.s >= 34201.0));
            if (fire) open_flush();
            else if (l3) ++pend_l3;
        }
        if (e.lsod > end_cut && ((e.kind >= 1 && e.kind <= 3) || (cx.end_snap && e.kind == 0))) return false;
        const std::int64_t lat_t0 = g_lat ? now_ns() : 0;
        std::int64_t lat_row = 0;
        if (e.t >= 0 && e.kind >= 0 && e.kind < 4) cnt[e.kind] += 1;
        st.order_del = e.kind == 2 && e.f[3] == 2;
        st.order_type = e.kind == 2 ? static_cast<int>(e.f[4]) : 0;
        st.ev_kind = e.kind;
        st.ev_lsod = e.lsod;
        if (e.kind == 1) {
            st.tr_bno = e.f[2];
            st.tr_ano = e.f[3];
            const auto ob = st.book.orders.find(static_cast<std::int64_t>(e.f[2])), oa = st.book.orders.find(static_cast<std::int64_t>(e.f[3]));
            st.tr_b_os = ob == st.book.orders.end() ? qnan : ob->second.s;  // before the fill (ZZOP's order table lookup)
            st.tr_a_os = oa == st.book.orders.end() ? qnan : oa->second.s;
        }
        if (e.kind == 0) {
            st.lv = cx.levels->row(e.f[9]);
            st.lv_w = static_cast<int>(cx.levels->w);
            st.book.now_s = e.s;
            st.book.snap_bid = e.f[0], st.book.snap_ask = e.f[1];  // bid1 / ask1 price of this snapshot (CRUCIBLE_BESTOWN_SNAP)
            book_dump(st, e.s, e.lsod);
        } else if (e.kind != 4) {  // index records do not touch the stock's book or its clock
            const long hits = st.book.cx_hits;
            // AOS 0x7e210 gate; CRUCIBLE_AOS_GATE (probe, hstats ZZUG dumps): day = always on, auction = from 09:15, exch = the
            // same windows on the exchange second
            static const int aos_gate = [] { const char* g = std::getenv("CRUCIBLE_AOS_GATE"); const std::string v = g ? g : "";
                                             return v == "day" ? 1 : v == "auction" ? 2 : v == "exch" ? 3 : 0; }();
            {
                const double tg = aos_gate == 3 ? e.s : e.lsod;
                const bool win = (34200 <= tg && tg <= 41400) || (46800 <= tg && tg <= 53820);
                st.book.aos_on = aos_gate == 1 ? true : aos_gate == 2 ? (win || (33300 <= tg && tg < 34200)) : win;
            }
            const double an0 = st.book.aos_n[0];
            st.book.ev_s = e.s;
            st.book.ev_mkt = e.mkt;
            book_event(st.book, e);
            // trace, one row per order that came to rest (AOS push): local exch number buy price qty rested
            // trace, the watched price level(s) (CRUCIBLE_TRACE_PX = <yuan> | all, inside CRUCIBLE_TRACE_T0 .. _T1 local
            // seconds of day when set): local exch kind f2 f3 (the event's numbers), then what no qty rem buy px -- 1 = an
            // order enters a level, 2 = an order on it is reduced (order-time cross, fill or cancel), 3 = the order is
            // purged with its level (CRUCIBLE_BOOK_PURGE; qty = what it still held; f2 / f3 name the trade that did it)
            static const double lt0 = [] { const char* v = std::getenv("CRUCIBLE_TRACE_T0"); return v ? std::atof(v) : -1e300; }();
            static const double lt1 = [] { const char* v = std::getenv("CRUCIBLE_TRACE_T1"); return v ? std::atof(v) : 1e300; }();
            if (e.lsod >= lt0 && e.lsod <= lt1)
                for (const auto& x : st.book.lvl_log)
                    ptrace_().row("hob", "lvl", st.sid, {e.lsod, e.s, static_cast<double>(e.kind), e.f[2], e.f[3], x.what, x.no, x.qty, x.rem, x.buy, x.px});
            st.book.lvl_log.clear();
            if (st.book.aos_n[0] != an0)
                ptrace_().row("hob", "rest", st.sid, {e.lsod, e.s, st.book.rest_no, st.book.rest_buy, st.book.rest_px, st.book.rest_qty, st.book.rest_rem});
            if (st.book.cx_hits != hits) std::get<zzjx>(st.fams).on_cancel_hit(st, e.t, e.lsod);  // ZZSF slot 4
        }  // the book moves first: the family hooks of this event see it after
        if (e.kind == 0) on_snap(st, cr, e.t, e.s, e.lsod, e.price, e.f[0], e.f[1], e.f[2], e.f[3], e.f[4], e.f[5], e.f[6], e.f[7], e.f[8]);
        else if (e.kind == 1) on_trade(st, cr, e.t, e.s, e.price, e.f[0], e.f[1]);
        else if (e.kind == 3) {
            on_cancel(st, cr, e.t, e.s);
            st.fams_cancel(e.t, e.s, e.f[0], e.f[1]);
        }
        else if (e.kind == 4) {  // index snapshot (lake.py): only the families that read the index see it
            if (e.price > 0) {
                st.idx_last = e.price;
                st.idx_s = e.s;
            }
            if (e.f[1] > 0) std::get<zzfb_pm>(st.fams).on_index_amount(e.lsod, e.f[1], e.f[3], e.f[0]);  // ZZFB slot 6: f[0] amount, f[1] code, f[2] level, f[3] market
            if (e.price > 0) st.fams_index(e.t, e.s, e.price);  // amount-only records (price 0) carry no level
        } else on_order(st, cr, e.t, e.s, e.price, e.f[0], e.f[1]);
        // the row PM scores on this snapshot, after it is applied; none inside the lunch break -- PM DOES score the snapshot
        // stamped exactly 11:30:00 (1202 capture: all 250 PM-only rows were at 11:30:00)
        // probe CRUCIBLE_ROW_GRID = local | exch | lsod: at most one scored row per 3-second bin of that clock (the first
        // snapshot in the bin); PM's slot 7 runs on a 3-second grid and skips ~1-2 % of the snapshots the engine scores
        // The morning's last scored row is the first snapshot stamped at or after 11:30:00: on a stock with none stamped
        // exactly 11:30:00 PM scores the first one after it (clock clamped to 7200; 601319 1204, PM's runtime), and no
        // other snapshot of the break.
        const bool in_break = e.s > 41400.0 && e.s < 46800.0;
        bool row_ok = cx.want_rows && e.kind == 0 && e.s >= cx.o.row_lo && e.s < cx.o.row_hi && (!in_break || !row_1130);
        if (row_ok && e.s >= 41400.0) row_1130 = true;
        // PM does not score a snapshot whose cumulative amount, best-bid size and best-ask size all equal the stock's
        // previous snapshot's (deeper levels may move); the snapshot is still applied to every family. No exception for
        // the stock's first snapshot or for the row that closes the morning. PM's runtime, 1204 / 1203, two stocks: this separates the scored
        // from the unscored snapshots exactly (CRUCIBLE_ROW_ALL=1 scores every snapshot, the old behaviour).
        if (e.kind == 0) {
            // the stock's first snapshot is compared with zeros (one that carries no amount and no best sizes is not
            // scored: 002074 on 1203); a missing value counts as 0
            auto z = [](double a) { return std::isnan(a) ? 0.0 : a; };
            const double amt = z(e.f[6]), b1 = z(e.f[7]), a1 = z(e.f[8]);
            // probe CRUCIBLE_ROW_L1PX=1: a moved best price also counts. Refuted as PM's rule (kc4: fixes 44 of 45 PM-only rows on
            // 1204 but adds 1461 rows PM does not score, the same one-side L1 move). f0 bid1 px, f1 ask1 px (export.py)
            const double bp = z(e.f[0]), ap = z(e.f[1]);
            // probe CRUCIBLE_ROW_REF = scored[,px][,lv]: compare against the last SCORED snapshot instead of the previous one; px
            // adds bid1 / ask1 price, lv any of the 10 levels (price or qty). Every one of PM's 227 extra rows on 1204-1209 is a
            // snapshot this rule skips (relay fingerprint, 2026-12-12); which comparison PM makes is being fitted.
            static const int ref = [] {
                const char* e = std::getenv("CRUCIBLE_ROW_REF");
                const std::string s(e ? e : "");
                if (s.rfind("scored", 0) != 0) return 0;
                return 1 | (s.find("px") != std::string::npos ? 2 : 0) | (s.find("lv") != std::string::npos ? 4 : 0);
            }();
            bool lv_moved = false;
            if ((ref & 4) && st.lv) {
                const std::size_t nw = std::min<std::size_t>(40, static_cast<std::size_t>(st.lv_w));
                auto ne = [](double a, double b) { return !(a == b || (std::isnan(a) && std::isnan(b))); };
                if (q_lv.size() != nw) lv_moved = true;
                else
                    for (std::size_t q = 0; q < nw && !lv_moved; ++q) lv_moved = ne(q_lv[q], st.lv[q]);
            }
            const bool moved = q_amt != amt || q_b1 != b1 || q_a1 != a1 || ((row_l1px || (ref & 2)) && (q_bp != bp || q_ap != ap)) || lv_moved;
            if (row_ok && !moved && !row_all) row_ok = false;
            // probe CRUCIBLE_ROW_FORCE=<file of "sid exch_sod" lines>: those snapshots are scored as well (an oracle of PM's
            // extra rows; it measures what the row rule costs in later state, e.g. 600519 1209 41110 -> zzpz / zzwj)
            if (!row_ok && cx.want_rows && e.s >= cx.o.row_lo && e.s < cx.o.row_hi && !row_force().empty() &&
                row_force().count((static_cast<std::int64_t>(st.sid) << 32) | static_cast<std::int64_t>(std::llround(e.s * 1000.0))))
                row_ok = true;
            if (!ref || row_ok) {  // ref: the reference moves only when this snapshot is scored
                q_amt = amt, q_b1 = b1, q_a1 = a1, q_bp = bp, q_ap = ap;
                if ((ref & 4) && st.lv) q_lv.assign(st.lv, st.lv + std::min<std::size_t>(40, static_cast<std::size_t>(st.lv_w)));
            }
        }
        // probe CRUCIBLE_ROW_DEDUP=1: a snapshot whose price, cumulative volume / amount and ten levels all equal the previous
        // snapshot's is applied but not scored (PM's slot 7 skips 1-2 % of the snapshots; every skipped one has no new
        // volume and an unchanged price)
        if ((row_dedup || ptrace_().f) && e.kind == 0 && st.lv) {
            const std::size_t nw = static_cast<std::size_t>(st.lv_w);
            const bool had = prev_lv.size() == nw;
            auto ne = [](double a, double b) { return !(a == b || (std::isnan(a) && std::isnan(b))); };
            // which parts of the snapshot differ from the previous snapshot of the stock: [0] last price, [1..9] the
            // record's nine scalar fields f0..f8, [10..17] ask px L1 / L2-10, bid px L1 / L2-10, ask qty L1 / L2-10, bid qty
            // L1 / L2-10, [18] / [19] the cumulative qty / amount of the levels row
            double ch[20];
            ch[0] = !had || ne(prev_px, e.price);
            for (int q = 0; q < 9; ++q) ch[1 + q] = !had || ne(prev_f[q], e.f[q]);
            for (int g2 = 0; g2 < 4; ++g2) {
                bool d1 = !had, dr = !had;
                for (int q = 0; had && q < 10; ++q) (q == 0 ? d1 : dr) = (q == 0 ? d1 : dr) || ne(prev_lv[static_cast<std::size_t>(g2 * 10 + q)], st.lv[g2 * 10 + q]);
                ch[10 + 2 * g2] = d1;
                ch[11 + 2 * g2] = dr;
            }
            ch[18] = !had || (nw > 40 && ne(prev_lv[40], st.lv[40]));
            ch[19] = !had || (nw > 41 && ne(prev_lv[41], st.lv[41]));
            bool same = had && ch[0] == 0;
            for (int q = 10; same && q < 20; ++q) same = ch[q] == 0;
            if (row_dedup && same) row_ok = false;
            // trace: t s scored-candidate, then the 20 change flags
            ptrace_().row("snap", "chg", e.sid, {e.t, e.s, row_ok ? 1.0 : 0.0, ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6], ch[7], ch[8], ch[9],
                                                 ch[10], ch[11], ch[12], ch[13], ch[14], ch[15], ch[16], ch[17], ch[18], ch[19]});
            prev_lv.assign(st.lv, st.lv + nw);
            prev_px = e.price;
            for (int q = 0; q < 9; ++q) prev_f[q] = e.f[q];
        }
        if (row_ok && row_grid) {
            const double c = row_grid == 1 ? e.t : row_grid == 2 ? (e.s <= 41400.0 ? e.s - 34200.0 : e.s - 39600.0) : e.lsod;
            const long bin = static_cast<long>(std::floor(c / 3.0));
            if (bin <= row_bin) row_ok = false;
            else row_bin = bin;
        }
        if (row_ok && open_row_cfg().cap_s >= 0 && !pend && std::floor(e.s) == 34200.0 && open_row_mkt()) {
            pend = true;  // CRUCIBLE_OPEN_ROW: the open row is computed later (open_flush), the snapshot itself is applied now
            pend_l3 = 0;
            pend_e = e;
            row_ok = false;
        }
        if (row_ok) {
            const std::int64_t row_t0 = g_prof || g_lat ? now_ns() : 0;
            write_row(e, row_out);
            if (g_lat) lat_row = now_ns() - row_t0;
            if (g_prof) prof_local().row_ns += now_ns() - row_t0;
        }
        if (g_lat) {  // the row's own bookkeeping (copying into the output) counts with the event: it is not factor work
            const std::int64_t tot = now_ns() - lat_t0;
            auto& a = lat_local();
            a.ev.add(tot - lat_row, e.sid, e.lsod);
            if (row_ok) {
                a.row.add(lat_row, e.sid, e.lsod);
                a.tick.add(tot, e.sid, e.lsod);
            }
        }
        return row_ok;
    }

    // The tail: the marks no event reached, then the day-end state as JSON ("{}" under --no-state). Once.
    std::string finish() {
        if (pend) open_flush();  // CRUCIBLE_OPEN_ROW: a still-deferred open row (take_pending after finish)
        if (peek_on) peek_rows_total += n_peeked;
        if (g_prof) prof_local().all_ns += now_ns() - stock_t0;
        for (; j < cx.nm; ++j) mark_values(st, cnt, mrow + j * cx.nk, cx.o.marks[j], sodv);
        return cx.o.no_state ? std::string("{}") : dump(st, cx.rules);
    }
};

}  // namespace eng
