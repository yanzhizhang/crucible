// hob: one stock's order-level book as PM keeps it (misc::ob: order entry 0x887a0, trade entry 0x871d0, cancel 0x88020,
// reduce 0x87310), full depth, with every resting order's arrival time and its place in its level's queue.
// The rule (docs/specs/BOOK.md): no price cage. An order whose exchange time of day is >= 09:30:00 and whose price crosses
// the opposite best is matched AT ORDER TIME against the opposite book (best level first, queue order); both order numbers
// get h2[no] += matched ("pre-matched") and the remainder rests. Before 09:30 an order only rests. A trade or cancel record
// first drains h2[no]; only what is left of it reduces the order. A trade for an unknown number with no h2 entry is dropped.
// Market orders ride the limit path at a fixed price (buy 1e6, sell 1e-6), best-own takes its side's best (the market price
// when that side is empty). A level is removed when its order count reaches 0.
#pragma once
#include <string>
#include <cstdlib>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace eng {

// PM keeps the zzuc resting-size sum (aos_s) in an int32 that wraps at 2^31 (000002 1201: bin0 crosses 2^31 at 13:09 and bin2 at
// 13:41, exactly where zzuc.d and zzuc.c / .f go wrong and flip sign; relay 2026-12-12). The wrap is the default (7 days: 1201
// 29392 -> 23960, nothing worse); CRUCIBLE_AOS_INT32=0 keeps the 64-bit sum (PM_QUIRKS 33).
inline bool aos_wrap() {
    static const bool v = [] { const char* e = std::getenv("CRUCIBLE_AOS_INT32"); return !(e && *e == '0'); }();
    return v;
}
inline double wrap_int32(double x) {  // two's-complement wrap of an integer-valued double
    return static_cast<double>(static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::int64_t>(x))));
}

struct hob_node {
    enum side_t { bid = 0, ask = 1 };
    enum ord_t { limit = 0, market = 1, best_own = 2 };
    struct order {
        std::int64_t no = 0, px = 0;  // px in 1e-4 yuan ticks
        double qty = 0, rem = 0;
        double t = 0, s = 0;          // arrival: trading clock of local receipt, exchange second of day
        double ls = 0;                // arrival local second of day (unclamped; CRUCIBLE_ZZYJ_AGE)
        bool buy = false, in_book = false;
    };
    struct level {
        double qty = 0;
        int cnt = 0;
        std::vector<std::int64_t> q;  // order numbers in arrival order; stale entries are skipped and compacted lazily
        std::size_t stale = 0;
    };
    using bid_map = std::map<std::int64_t, level, std::greater<std::int64_t>>;  // best (highest) first
    using ask_map = std::map<std::int64_t, level>;                              // best (lowest) first

    std::unordered_map<std::int64_t, order> orders;
    bid_map bids;
    ask_map asks;
    double total[2] = {0, 0};
    std::int64_t last = 0;  // last trade price (ticks)
    long n_orders = 0, n_fills = 0, n_cancels = 0;
    int ev_mkt = 0;   // market of the record being applied (hob_flat CRUCIBLE_H3; unused here)
    double ev_s = 0;  // exchange second of the record being applied (the trade-price level drop, continuous session only)
    double now_s = 0;  // exchange second of the stock's latest event (the "now" of a slot-7 walk)
    double snap_bid = 0, snap_ask = 0;  // the latest snapshot's bid1 / ask1 price (CRUCIBLE_BESTOWN_SNAP)
    // ZZAA slot 4 (docs/specs/ZZAA.md): per side (0 = buy, 1 = sell) all-day cancelled qty, count and resting-time sum
    double cx_qty[2] = {0, 0}, cx_cnt[2] = {0, 0}, cx_age[2] = {0, 0};
    // misc::hob::AOS: the sizes (truncated to int) of the orders that come to rest, the remainder after the order-time cross:
    // [1] = sells (asks), [2] = buys (bids), [0] = both; sums and counts only grow. Only while aos_on (local tod in the AOS
    // session window). Matches push nothing. 1204: zzuc.c / d / f pearson 1.0000, exact .993 (ZZUG's ab / a / b = both / ask / bid).
    double aos_s[3] = {0, 0, 0}, aos_n[3] = {0, 0, 0};
    double aos_q[3] = {0, 0, 0};  // sums of squared sizes, read only by the CRUCIBLE_ZZUC_DUMP probe
    bool aos_on = false;
    double rest_no = 0, rest_px = 0, rest_qty = 0, rest_rem = 0, rest_buy = 0;  // the latest order that came to rest (trace)
    void aos(int k, double q) {
        if (!aos_on) return;
        const double x = static_cast<double>(static_cast<std::int32_t>(q));
        aos_s[k] += x; aos_n[k] += 1.0; aos_s[0] += x; aos_n[0] += 1.0;
        aos_q[k] += x * x; aos_q[0] += x * x;
        if (aos_wrap()) aos_s[k] = wrap_int32(aos_s[k]), aos_s[0] = wrap_int32(aos_s[0]);
    }
    struct cx_info {
        bool buy = false;
        double px = 0;  // the cancelled order's price (yuan)
        double rpx = 0;  // its record price (hob_flat fills it; unused in the node book)
        bool mkt = false;  // it was a market order (hob_flat fills it)
    } last_cx;
    bool cx_hit = false;  // the latest cancel record found its order (last_cx is that order's)
    long cx_hits = 0;  // cancels that hit a live order (ZZSF's slot-4 trigger)

