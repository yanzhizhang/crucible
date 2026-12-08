// hob_diff: drives eng::hob (hob.hpp) and eng::hob_flat (hob_flat.hpp) with the same random event streams and compares
// everything observable after every event; stops with the seed and event index at the first difference.
//   hob_diff diff <first seed> <seeds> <events per seed>
//   hob_diff time <events>
//   hob_diff lag <first seed> <seeds> <events per seed>
//   hob_diff lagtime <events> [orders] [ticks per side]
// lag: the level view (hob_lag.hpp; book_flat::build_lag from the live book and its journal, for both books) against the
// flat copy of a full COPY of the reference book taken right after the latest order record, after every event.
// The purge and trace modes are read once per process from the environment (CRUCIBLE_BOOK_PURGE, CRUCIBLE_TRACE_PX), so
// run it once per mode.
// Build: g++ -std=c++17 -O2 -ffp-contract=off -Wall -Wextra hob_diff.cpp -o hob_diff
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iterator>
#include <new>
#include <vector>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "../hob.hpp"
#pragma GCC diagnostic pop
#include "../hob_flat.hpp"

// every heap allocation of the process is counted (the timing part reports how many each book made)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
static long g_allocs = 0;
void* operator new(std::size_t n) {
    ++g_allocs;
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using hob = eng::hob_node;  // the reference; eng::hob itself is the engine's choice (hob_flat by default)
using eng::hob_flat;

struct rng {  // splitmix64
    std::uint64_t s;
    std::uint64_t next() {
        std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    std::uint64_t below(std::uint64_t n) { return n ? next() % n : 0; }
    double uni() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    bool p(double x) { return uni() < x; }
};

struct ev {
    int kind = 0;  // 0 order, 1 trade, 2 cancel
    std::int64_t a = 0, b = 0;
    double px = 0, qty = 0, t = 0, s = 0;
    bool buy = false, cross = false, aos = false;
    int type = 0;
};

template <class B>
void apply(B& b, const ev& e) {  // as main.cpp book_event
    b.aos_on = e.aos;
    b.now_s = e.s;
    if (e.kind == 0) b.add(e.a, e.px, e.qty, e.buy, e.type, e.t, e.s, e.cross);
    else if (e.kind == 1) b.trade(e.a, e.b, e.px, e.qty);
    else b.cancel(e.a, e.qty, e.s);
}

struct prof {
    int kind = 0;           // 0 SZ-like (orders cross, trades confirm them), 1 SH-like (trades first, orders rest), 2 chaos
    std::size_t target = 200;  // known orders aimed at
    double div = 100;       // price units per yuan (100 = 0.01 tick, 1000 = 0.001 tick)
    double p_weird = 0, p_reuse = 0, p_cross = 0.25, p_mkt = 0.05, p_own = 0.03, confirm = 0.95, p_rand_trade = 0.10;
    std::uint64_t space = 0;  // chaos: order numbers are 1 .. space
    int width = 40;         // resting orders spread over this many ticks per side
    std::int64_t mid0 = 2000;
};

struct gen {
    rng r;
    prof p;
    long i = 0, n_total = 1;
    std::int64_t mid = 0, next_no = 1000;
    std::vector<std::int64_t> known, dead;
    std::deque<ev> pend;

    gen(std::uint64_t seed, const prof& pr, long n) : r{seed}, p(pr), n_total(n), mid(pr.mid0) {}

    std::int64_t pick() {
        if (p.space) return 1 + static_cast<std::int64_t>(r.below(p.space));
        return known.empty() ? 0 : known[r.below(known.size())];
    }
    void note_dead(std::int64_t no) {
        if (dead.size() < 64) dead.push_back(no);
        else dead[r.below(64)] = no;
    }
    template <class M>
    static std::int64_t front(const hob& b, const M& m) {  // first live order of the best level
        if (m.empty()) return 0;
        for (std::int64_t no : m.begin()->second.q) {
            auto it = b.orders.find(no);
            if (it != b.orders.end() && it->second.in_book) return no;
        }
        return 0;
    }
    static double rem_of(const hob& b, std::int64_t no, double dflt) {
        auto it = b.orders.find(no);
        return it == b.orders.end() ? dflt : it->second.rem;
    }
    // what the book's own cross will take for this order (ghost entries aside), to write the confirming trades
    template <class M>
    void predict(const hob& b, const M& m, const ev& e, std::int64_t px, bool buy) {
        double rem = e.qty;
        for (const auto& [lpx, l] : m) {
            if (rem <= 1e-9 || (buy ? px < lpx : px > lpx)) break;
            for (std::int64_t no : l.q) {
                auto it = b.orders.find(no);
                if (it == b.orders.end() || !it->second.in_book) continue;
                const double q = std::min(rem, it->second.rem);
                rem -= q;
                note_dead(no);
                if (r.p(p.confirm)) {
                    ev t;
                    t.kind = 1;
                    t.a = buy ? e.a : no;
                    t.b = buy ? no : e.a;
                    t.px = hob::yuan(lpx);
                    if (r.p(0.15)) {  // the same fill in two trade records
                        t.qty = q * 0.5;
                        pend.push_back(t);
                        t.qty = q - t.qty;
                    } else t.qty = q;
                    pend.push_back(t);
                }
                if (rem <= 1e-9) break;
            }
        }
    }
    void make_add(const hob& b, bool cross) {
        ev e;
        e.kind = 0;
        e.buy = r.p(0.5);
        const double u = r.uni();
        e.type = u < p.p_mkt ? 1 : u < p.p_mkt + p.p_own ? 2 : 0;
        const int w = p.width;
        const int d = r.p(p.p_cross) ? -static_cast<int>(r.below(4)) : 1 + static_cast<int>(std::min(r.below(w), r.below(w)));
        e.px = static_cast<double>(e.buy ? mid - d : mid + d) / p.div;
        if (e.type != 0 && r.p(0.5)) e.px = 0.0;
        if (r.p(p.p_weird)) switch (r.below(12)) {
            case 0: e.px += 0.005; break;
            case 1: e.px += 0.0001 * static_cast<double>(1 + r.below(99)); break;
            case 2: e.px *= 10; break;
            case 3: e.px = 0.0001; break;
            case 4: e.px = 0.0002 * static_cast<double>(1 + r.below(5)); break;
            case 5: e.px = 0; break;
            case 6: e.px = -e.px; break;
            case 7: e.px += 5e-10; break;
            case 8: e.px -= 5e-10; break;
            case 9: e.px += 2e-9; break;
            case 10: e.px = 1e6; break;
            default: e.px = 1e-6; break;
        }
        e.qty = 100.0 * static_cast<double>(1 + r.below(30));
        if (r.p(p.p_weird)) switch (r.below(8)) {
            case 0: e.qty = static_cast<double>(1 + r.below(99)); break;
            case 1: e.qty += 0.5; break;
            case 2: e.qty = 0; break;
            case 3: e.qty = -100; break;
            case 4: e.qty = 1e-10; break;
            case 5: e.qty = 1e9; break;
            case 6: e.qty = 0.1 * static_cast<double>(1 + r.below(9)); break;
            default: e.qty *= 100; break;
        }
        if (p.space) e.a = pick();
        else if (r.p(p.p_reuse)) e.a = (r.p(0.6) && !dead.empty()) ? dead[r.below(dead.size())] : pick();
        else e.a = ++next_no;
        if (r.p(p.p_weird * 0.2)) e.a = r.p(0.5) ? 0 : -5;
        if (e.a > 0 && !p.space) {
            known.push_back(e.a);
            if (known.size() > 4 * p.target + 1000) {
                const std::size_t k = r.below(known.size());
                known[k] = known.back();
                known.pop_back();
            }
        }
        const bool fresh = e.a > 0 && e.qty > 0 && !b.orders.count(e.a);
        if (p.kind == 1 && fresh && e.type == 0 && r.p(0.3)) {  // SH: the order's trades come before the order, which carries the rest
            const std::int64_t rno = e.buy ? front(b, b.asks) : front(b, b.bids);
            if (rno) {
                ev t;
                t.kind = 1;
                t.a = e.buy ? e.a : rno;
                t.b = e.buy ? rno : e.a;
                t.px = e.px;
                t.qty = r.p(0.5) ? std::min(e.qty, rem_of(b, rno, 100)) : 100;
                pend.push_back(t);
                note_dead(rno);
                e.qty -= t.qty;
                if (!(e.qty > 0)) return;
            }
        }
        pend.push_back(e);
        if (p.kind != 1 && fresh && cross && p.confirm > 0) {  // SZ: the order, then the trades of what it took
            const std::int64_t mkt = e.buy ? hob::ticks(1e6) : 1;
            const std::int64_t own = b.best(e.buy ? hob::bid : hob::ask);
            const std::int64_t px = e.type == 1 ? mkt : e.type == 2 ? (own > 0 ? own : mkt) : hob::ticks(e.px);
            if (px > 0) {
                if (e.buy) predict(b, b.asks, e, px, true);
                else predict(b, b.bids, e, px, false);
            }
        }
    }
    void make_trade(const hob& b) {
        ev e;
        e.kind = 1;
        e.px = static_cast<double>(mid) / p.div;
        const double u = r.uni();
        if (u < 0.30 && !b.h2.empty()) {  // a number with matched qty waiting
            auto it = b.h2.begin();
            std::advance(it, static_cast<long>(r.below(std::min<std::size_t>(b.h2.size(), 3))));
            const std::int64_t k = it->first, other = r.p(0.5) ? pick() : 0;
            auto o = b.orders.find(k);
            const bool isbuy = o != b.orders.end() ? o->second.buy : r.p(0.5);
            static const double f[4] = {0.5, 1.0, 1.0, 2.0};
            e.qty = it->second * f[r.below(4)];
            e.a = isbuy ? k : other;
            e.b = isbuy ? other : k;
        } else if (u < 0.55) {  // the two best orders
            e.a = front(b, b.bids);
            e.b = front(b, b.asks);
            e.qty = std::min(rem_of(b, e.a, 100), rem_of(b, e.b, 100));
            if (r.p(0.3)) e.qty = 100;
            if (r.p(0.2)) (r.p(0.5) ? e.a : e.b) = 0;
            note_dead(e.a);
            note_dead(e.b);
        } else if (u < 0.92) {  // any orders, also deep in the book (this is what purges)
            e.a = r.p(0.8) ? pick() : 0;
            e.b = r.p(0.8) ? pick() : 0;
            e.qty = rem_of(b, e.a ? e.a : e.b, 100.0 * static_cast<double>(1 + r.below(5)));
            if (r.p(0.3)) e.qty = 100;
            note_dead(e.a);
        } else {  // junk
            e.a = r.p(0.5) ? next_no + 5000 + static_cast<std::int64_t>(r.below(1000)) : r.p(0.5) ? 0 : -3;
            e.b = r.p(0.5) ? pick() : 0;
            e.qty = r.p(0.5) ? 100 : r.p(0.5) ? 0 : -100;
        }
        pend.push_back(e);
    }
    void make_cancel(const hob& b) {
        ev e;
        e.kind = 2;
        const double u = r.uni();
        if (u < 0.30 && b.orders.size() > p.target) {  // any known order, in full: keeps the number of known orders bounded
            auto it = b.orders.begin();
            std::advance(it, static_cast<long>(r.below(std::min<std::size_t>(b.orders.size(), 4))));
            e.a = it->first;
            e.qty = 0;
            pend.push_back(e);
            return;
        }
        if (u < 0.75) {
            if (!p.space && !known.empty()) {
                const std::size_t k = r.below(known.size());
                e.a = known[k];
                if (r.p(0.6)) {
                    known[k] = known.back();
                    known.pop_back();
                }
            } else e.a = pick();
        } else if (u < 0.82) e.a = r.p(0.5) ? front(b, b.bids) : front(b, b.asks);
        else if (u < 0.90) e.a = b.h2.empty() ? pick() : b.h2.begin()->first;
        else if (u < 0.96) e.a = next_no + 5000 + static_cast<std::int64_t>(r.below(1000));
        else e.a = r.p(0.5) ? 0 : -1;
        const double rem = rem_of(b, e.a, 100), v = r.uni();
        e.qty = v < 0.4 ? 0 : v < 0.7 ? rem : v < 0.8 ? 100 : v < 0.9 ? rem * 0.5 : rem + 100;
        pend.push_back(e);
    }
    ev next(const hob& b) {
        ++i;
        const double s = 33300.0 + 20700.0 * static_cast<double>(i) / static_cast<double>(n_total);  // 09:15 .. 15:00
        const bool cross = p.kind == 2 ? r.p(0.9) : s >= 34200;
        if (pend.empty()) {
            if (r.p(0.03)) {
                mid += r.p(0.5) ? 1 : -1;
                mid = std::max(p.mid0 * 92 / 100, std::min(p.mid0 * 108 / 100, mid));
            }
            const std::size_t live = b.orders.size();
            const double pa = live < p.target ? 0.60 : 0.30, u = r.uni();
            if (u < pa) make_add(b, cross);
            else if (u < pa + p.p_rand_trade) make_trade(b);
            else make_cancel(b);
        }
        ev e = pend.front();
        pend.pop_front();
        e.s = s;
        e.t = s - 34200.0 + 0.001 * static_cast<double>(r.below(50));
        e.cross = cross;
        const double lsod = s + 0.25;
        e.aos = (34200 <= lsod && lsod <= 41400) || (46800 <= lsod && lsod <= 53820);
        return e;
    }
};

// ---- everything observable, as bit patterns ----
using bitv = std::vector<std::uint64_t>;
static void put(bitv& v, double x) {
    std::uint64_t u;
    std::memcpy(&u, &x, 8);
    v.push_back(u);
}
static void puti(bitv& v, std::int64_t x) { v.push_back(static_cast<std::uint64_t>(x)); }

template <class B>
void dump(const B& b, bitv& v, int nl) {
    v.clear();
    for (int sd = 0; sd < 2; ++sd) {
        const auto side = static_cast<typename B::side_t>(sd);
        b.levels(side, -1, [&](double px, double qty, int cnt, const typename B::level& l) {
            put(v, px);
            put(v, qty);
            puti(v, cnt);
            b.queue(l, [&](const typename B::order& o) {
                puti(v, o.no);
                puti(v, o.px);
                put(v, o.qty);
                put(v, o.rem);
                put(v, o.t);
                put(v, o.s);
                puti(v, (o.buy ? 1 : 0) | (o.in_book ? 2 : 0));
            });
            puti(v, -1);
        });
        puti(v, -2);
        b.levels(side, nl, [&](double px, double qty, int cnt, const typename B::level&) {  // the first nl levels
            put(v, px);
            put(v, qty);
            puti(v, cnt);
        });
        puti(v, -3);
        puti(v, b.best(side));
        put(v, b.total[sd]);
        put(v, b.cx_qty[sd]);
        put(v, b.cx_cnt[sd]);
        put(v, b.cx_age[sd]);
    }
    puti(v, b.bids.empty());
    puti(v, b.asks.empty());
    puti(v, b.last);
    puti(v, b.n_orders);
    puti(v, b.n_fills);
    puti(v, b.n_cancels);
    put(v, b.now_s);
    for (int k = 0; k < 3; ++k) put(v, b.aos_s[k]), put(v, b.aos_n[k]);
    puti(v, b.aos_on);
    put(v, b.rest_no);
    put(v, b.rest_px);
    put(v, b.rest_qty);
    put(v, b.rest_rem);
    put(v, b.rest_buy);
    puti(v, b.last_cx.buy);
    put(v, b.last_cx.px);
    puti(v, b.cx_hit);
    puti(v, b.cx_hits);
    puti(v, b.rec_ctx);
    puti(v, b.n_purged);
    puti(v, b.pre_k);
    puti(v, b.pre_ko);
    puti(v, b.pre_kw);
    put(v, b.pre_bid);
    put(v, b.pre_ask);
    puti(v, b.pre_lvl);
    puti(v, static_cast<std::int64_t>(b.aff.size()));
    for (const auto& a : b.aff) puti(v, a.buy), put(v, a.q), put(v, a.px);
    puti(v, static_cast<std::int64_t>(b.lvl_log.size()));
    for (const auto& x : b.lvl_log) put(v, x.what), put(v, x.no), put(v, x.qty), put(v, x.rem), put(v, x.buy), put(v, x.px);
    puti(v, static_cast<std::int64_t>(b.orders.size()));
    puti(v, static_cast<std::int64_t>(b.h2.size()));
}

static bool same(double a, double b) { return std::memcmp(&a, &b, 8) == 0; }

// the orders by number (also the ones known but not in the book) and the pre-matched table
static const char* tables(const hob& a, const hob_flat& f) {
    if (a.orders.size() != f.orders.size()) return "orders.size";
    for (const auto& [no, o] : a.orders) {
        const auto it = f.orders.find(no);
        if (it == f.orders.end()) return "orders.find";
        const auto& g = it->second;
        if (o.no != g.no || o.px != g.px || !same(o.qty, g.qty) || !same(o.rem, g.rem) || !same(o.t, g.t) || !same(o.s, g.s) || o.buy != g.buy || o.in_book != g.in_book)
            return "order fields";
    }
    if (a.h2.size() != f.h2.size()) return "h2.size";
    for (const auto& [no, q] : a.h2) {
        const auto* h = f.h2.find(no);
        if (!h || !same(q, h->v)) return "h2 value";
    }
    return nullptr;
}

static void print_ev(const ev& e) {
    std::printf("  event: kind=%d a=%lld b=%lld px=%.17g qty=%.17g buy=%d type=%d cross=%d aos=%d t=%.17g s=%.17g\n", e.kind,
                static_cast<long long>(e.a), static_cast<long long>(e.b), e.px, e.qty, e.buy, e.type, e.cross, e.aos, e.t, e.s);
}

static prof make_prof(std::uint64_t seed, long events) {
    prof p;
    p.kind = static_cast<int>(seed % 3);
    const bool reuse = (seed / 3) % 2 == 1;
    static const std::size_t tg[4] = {40, 150, 600, 2000};
    p.target = events >= 500000 ? 200 : tg[(seed / 5) % 4];
    if (seed % 7 == 3) p.div = 1000;
    if (p.kind == 0) {
        p.p_reuse = reuse ? 0.03 : 0;
        p.p_weird = (seed / 6) % 2 ? 0.02 : 0;
    } else if (p.kind == 1) {
        p.p_cross = 0.05;
        p.p_rand_trade = 0.20;
        p.p_reuse = reuse ? 0.03 : 0;
        p.p_weird = (seed / 6) % 2 ? 0.02 : 0;
    } else {
        p.space = 100 + 100 * (seed % 5);
        p.p_weird = 0.15;
        p.p_cross = 0.35;
        p.p_mkt = 0.10;
        p.p_own = 0.08;
        p.confirm = 0.5;
        p.p_rand_trade = 0.20;
        p.width = 8 + static_cast<int>(seed % 4) * 10;
    }
    return p;
}

// the flat book in its different set-ups: lazy, pre-sized, a range too narrow, a step too coarse
static void setup_flat(hob_flat& f, std::uint64_t seed, const prof& p) {
    const double mid = static_cast<double>(p.mid0) / p.div;
    const std::int64_t tick = p.div == 1000 ? 10 : 100;
    switch ((seed / 2) % 5) {
        case 0: break;
        case 1: f.init(mid * 0.9, mid * 1.1, tick, 8192); break;
        case 2: f.init(mid - 0.03, mid + 0.03, tick, 16); f.auto_grid = false; break;
        case 3: f.init(mid - 0.03, mid + 0.03, tick, 16); break;
        default: f.init(mid * 0.8, mid * 1.2, 1000, 64); break;
    }
}

static int run_diff(std::uint64_t seed0, int nseeds, long events) {
    bitv va, vf;
    long total = 0, purged = 0, revived = 0;
    for (int k = 0; k < nseeds; ++k) {
        const std::uint64_t seed = seed0 + static_cast<std::uint64_t>(k);
        const prof p = make_prof(seed, events);
        gen g(seed * 0x2545F4914F6CDD1Dull + 1, p, events);
        hob a;
        hob_flat f;
        setup_flat(f, seed, p);
        rng nlr{seed};
        for (long i = 0; i < events; ++i) {
            const ev e = g.next(a);
            apply(a, e);
            apply(f, e);
            const int nl = static_cast<int>(nlr.below(7));
            dump(a, va, nl);
            dump(f, vf, nl);
            const char* why = nullptr;
            if (va.size() != vf.size()) why = "dump size";
            else if (std::memcmp(va.data(), vf.data(), va.size() * 8) != 0) why = "dump value";
            else why = tables(a, f);
            if (why) {
                std::size_t at = 0;
                while (at < va.size() && at < vf.size() && va[at] == vf[at]) ++at;
                std::printf("DIFF seed=%llu event=%ld: %s (first differing word %zu of %zu / %zu)\n", static_cast<unsigned long long>(seed), i, why, at, va.size(), vf.size());
                print_ev(e);
                return 1;
            }
            a.lvl_log.clear();  // as main.cpp after each event
            f.lvl_log.clear();
        }
        total += events;
        purged += a.n_purged;
        revived += static_cast<long>(f.revive);
        if (events >= 100000)
            std::printf("seed %llu ok: %ld events, profile %d, orders known at end %zu, purged %ld, flat grid %lld..%lld step %lld (%d), far levels %zu/%zu\n",
                        static_cast<unsigned long long>(seed), events, p.kind, a.orders.size(), a.n_purged, static_cast<long long>(f.g_lo),
                        static_cast<long long>(f.g_hi), static_cast<long long>(f.g_step), f.g_n, f.bids.out.size(), f.asks.out.size());
    }
    std::printf("PASS seeds %llu..%llu, %ld events each, %ld events compared, %ld orders purged, %ld re-used numbers that woke old queue entries (purge mode %d, trace %lld)\n",
                static_cast<unsigned long long>(seed0), static_cast<unsigned long long>(seed0 + static_cast<std::uint64_t>(nseeds) - 1), events, total, purged,
                revived, hob::purge_mode(), static_cast<long long>(hob::watch_px()));
    return 0;
}

// ---- the level view: build_lag of the live books against a copy of the book taken at the latest order record ----
static const char* flat_diff(const eng::book_flat& a, const eng::book_flat& b) {
    for (int sd = 0; sd < 2; ++sd) {
        if (a.l[sd].size() != b.l[sd].size()) return sd ? "ask level count" : "bid level count";
        for (std::size_t i = 0; i < a.l[sd].size(); ++i) {
            const auto& x = a.l[sd][i];
            const auto& y = b.l[sd][i];
            if (!same(x.px, y.px)) return "level px";
            if (!same(x.qty, y.qty)) return "level qty";
            if (x.cnt != y.cnt) return "level cnt";
            if (x.b != y.b || x.e != y.e) return "level order range";
        }
        if (a.o[sd].size() != b.o[sd].size()) return "order count";
        for (std::size_t i = 0; i < a.o[sd].size(); ++i) {
            const auto& x = a.o[sd][i];
            const auto& y = b.o[sd][i];
            if (!same(x.t, y.t) || !same(x.s, y.s)) return "order t / s";
            if (!same(x.rem, y.rem)) return "order rem";
        }
    }
    return nullptr;
}

static int run_lag(std::uint64_t seed0, int nseeds, long events) {
    bitv va, vf;
    long total = 0, n_ord = 0, n_pend = 0, n_bite = 0, n_gone = 0, n_savedq = 0, n_ghost = 0, n_jord = 0, purged = 0, revived = 0, max_j = 0;
    eng::book_flat R, A, F, C;
    for (int k = 0; k < nseeds; ++k) {
        const std::uint64_t seed = seed0 + static_cast<std::uint64_t>(k);
        const prof p = make_prof(seed, events);
        gen g(seed * 0x2545F4914F6CDD1Dull + 1, p, events);
        hob a;
        hob_flat f;
        setup_flat(f, seed, p);
        a.jn.on = f.jn.on = true;
        hob ref = a;  // the reference book as the latest order record left it
        R.build(ref);
        rng dr{seed * 77 + 5};
        // how often an order record comes: every order (0), also some cancels as SH delete records (1), or rarely, so that
        // long runs of trades and cancels pile up in the journal (2)
        const int mode = static_cast<int>((seed / 4) % 3);
        for (long i = 0; i < events; ++i) {
            const ev e = g.next(a);
            apply(a, e);
            apply(f, e);
            bool ordk = e.kind == 0;
            if (mode == 1 && e.kind == 2 && dr.p(0.3)) ordk = true;
            if (mode == 2 && ordk && !dr.p(0.05)) ordk = false;  // (an order applied without the view's refresh: the copy must then be retaken)
            if (e.kind == 0 && !ordk) {  // not an order record for the view: start over from here, the journal does not cover adds
                a.jn.clear();
                f.jn.clear();
                ref = a;
                R.build(ref);
            }
            if (ordk) {
                a.jn.clear();
                f.jn.clear();
                ref = a;
                R.build(ref);
                ++n_ord;
            }
            A.build_lag(a);
            F.build_lag(f);
            const char* why = flat_diff(R, A);
            const char* who = "node book";
            if (!why) why = flat_diff(R, F), who = "flat book";
            if (!why && (i & 63) == 0) {  // the journal must not move the books themselves
                dump(a, va, 3);
                dump(f, vf, 3);
                if (va != vf) why = "dump", who = "node vs flat";
                else if ((why = tables(a, f))) who = "node vs flat";
            }
            if (why) {
                std::printf("LAG DIFF seed=%llu event=%ld (%s): %s; journal %zu orders, %zu levels, slow %d\n", static_cast<unsigned long long>(seed), i, who, why,
                            f.jn.O.size(), f.jn.L.size(), f.lag_slow());
                print_ev(e);
                return 1;
            }
            if (f.jn.pending()) {
                ++n_pend;
                C.build(a);
                if (flat_diff(R, C)) ++n_bite;
                n_ghost += !f.lag_slow();
                max_j = std::max(max_j, static_cast<long>(f.jn.O.size()));
            }
            a.lvl_log.clear();
            f.lvl_log.clear();
            if (a.jn.O.size() != f.jn.O.size() || a.jn.L.size() != f.jn.L.size()) {
                std::printf("LAG DIFF seed=%llu event=%ld: journal sizes node %zu / %zu, flat %zu / %zu\n", static_cast<unsigned long long>(seed), i, a.jn.O.size(),
                            a.jn.L.size(), f.jn.O.size(), f.jn.L.size());
                return 1;
            }
            if (e.kind != 0) {
                n_jord += static_cast<long>(f.jn.O.size());
                for (const auto& x : f.jn.L) n_savedq += x.has_q;
                for (const auto& x : f.jn.L) n_gone += x.has_q && f.find_level(static_cast<hob_flat::side_t>(x.side), x.px) < 0;
            }
        }
        total += events;
        purged += a.n_purged;
        revived += static_cast<long>(f.revive);
    }
    std::printf("PASS lag seeds %llu..%llu, %ld events each: %ld events compared (node and flat book, every level px / qty / cnt, every order t / s / rem, bit for bit), "
                "%ld order records; %ld checks with a journal pending, %ld of them where the level view differs from the live book; summed over checks: %ld journaled "
                "orders (most at once %ld), %ld saved queues, %ld erased levels put back, %ld checks on the short path of the flat book (no re-used number so far); %ld orders purged, %ld re-used numbers "
                "woke old entries (purge mode %d, ahead mode %d)\n",
                static_cast<unsigned long long>(seed0), static_cast<unsigned long long>(seed0 + static_cast<std::uint64_t>(nseeds) - 1), events, total, n_ord, n_pend,
                n_bite, n_jord, max_j, n_savedq, n_gone, n_ghost, purged, revived, hob::purge_mode(), hob::ahead_mode());
    return 0;
}

// ---- timing: the same stream through each book, ns per event ----
struct stat {
    double med, p99, max, mean;
    long allocs;
};
template <class B>
stat time_book(B& b, const std::vector<ev>& evs, std::vector<std::uint32_t>& ns) {
    using clk = std::chrono::steady_clock;
    const long a0 = g_allocs;
    const auto t00 = clk::now();
    for (std::size_t i = 0; i < evs.size(); ++i) {
        const auto t0 = clk::now();
        apply(b, evs[i]);
        const auto t1 = clk::now();
        ns[i] = static_cast<std::uint32_t>(std::min<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count(), 4000000000LL));
    }
    const auto t11 = clk::now();
    stat s;
    s.allocs = g_allocs - a0;
    s.mean = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t11 - t00).count()) / static_cast<double>(evs.size());
    std::sort(ns.begin(), ns.end());
    s.med = ns[ns.size() / 2];
    s.p99 = ns[ns.size() * 99 / 100];
    s.max = ns.back();
    return s;
}
template <class B>
double time_plain(B& b, const std::vector<ev>& evs) {  // no clock call per event
    using clk = std::chrono::steady_clock;
    const auto t0 = clk::now();
    for (const ev& e : evs) apply(b, e);
    return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(clk::now() - t0).count()) / static_cast<double>(evs.size());
}

