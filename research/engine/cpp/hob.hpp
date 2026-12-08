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

#include "hob_lag.hpp"

namespace eng {

struct hob_node {
    enum side_t { bid = 0, ask = 1 };
    enum ord_t { limit = 0, market = 1, best_own = 2 };
    struct order {
        std::int64_t no = 0, px = 0;  // px in 1e-4 yuan ticks
        double qty = 0, rem = 0;
        double t = 0, s = 0;          // arrival: trading clock of local receipt, exchange second of day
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
    double now_s = 0;  // exchange second of the stock's latest event (the "now" of a slot-7 walk)
    // ZZAA slot 4 (docs/specs/ZZAA.md): per side (0 = buy, 1 = sell) all-day cancelled qty, count and resting-time sum
    double cx_qty[2] = {0, 0}, cx_cnt[2] = {0, 0}, cx_age[2] = {0, 0};
    // misc::hob::AOS: the sizes (truncated to int) of the orders that come to rest, the remainder after the order-time cross:
    // [1] = sells (asks), [2] = buys (bids), [0] = both; sums and counts only grow. Only while aos_on (local tod in the AOS
    // session window). Matches push nothing. 1204: zzuc.c / d / f pearson 1.0000, exact .993 (ZZUG's ab / a / b = both / ask / bid).
    double aos_s[3] = {0, 0, 0}, aos_n[3] = {0, 0, 0};
    bool aos_on = false;
    double rest_no = 0, rest_px = 0, rest_qty = 0, rest_rem = 0, rest_buy = 0;  // the latest order that came to rest (trace)
    void aos(int k, double q) {
        if (!aos_on) return;
        const double x = static_cast<double>(static_cast<std::int32_t>(q));
        aos_s[k] += x; aos_n[k] += 1.0; aos_s[0] += x; aos_n[0] += 1.0;
    }
    struct cx_info {
        bool buy = false;
        double px = 0;  // the cancelled order's price (yuan)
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
    lag_journal jn;  // hob_lag.hpp: the book as the latest order record left it (written only while jn.on)
    static bool lag_slow() { return true; }  // a re-used number is not known here: build_lag looks every queue entry up
    template <class M>
    void jn_queue(int sd, std::int64_t px, const M& l) {  // the level's queue is about to lose entries
        jn.level_queue(sd, px, l.qty, l.cnt, [&](auto&& f) { for (std::int64_t no : l.q) f(no); });
    }
    const order* live(std::int64_t no) const {  // the order when it is in the book
        auto it = orders.find(no);
        return it != orders.end() && it->second.in_book ? &it->second : nullptr;
    }
    template <class G>
    void queue_raw(const level& l, G&& g) const {  // every queue entry's number, stale ones too
        for (std::int64_t no : l.q) g(no);
    }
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
            return x == "off" ? 0 : x == "px" ? 2 : 1;
        }();
        return v;
    }
    void drop_ahead(const order& x) {
        level* l = nullptr;
        if (x.buy) {
            if (auto it = bids.find(x.px); it != bids.end()) l = &it->second;
        } else if (auto it = asks.find(x.px); it != asks.end()) l = &it->second;
        if (!l) return;
        if (jn.on) jn.level(x.buy ? bid : ask, x.px, l->qty, l->cnt);
        for (std::int64_t no : l->q) {
            if (no == x.no) break;
            auto o = orders.find(no);
            if (o == orders.end() || !o->second.in_book) continue;  // a stale entry
            order& y = o->second;
            if (jn.on) jn.order(y.no, y.rem, y.t, y.s);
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
    void purge_better(M& m, typename M::iterator it, int sd) {
        for (auto j = m.begin(); j != it;) {
            if (jn.on) jn_queue(sd, j->first, j->second);
            for (std::int64_t no : j->second.q)
                if (auto o = orders.find(no); o != orders.end() && o->second.in_book) {
                    if (jn.on) jn.order(no, o->second.rem, o->second.t, o->second.s);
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
    void take(M& m, int sd, std::int64_t px, double qty, bool leaves) {
        auto it = m.find(px);
        if (it == m.end()) return;
        const bool jr = jn.on && rec_ctx != 0;  // an order-time cross is part of its order record: not journaled
        if (jr) jn.level(sd, px, it->second.qty, it->second.cnt);
        it->second.qty -= qty;
        const int pm = purge_mode();
        if (pm == 3 && rec_ctx == 1) purge_better(m, it, sd);
        if (!leaves) return;
        ++it->second.stale;
        if (--it->second.cnt <= 0) {
            if (pm == 1 && rec_ctx == 1) purge_better(m, it, sd);
            if (jr) jn_queue(sd, px, it->second);
            m.erase(it);
        } else if (it->second.stale * 2 > it->second.q.size()) {
            if (jr) jn_queue(sd, px, it->second);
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
        if (o.buy) take(bids, bid, o.px, qty, leaves);
        else take(asks, ask, o.px, qty, leaves);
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
    void add(std::int64_t no, double px_yuan, double qty, bool buy, int type, double t, double s, bool cross_now) {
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
        // type 1 (market) rides the limit path at a fixed price: buy 1e6 (0x176488), sell 1e-6 (0x176490; kept here as one
        // tick, the smallest price the tick grid holds); type 2 (best own) = the own side's best, or the market price when
        // the own side is empty
        const std::int64_t mkt = buy ? ticks(1e6) : 1;
        o.px = type == market ? mkt : type == best_own ? (best(buy ? bid : ask) > 0 ? best(buy ? bid : ask) : mkt) : ticks(px_yuan);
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
        if (jn.on && o.in_book) jn.order(no, o.rem, o.t, o.s);
        o.rem -= q;
        if (o.in_book) {
            if (const int am = ahead_mode(); am == 1 || (am == 2 && px != o.px)) drop_ahead(o);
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
        if (jn.on && o.in_book) jn.order(no, o.rem, o.t, o.s);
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
        double t, s, rem;  // arrival trading clock (local), arrival exchange second, remaining qty
    };
    struct lvl {
        double px, qty;  // yuan, level qty
        int cnt;
        std::uint32_t b, e;  // this level's orders: o[side][b .. e)
    };
    std::vector<ord> o[2];  // indexed by hob::side_t (bid = 0, ask = 1)
    std::vector<lvl> l[2];
    bool valid = false;
    // build_lag only: per side, the order count / qty the level view holds over the book (what the pending records took)
    double lag_dc[2] = {0, 0}, lag_dq[2] = {0, 0};
    template <class B>
    void build_side(const B& bk, int sd) {
        auto& O = o[sd];
        auto& L = l[sd];
        O.clear();
        L.clear();
        bk.levels(static_cast<typename B::side_t>(sd), -1, [&](double px, double qty, int cnt, const typename B::level& lv) {
            lvl x{px, qty, cnt, static_cast<std::uint32_t>(O.size()), 0};
            bk.queue(lv, [&](const typename B::order& od) { O.push_back({od.t, od.s, od.rem}); });
            x.e = static_cast<std::uint32_t>(O.size());
            L.push_back(x);
        });
    }
    template <class B>
    void build(const B& bk) {
        build_side(bk, 0);
        build_side(bk, 1);
        valid = true;
    }
    // The level view (hob_lag.hpp): the book as it was right after the latest order record, from the live book and its
    // journal. A journaled level takes its saved qty / count and its queue as it was (the saved one, or the live one with
    // its stale entries); each queue entry is an order of then when its number is journaled (saved rem) or still live.
    // Levels the pending records erased come back at their price; levels they did not touch are copied as build() does.
    template <class B>
    void build_lag(const B& bk) {
        const lag_journal& jn = bk.jn;
        lag_dc[0] = lag_dc[1] = lag_dq[0] = lag_dq[1] = 0;
        if (!jn.pending()) {
            build(bk);
            return;
        }
        const bool slow = bk.lag_slow();  // a journaled order may be queued in a level the journal does not name
        std::vector<std::uint32_t>& jl = lag_idx;
        for (int sd = 0; sd < 2; ++sd) {
            jl.clear();
            for (std::size_t i = 0; i < jn.L.size(); ++i)
                if (jn.L[i].side == sd) jl.push_back(static_cast<std::uint32_t>(i));
            if (jl.empty() && !slow) {
                build_side(bk, sd);
                continue;
            }
            std::sort(jl.begin(), jl.end(), [&](std::uint32_t a, std::uint32_t b) { return sd == 0 ? jn.L[a].px > jn.L[b].px : jn.L[a].px < jn.L[b].px; });
            auto& O = o[sd];
            auto& L = l[sd];
            O.clear();
            L.clear();
            auto put = [&](std::int64_t no) {  // the order of this queue entry as the order record left it, if it was live
                if (const lag_journal::ord* j = jn.find_order(no)) O.push_back({j->t, j->s, j->rem});
                else if (const auto* od = bk.live(no)) O.push_back({od->t, od->s, od->rem});
            };
            auto gone = [&](const lag_journal::lvl& j) {  // a level the pending records erased
                lvl x{B::yuan(j.px), j.qty, j.cnt, static_cast<std::uint32_t>(O.size()), 0};
                for (std::uint32_t q = j.qb; q < j.qe; ++q) put(jn.Q[q]);
                x.e = static_cast<std::uint32_t>(O.size());
                L.push_back(x);
                lag_dc[sd] += j.cnt;
                lag_dq[sd] += j.qty;
            };
            std::size_t p = 0;
            const std::size_t np = jl.size();
            double jy = np ? B::yuan(jn.L[jl[0]].px) : 0;  // the price of the journal's next level
            auto step = [&] { jy = ++p < np ? B::yuan(jn.L[jl[p]].px) : 0; };
            bk.levels(static_cast<typename B::side_t>(sd), -1, [&](double px, double qty, int cnt, const typename B::level& lv) {
                lvl x{px, qty, cnt, static_cast<std::uint32_t>(O.size()), 0};
                if (p == np && !slow) {  // past the journal's last level: as build()
                    bk.queue(lv, [&](const typename B::order& od) { O.push_back({od.t, od.s, od.rem}); });
                    x.e = static_cast<std::uint32_t>(O.size());
                    L.push_back(x);
                    return;
                }
                while (p < np && (sd == 0 ? jy > px : jy < px)) gone(jn.L[jl[p]]), step();
                x.b = static_cast<std::uint32_t>(O.size());
                if (p < np && jy == px) {
                    const lag_journal::lvl& j = jn.L[jl[p]];
                    step();
                    x.qty = j.qty;
                    x.cnt = j.cnt;
                    if (j.has_q)
                        for (std::uint32_t q = j.qb; q < j.qe; ++q) put(jn.Q[q]);
                    else bk.queue_raw(lv, put);
                    lag_dc[sd] += j.cnt - cnt;
                    lag_dq[sd] += j.qty - qty;
                } else if (slow) bk.queue_raw(lv, put);
                else bk.queue(lv, [&](const typename B::order& od) { O.push_back({od.t, od.s, od.rem}); });
                x.e = static_cast<std::uint32_t>(O.size());
                L.push_back(x);
            });
            while (p < np) gone(jn.L[jl[p++]]);
        }
        valid = true;
    }
    std::vector<std::uint32_t> lag_idx;  // build_lag's scratch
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

// Session helpers on the exchange second of day (tickaudit base/Session.h).
inline bool hob_cont(double s) { return (s >= 34200 && s < 41400) || (s >= 46800 && s < 53820); }

}  // namespace eng