    static std::int64_t ticks(double px) { return std::llround(px * 1e4); }
    static double yuan(std::int64_t t) { return static_cast<double>(t) / 1e4; }

    std::int64_t best(side_t sd) const {
        if (sd == bid) return bids.empty() ? 0 : bids.begin()->first;
        return asks.empty() ? 0 : asks.begin()->first;
    }

    template <class M>
    static void put(M& m, order& o) {
        auto& l = m[o.px];
        l.qty += o.rem;
        ++l.cnt;
        l.q.push_back(o.no);
    }
    void enter(order& o) {
        o.in_book = true;
        total[o.buy ? bid : ask] += o.rem;
        if (o.buy) put(bids, o);
        else put(asks, o);
    }
    // When a TRADE record (not an order-time cross) empties and erases the level of a resting order at price P, PM's book
    // also erases the levels of that side that are BETTER than P, with the orders in them: they stay known by number but no
    // cross can reach them again. 002384 1204 09:38:39: a trade at 92.24 empties that level and the 92.23 level, holding two
    // live orders (200 shares the exchange fills 20 ms later), is gone; the next crossing buy starts at 92.26. With it the
    // order-time crosses of the day equal PM's for all 306,008 aggressors (33 differed). A cancel record does not purge.
    // PM quirk (PM_QUIRKS.md #22). CRUCIBLE_BOOK_PURGE = off: no purge; = trade: on every trade-record reduction, the level
    // emptied or not (no day seen so far separates it from the default).
    static int purge_mode() {
        static const int v = [] {
            const char* e = std::getenv("CRUCIBLE_BOOK_PURGE");
            const std::string x(e ? e : "");
            return x == "off" ? 0 : x == "trade" ? 3 : 1;
        }();
        return v;
    }
    int rec_ctx = 0;  // what is reducing right now: 0 an order-time cross, 1 a trade record, 2 a cancel record
    long n_purged = 0;
    std::int32_t sid = 0;  // the stock, for traces only (as hob_flat)
    // When a TRADE record reduces a resting order X, PM's book drops every order queued AHEAD of X in X's own level, with
    // its quantity: the fill implies they are gone. They stay known by number, as in purge_better. It bites only when X is
    // not at the head, which the days seen show for one case: X is a best-own order that PM priced at its side's best while
    // the exchange fills it at another price (000988 1203 09:45:32.5: book 80.42, fills at 80.39; 1204 09:46:44.3: 79.78 /
    // 79.72). With it 000988 equals PM take for take on both days and zzuc.c / d / f, zzqo.c reach 1.000 (PM_QUIRKS-style
    // behaviour: reproduced, not corrected). CRUCIBLE_BOOK_AHEAD = off: none; = px: only when the trade's price differs from
    // X's book price (grades the same as the default on 1203 / 1204).
    static int ahead_mode() {
        static const int v = [] {
            const char* e = std::getenv("CRUCIBLE_BOOK_AHEAD");
            const std::string x(e ? e : "");
            return x == "off" ? 0 : x == "px" ? 2 : x == "own" ? 1 : 6;
        }();
        return v;
    }
    // default (cont): a continuous-session trade (exch 09:30-14:57) whose price is not X's resting price also drops the
    // queue in the TRADE price's level, the whole level when X is not in it (PM_QUIRKS 34; 002384 1201, 300122 1208)
    void drop_ahead(const order& x, std::int64_t at_px = 0) {
        const std::int64_t lpx = at_px > 0 ? at_px : x.px;
        level* l = nullptr;
        if (x.buy) {
            if (auto it = bids.find(lpx); it != bids.end()) l = &it->second;
        } else if (auto it = asks.find(lpx); it != asks.end()) l = &it->second;
        if (!l) return;
        for (std::int64_t no : l->q) {
            if (no == x.no) break;
            auto o = orders.find(no);
            if (o == orders.end() || !o->second.in_book) continue;  // a stale entry
            if (o->second.px != lpx) continue;  // an entry whose order now rests at another price (300122 1208: 20429270 at 14.34)
            order& y = o->second;
            total[y.buy ? bid : ask] -= y.rem;
            l->qty -= y.rem;
            --l->cnt;
            ++l->stale;
            y.in_book = false;
            ++n_purged;
            if (watch_px() != 0) lvl_log.push_back({3.0, static_cast<double>(no), y.rem, 0.0, y.buy ? 1.0 : 0.0, yuan(y.px)});
        }
    }
    template <class M>
    void purge_better(M& m, typename M::iterator it) {
        for (auto j = m.begin(); j != it;) {
            for (std::int64_t no : j->second.q)
                if (auto o = orders.find(no); o != orders.end() && o->second.in_book) {
                    total[o->second.buy ? bid : ask] -= o->second.rem;
                    o->second.in_book = false;
                    ++n_purged;
                    // trace what = 3: this order leaves the book with its level (qty = what it still held)
                    if (watch_px() != 0) lvl_log.push_back({3.0, static_cast<double>(no), o->second.rem, 0.0, o->second.buy ? 1.0 : 0.0, yuan(o->second.px)});
                }
            j = m.erase(j);
        }
    }
    template <class M>
    void take(M& m, std::int64_t px, double qty, bool leaves) {
        auto it = m.find(px);
        if (it == m.end()) return;
        it->second.qty -= qty;
        const int pm = purge_mode();
        if (pm == 3 && rec_ctx == 1) purge_better(m, it);
        if (!leaves) return;
        ++it->second.stale;
        if (--it->second.cnt <= 0) {
            if (pm == 1 && rec_ctx == 1) purge_better(m, it);
            m.erase(it);
        } else if (it->second.stale * 2 > it->second.q.size()) {
            it->second.stale = 0;
            compact(it->second);
        }
    }
    // trace of one price level (CRUCIBLE_TRACE_PX=<yuan>) or of every level (=all): every order entering a level and every
    // reduction of an order on it
    struct lvl_ev {
        double what, no, qty, rem, buy, px;  // what: 1 = enters the level, 2 = reduced (rem = what is left)
    };
    std::vector<lvl_ev> lvl_log;
    static std::int64_t watch_px() {
        static const std::int64_t v = [] {
            const char* e = std::getenv("CRUCIBLE_TRACE_PX");
            return !e ? std::int64_t{0} : std::string(e) == "all" ? std::int64_t{-1} : ticks(std::atof(e));
        }();
        return v;
    }
    static bool watched(std::int64_t px) { return watch_px() < 0 || (watch_px() > 0 && px == watch_px()); }
    void reduce(order& o, double qty, bool leaves) {
        if (watched(o.px)) lvl_log.push_back({2.0, static_cast<double>(o.no), qty, o.rem, o.buy ? 1.0 : 0.0, yuan(o.px)});
        total[o.buy ? bid : ask] -= qty;
        if (leaves) o.in_book = false;  // before take(): a compaction there must see it gone
        if (o.buy) take(bids, o.px, qty, leaves);
        else take(asks, o.px, qty, leaves);
    }
    void compact(level& l) const {
        auto alive = [&](std::int64_t no) {
            auto it = orders.find(no);
            return it != orders.end() && it->second.in_book;
        };
        l.q.erase(std::remove_if(l.q.begin(), l.q.end(), [&](std::int64_t no) { return !alive(no); }), l.q.end());
    }