static int run_time(long events, std::size_t target, int width) {
    prof p;
    p.kind = 0;
    p.target = target;
    p.width = width;
    p.confirm = 1.0;
    p.p_rand_trade = 0.01;
    std::vector<ev> evs;
    evs.reserve(static_cast<std::size_t>(events));
    std::size_t max_known = 0, lv_sum = 0;
    {
        gen g(12345, p, events);
        hob a;
        for (long i = 0; i < events; ++i) {
            evs.push_back(g.next(a));
            apply(a, evs.back());
            max_known = std::max(max_known, a.orders.size());
            lv_sum += a.bids.size() + a.asks.size();
        }
    }
    long cnt[3] = {0, 0, 0};
    for (const ev& e : evs) ++cnt[e.kind];
    std::printf("timing stream: %ld events (%ld orders, %ld trades, %ld cancels), most orders known %zu, mean levels (both sides) %.0f\n", events, cnt[0], cnt[1],
                cnt[2], max_known, static_cast<double>(lv_sum) / static_cast<double>(events));
    std::vector<std::uint32_t> ns(evs.size());
    const double mid = static_cast<double>(p.mid0) / p.div;
    bitv va, vf;
    for (int rep = 0; rep < 3; ++rep) {
        hob a;
        const stat sa = time_book(a, evs, ns);
        hob_flat f;
        f.init(mid * 0.8, mid * 1.2, 100, max_known * 2 + 1024);
        const stat sf = time_book(f, evs, ns);
        hob_flat fl;  // not pre-sized
        const stat sl = time_book(fl, evs, ns);
        hob a2;
        const double pa = time_plain(a2, evs);
        hob_flat f2;
        f2.init(mid * 0.8, mid * 1.2, 100, max_known * 2 + 1024);
        const double pf = time_plain(f2, evs);
        dump(a, va, 3);
        dump(f, vf, 3);
        const bool ok = va == vf && !tables(a, f) && !tables(a2, f2) && !tables(a, fl);
        std::printf("run %d  ns/event            median    p99       max   mean  mean(no per-event clock)  allocations\n", rep);
        std::printf("  hob (std::map)        %8.0f %6.0f %9.0f %6.1f %8.1f %20ld\n", sa.med, sa.p99, sa.max, sa.mean, pa, sa.allocs);
        std::printf("  hob_flat, init()      %8.0f %6.0f %9.0f %6.1f %8.1f %20ld\n", sf.med, sf.p99, sf.max, sf.mean, pf, sf.allocs);
        std::printf("  hob_flat, no init()   %8.0f %6.0f %9.0f %6.1f %8s %20ld\n", sl.med, sl.p99, sl.max, sl.mean, "-", sl.allocs);
        std::printf("  end states equal: %s\n", ok ? "yes" : "NO");
        if (!ok) return 1;
    }
    return 0;
}