    // What the latest order record left in the book: its remainder that came to rest (none when it was fully matched).
    // Cleared by every book call; ZZQO reads it in its order hook.
    struct touched {
        bool buy;
        double q, px;
    };
    std::vector<touched> aff;
    std::unordered_map<std::int64_t, double> h2;  // order number -> qty matched at order time, not yet confirmed by trades
    // An order arrives. cross_now = PM's one gate (slot 3 0x898e0 sets it per record, 0x887a0 tests it before the cross): time
    // of day of rec+0x20 (the exchange stamp) >= 09:30:00; before that an order only rests. No lunch / 14:57 gate.
    // ZZHO's count, taken on the book as it stands BEFORE the record is applied (PM's slots run before the book's): pre_k =
    // the levels of the record's OWN side priced strictly better than its price (buy: bids above p, sell: asks below p), for
    // a new order and for a cancel alike, capped at 10. pre_ko / pre_kw (trace only): the opposite side's levels strictly
    // inside the price / the own side's levels strictly worse.
    int pre_k = 0, pre_ko = 0, pre_kw = 0;
    // the book as a new order found it (before it is applied), for the families whose slot runs before the book's: the bests
    // (levels priced exactly at the market-order prices skipped, as ZZSO's mid does) and the 0-based index of the level at the
    // order's own price on its own side (-1 = no such level yet)
    double pre_bid = 0, pre_ask = 0;
    int pre_lvl = -1;
    void pre_state(bool buy, double p) {
        pre_bid = pre_ask = 0;
        for (const auto& [px, l] : bids)
            if (yuan(px) != 1e-6) { pre_bid = yuan(px); break; }
        for (const auto& [px, l] : asks)
            if (yuan(px) != 1e-6) { pre_ask = yuan(px); break; }
        pre_lvl = -1;
        int k = 0;
        auto scan = [&](const auto& m) {
            for (const auto& [px, l] : m) {
                if (std::fabs(yuan(px) - p) < 1e-9) { pre_lvl = k; break; }
                ++k;
            }
        };
        if (buy) scan(bids);
        else scan(asks);
    }
    template <class M>
    int count_worse(const M& m, double p, bool above) const {  // from the far end of the side toward the price
        int k = 0;
        for (auto it = m.rbegin(); it != m.rend(); ++it) {
            if (above ? !(p < yuan(it->first)) : !(yuan(it->first) < p)) break;
            if (++k >= 10) break;
        }
        return k;
    }
    template <class M>
    int count_inside(const M& m, double p, bool below) const {
        int k = 0;
        for (const auto& [px, l] : m) {
            if (below ? !(yuan(px) < p) : !(p < yuan(px))) break;
            if (++k >= 10) break;
        }
        return k;
    }
    void add(std::int64_t no, double px_yuan, double qty, bool buy, int type, double t, double s, bool cross_now, double ls = 0) {
        ++n_orders;
        aff.clear();
        pre_k = buy ? count_inside(bids, px_yuan, false) : count_inside(asks, px_yuan, true);
        pre_state(buy, px_yuan);
        pre_ko = buy ? count_inside(asks, px_yuan, true) : count_inside(bids, px_yuan, false);
        pre_kw = buy ? count_worse(bids, px_yuan, false) : count_worse(asks, px_yuan, true);
        if (no <= 0 || qty <= 0) return;
        if (orders.count(no)) return;
        order o;
        o.no = no;
        o.qty = o.rem = qty;
        o.buy = buy;
        o.t = t;
        o.s = s;
        o.ls = ls;
        // type 1 (market) rides the limit path at a fixed price: buy 1e6 (0x176488), sell 1e-6 (0x176490; kept here as one
        // tick, the smallest price the tick grid holds); type 2 (best own) = the own side's best, or the market price when
        // the own side is empty
        const std::int64_t mkt = buy ? ticks(1e6) : 1;
        o.px = type == market ? mkt : type == best_own ? (best(buy ? bid : ask) > 0 ? best(buy ? bid : ask) : mkt) : ticks(px_yuan);
        // probe CRUCIBLE_BESTOWN_SNAP=1: a best-own order takes its own side's best from the latest SNAPSHOT (bid1 / ask1), not the
        // book (002384 1201 / 300122 1208: our book priced the U sell one tick above its fills, and zzqo / zzuc break there)
        static const bool bo_snap = [] { const char* e = std::getenv("CRUCIBLE_BESTOWN_SNAP"); return e && *e == '1'; }();
        if (bo_snap && type == best_own) {
            const double sp = buy ? snap_bid : snap_ask;
            if (sp > 0) o.px = ticks(sp);
        }
        if (o.px > 0 && cross_now) {  // the cross: opposite best level first, its orders in queue order
            for (;;) {
                if (o.rem <= 1e-9) break;
                const std::int64_t ob = best(buy ? ask : bid);
                if (ob <= 0 || (buy ? o.px < ob : o.px > ob)) break;
                std::int64_t rno = 0;
                if (buy) {
                    for (std::int64_t x : asks.begin()->second.q)
                        if (auto it = orders.find(x); it != orders.end() && it->second.in_book) { rno = x; break; }
                } else {
                    for (std::int64_t x : bids.begin()->second.q)
                        if (auto it = orders.find(x); it != orders.end() && it->second.in_book) { rno = x; break; }
                }
                if (rno == 0) {  // a level with no live order: drop it and go on
                    if (buy) asks.erase(asks.begin());
                    else bids.erase(bids.begin());
                    continue;
                }
                auto rit = orders.find(rno);
                order& r = rit->second;
                const double m = std::min(o.rem, r.rem);
                h2[rno] += m;
                h2[no] += m;
                r.rem -= m;
                o.rem -= m;
                reduce(r, m, r.rem <= 1e-9);
                if (r.rem <= 1e-9) orders.erase(rit);
            }
            if (o.rem <= 1e-9) return;
        }
        auto& slot = orders.emplace(no, o).first->second;
        if (slot.px > 0) {
            enter(slot);
            if (watched(slot.px)) lvl_log.push_back({1.0, static_cast<double>(no), slot.qty, slot.rem, slot.buy ? 1.0 : 0.0, yuan(slot.px)});
            aos(slot.buy ? 2 : 1, slot.rem);
            rest_no = static_cast<double>(no), rest_px = yuan(slot.px), rest_qty = slot.qty, rest_rem = slot.rem, rest_buy = slot.buy ? 1.0 : 0.0;
            aff.push_back({slot.buy, slot.rem, yuan(slot.px)});
        }
    }
    void fill(std::int64_t no, std::int64_t px, double qty) {
        if (no <= 0) return;
        auto it = orders.find(no);
        auto h = h2.find(no);
        if (it == orders.end()) {
            if (h != h2.end()) {
                h->second -= qty;
                if (h->second <= 1e-9) h2.erase(h);
            }
            return;
        }
        if (h != h2.end()) {
            if (qty < h->second) {
                h->second -= qty;
                return;
            }
            qty -= h->second;
            h2.erase(h);
        }
        order& o = it->second;
        const double q = std::min(qty, o.rem);
        o.rem -= q;
        if (o.in_book) {
            if (const int am = ahead_mode(); am == 1 || (am == 2 && px != o.px) || am == 6) drop_ahead(o);
            if (ahead_mode() == 6 && px != o.px && ev_s >= 34200 && ev_s < 53820) drop_ahead(o, px);
            rec_ctx = 1;
            reduce(o, q, o.rem <= 1e-9);
            rec_ctx = 0;
        }
        if (o.rem <= 1e-9) orders.erase(it);
    }
    // A cancel (slot 4 0x88020) is a trade without a counterparty: drain h2 first, then the same reduce.
    void cancel(std::int64_t no, double qty, double s) {
        ++n_cancels;
        aff.clear();
        cx_hit = false;
        pre_k = 0;
        if (no <= 0) return;
        auto it = orders.find(no);
        if (it != orders.end()) {  // ZZAA's cancel statistics, as cancel()
            const order& o = it->second;
            const double q = qty > 0 ? std::min(qty, o.rem) : o.rem;
            const int sd = o.buy ? 0 : 1;
            cx_qty[sd] += q;
            cx_cnt[sd] += 1;
            cx_age[sd] += s - o.s;
            last_cx.buy = o.buy;
            last_cx.px = yuan(o.px);
            pre_k = o.buy ? count_inside(bids, yuan(o.px), false) : count_inside(asks, yuan(o.px), true);
            cx_hit = true;
            ++cx_hits;
        }
        double left = qty > 0 ? qty : (it != orders.end() ? it->second.rem : 0.0);
        if (auto h = h2.find(no); h != h2.end()) {
            if (h->second >= left) {
                h->second -= left;
                if (h->second <= 1e-9) h2.erase(h);
                return;
            }
            left -= h->second;
            h2.erase(h);
        }
        if (it == orders.end()) return;  // unknown number: dropped
        order& o = it->second;
        const double q = std::min(left, o.rem);
        o.rem -= q;
        if (o.in_book) {
            rec_ctx = 2;
            reduce(o, q, o.rem <= 1e-9);
            rec_ctx = 0;
        }
        if (o.rem <= 1e-9) orders.erase(it);
    }
    void trade(std::int64_t buy_no, std::int64_t sell_no, double px_yuan, double qty) {
        ++n_fills;
        aff.clear();
        const std::int64_t px = ticks(px_yuan);
        fill(buy_no, px, qty);
        fill(sell_no, px, qty);
        last = px;
    }

    // Walk the first nlvl levels (nlvl < 0 = all) of one side, best first: f(price yuan, level qty, level count, orders).
    template <class F>
    void levels(side_t sd, int nlvl, F&& f) const {
        auto go = [&](const auto& m) {
            int k = 0;
            for (const auto& [px, l] : m) {
                if (nlvl >= 0 && k++ >= nlvl) break;
                f(yuan(px), l.qty, l.cnt, l);
            }
        };
        if (sd == bid) go(bids);
        else go(asks);
    }
    // The live orders of one level, queue order: g(order).
    template <class G>
    void queue(const level& l, G&& g) const {
        for (std::int64_t no : l.q) {
            auto it = orders.find(no);
            if (it != orders.end() && it->second.in_book) g(it->second);
        }
    }
};

}  // namespace eng

// The engine runs on hob_flat (flat arrays, no allocation per event): checked equal to hob_node event by event in
// tests/hob_diff.cpp, and the whole graded matrix bit-identical on 1203 and 1204 (300 stocks). hob_node stays as the
// readable reference; -DCRUCIBLE_HOB_NODE builds the engine on it.
#ifdef CRUCIBLE_HOB_NODE
namespace eng {
using hob = hob_node;
}
#else
#define CRUCIBLE_HOB_FLAT 1
#include "hob_flat.hpp"
namespace eng {
using hob = hob_flat;
}
#endif