// ---- what the level view costs on the flat book: the journal per event, and build_lag against build per call ----
static int run_lagtime(long events, std::size_t target, int width) {
    using clk = std::chrono::steady_clock;
    auto ns = [](clk::time_point a, clk::time_point b) { return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count()); };
    prof p;
    p.kind = 0;
    p.target = target;
    p.width = width;
    p.confirm = 1.0;
    p.p_rand_trade = 0.01;
    std::vector<ev> evs;
    evs.reserve(static_cast<std::size_t>(events));
    std::size_t max_known = 0;
    {
        gen g(12345, p, events);
        hob a;
        for (long i = 0; i < events; ++i) {
            evs.push_back(g.next(a));
            apply(a, evs.back());
            max_known = std::max(max_known, a.orders.size());
        }
    }
    const double mid = static_cast<double>(p.mid0) / p.div;
    for (int rep = 0; rep < 3; ++rep) {
        double t_ev[2];
        for (int on = 0; on < 2; ++on) {  // the events alone: journal off / on (cleared after every order)
            hob_flat f;
            f.init(mid * 0.8, mid * 1.2, 100, max_known * 2 + 1024);
            f.jn.on = on != 0;
            const auto t0 = clk::now();
            for (const ev& e : evs) {
                apply(f, e);
                if (e.kind == 0) f.jn.clear();
            }
            t_ev[on] = ns(t0, clk::now()) / static_cast<double>(evs.size());
        }
        hob_flat f;
        f.init(mid * 0.8, mid * 1.2, 100, max_known * 2 + 1024);
        f.jn.on = true;
        eng::book_flat C, A;
        double t_b = 0, t_l = 0, n_o = 0, n_j = 0;
        long n = 0, k = 0;
        for (const ev& e : evs) {
            apply(f, e);
            if (e.kind == 0) f.jn.clear();
            if (!f.jn.pending() || ++k % 8) continue;  // a "row": every 8th event that leaves something pending
            const auto t0 = clk::now();
            C.build(f);
            const auto t1 = clk::now();
            A.build_lag(f);
            const auto t2 = clk::now();
            t_b += ns(t0, t1);
            t_l += ns(t1, t2);
            n_o += static_cast<double>(C.o[0].size() + C.o[1].size());
            n_j += static_cast<double>(f.jn.O.size());
            ++n;
        }
        const double dn = static_cast<double>(n ? n : 1);
        std::printf("run %d: events %.1f ns each with the journal off, %.1f on; %ld rows with a journal pending (mean %.0f resting orders, %.1f journaled): "
                    "build %.0f ns, build_lag %.0f ns per row\n", rep, t_ev[0], t_ev[1], n, n_o / dn, n_j / dn, t_b / dn, t_l / dn);
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 5 && std::strcmp(argv[1], "diff") == 0) return run_diff(std::strtoull(argv[2], nullptr, 10), std::atoi(argv[3]), std::atol(argv[4]));
    if (argc >= 5 && std::strcmp(argv[1], "lag") == 0) return run_lag(std::strtoull(argv[2], nullptr, 10), std::atoi(argv[3]), std::atol(argv[4]));
    if (argc >= 3 && std::strcmp(argv[1], "lagtime") == 0)
        return run_lagtime(std::atol(argv[2]), argc >= 4 ? static_cast<std::size_t>(std::atol(argv[3])) : 5000, argc >= 5 ? std::atoi(argv[4]) : 150);
    if (argc >= 3 && std::strcmp(argv[1], "time") == 0)
        return run_time(std::atol(argv[2]), argc >= 4 ? static_cast<std::size_t>(std::atol(argv[3])) : 5000, argc >= 5 ? std::atoi(argv[4]) : 150);
    std::printf("usage: hob_diff diff | lag <first seed> <seeds> <events per seed> | hob_diff time | lagtime <events> [orders] [ticks per side]\n");
    return 2;
}