namespace eng {

// The book's resting orders copied once per scored row into flat arrays, in exactly the order hob::levels + hob::queue walk
// them (levels best first, each level's queue in arrival order). ZZAG / ZZIE / ZZYJ / ZZHI read this instead of walking the
// book (and one hash lookup per order) once per term: same orders, same order, so every sum is accumulated identically.
struct book_flat {
    struct ord {
        double t, s, rem, ls;  // arrival trading clock (local), arrival exchange second, remaining qty, arrival local second
    };
    struct lvl {
        double px, qty;  // yuan, level qty
        int cnt;
        std::uint32_t b, e;  // this level's orders: o[side][b .. e)
    };
    std::vector<ord> o[2];  // indexed by hob::side_t (bid = 0, ask = 1)
    std::vector<lvl> l[2];
    bool valid = false;
    // Incremental (hob_flat): a level whose version is unchanged since the last build of the same book copies its orders from
    // the previous build instead of walking its queue. Full walk on another book, after a revive, or while a slot is queued
    // twice (a re-used number: one order's change can then show in two levels). Same orders, same order: bit-identical.
    struct seg {
        std::uint64_t ver;
        std::uint32_t b, e;
    };
    std::vector<ord> prev[2];
    std::vector<seg> cache;  // by level index
    const void* src = nullptr;
    std::uint64_t src_revive = 0, src_gen = 0;
    static bool incremental() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_FLAT_INC"); return !(e && *e == '0'); }();
        return v;
    }
    void build(const hob& bk) {
#ifdef CRUCIBLE_HOB_FLAT
        const bool reuse = incremental() && src == &bk && src_revive == bk.revive && bk.orders.multi == 0 && src_gen == bk.orders.multi_gen;
        if (incremental() && bk.lv.size() > cache.size()) cache.resize(bk.lv.size(), seg{0, 0, 0});
#endif
        for (int sd = 0; sd < 2; ++sd) {
            auto& O = o[sd];
            auto& L = l[sd];
#ifdef CRUCIBLE_HOB_FLAT
            if (incremental()) O.swap(prev[sd]);
#endif
            O.clear();
            L.clear();
            bk.levels(static_cast<hob::side_t>(sd), -1, [&](double px, double qty, int cnt, const hob::level& lv) {
                lvl x{px, qty, cnt, static_cast<std::uint32_t>(O.size()), 0};
#ifdef CRUCIBLE_HOB_FLAT
                if (incremental()) {
                    seg& c = cache[static_cast<std::size_t>(&lv - bk.lv.data())];
                    if (reuse && c.ver == lv.ver) O.insert(O.end(), prev[sd].begin() + c.b, prev[sd].begin() + c.e);
                    else bk.queue(lv, [&](const hob::order& od) { O.push_back({od.t, od.s, od.rem, od.ls}); });
                    x.e = static_cast<std::uint32_t>(O.size());
                    c = seg{lv.ver, x.b, x.e};
                    L.push_back(x);
                    return;
                }
#endif
                bk.queue(lv, [&](const hob::order& od) { O.push_back({od.t, od.s, od.rem, od.ls}); });
                x.e = static_cast<std::uint32_t>(O.size());
                L.push_back(x);
            });
        }
#ifdef CRUCIBLE_HOB_FLAT
        src = &bk;
        src_revive = bk.revive;
        src_gen = bk.orders.multi_gen;
#endif
        valid = true;
    }
    // levels of the first nlvl (nlvl < 0 = all), as hob::levels counts them
    std::size_t nlev(hob::side_t sd, int nlvl) const {
        const std::size_t n = l[sd].size();
        return nlvl < 0 ? n : std::min(n, static_cast<std::size_t>(nlvl));
    }
    // end of the orders of the first nlvl levels: o[sd][0 .. end)
    std::uint32_t end(hob::side_t sd, int nlvl) const {
        const std::size_t k = nlev(sd, nlvl);
        return k == 0 ? 0 : l[sd][k - 1].e;
    }
};

// An order's arrival on the local wall clock since 09:30 (lunch included), for order ages. The trading clock t is clamped at
// 7200 for arrivals in the break; mode 1 takes such an order's true local arrival (ls), mode 2 its exchange stamp, mode 0 the
// clamped 11:30:00.000. zzyj: mode 1 is PM's rule (1208: misses 10882 -> 134, exch 18360).
inline double ord_wall(const book_flat::ord& od, int mode) {
    if (mode && od.t >= 7200 && od.ls > 41400.0 && od.ls < 46800.0) return mode == 1 ? od.ls - 34200.0 : od.s - 34200.0;
    return od.t <= 7200 ? od.t : od.t + 5400;
}
// Age mode from an env knob: "local" 1 (the default; PM ages from the true arrival, the clamp was ours), "exch" 2, "clamp" 0 (the engine's earlier rule). An unset
// family knob (CRUCIBLE_ZZYJ_AGE / _ZZAG_AGE / _ZZIE_AGE) falls back to CRUCIBLE_BREAK_AGE. 7 days (relay, 2026-12-12): zzyj and
// zzag2 nearly closed, zzie unchanged, nothing worse; 174060 -> 118384 missed cells.
inline int age_mode_of(const char* knob) {
    const char* e = std::getenv(knob);
    if (!e) e = std::getenv("CRUCIBLE_BREAK_AGE");
    const std::string v(e ? e : "local");
    return v == "clamp" ? 0 : v == "exch" ? 2 : 1;
}

// Session helpers on the exchange second of day (tickaudit base/Session.h).
inline bool hob_cont(double s) { return (s >= 34200 && s < 41400) || (s >= 46800 && s < 53820); }

}  // namespace eng
