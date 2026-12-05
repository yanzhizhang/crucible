// hob: one stock's order-level book rebuilt from the tick-by-tick streams (PM's misc::ob / misc::hob), full depth, with
// every resting order's arrival time and its place in its level's queue. Entry and matching rules follow tickaudit's
// FastBook (book/FastBook.cpp, cross-checked against exchange snapshots): SH A adds / D deletes / T fills both orders;
// SZ limit at its price, market floats until its first fill prices it, best-own rests at its side's best on arrival,
// cancels come in the trade stream; an order arriving outside the price cage in continuous trading is held until the
// cage reference moves. Not modelled: SH instrument status ticks (every stock is taken as trading).
// Fills and deletes may arrive before their order (ties on the receive stamp sort by kind): the book keeps them as a debt.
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

struct hob {
    enum side_t { bid = 0, ask = 1 };
    enum ord_t { limit = 0, market = 1, best_own = 2 };
    struct order {
        std::int64_t no = 0, px = 0;  // px in 1e-4 yuan ticks; 0 = not priced yet (a floating market order)
        double qty = 0, rem = 0;
        double t = 0, s = 0;          // arrival: trading clock of local receipt, exchange second of day
        bool buy = false, held = false, floating = false, in_book = false;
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
    std::unordered_map<std::int64_t, double> debt;  // fills seen before their order
    std::unordered_set<std::int64_t> gone;          // deletes / cancels seen before their order
    bid_map bids;
    ask_map asks;
    double total[2] = {0, 0};
    std::int64_t last = 0;  // last trade price (ticks)
    std::vector<std::int64_t> held_buy, held_sell;
    std::int64_t ref_b_last = -1, ref_s_last = -1;
    std::int64_t tick = 100;  // the price step in ticks (0.01 yuan); the cage's 10-tick floor
    bool cage = true;
    long n_orders = 0, n_fills = 0, n_cancels = 0, n_held = 0, n_debt = 0;
    double now_s = 0;  // exchange second of the stock's latest event (the "now" of a slot-7 walk)
    // ZZAA slot 4 (docs/specs/ZZAA.md): per side (0 = buy, 1 = sell) all-day cancelled qty, count and resting-time sum
    double cx_qty[2] = {0, 0}, cx_cnt[2] = {0, 0}, cx_age[2] = {0, 0};
    // misc::hob::AOS inputs (0x89119 / 0x8948e push into the record's S+0x48 / S+0x90; AOS 0x7e210 adds int(order +8)):
    // [1] = orders that come to rest (S+0x48), [2] = resting orders taken by a match (state 2, S+0x90; read as fills here,
    // CRUCIBLE_AOS_B=cancel probes cancels), [0] = both. Only while aos_on (local tod in the AOS session window). ZZUC reads
    // and clears these at each new bin.
    mutable double aos_s[3] = {0, 0, 0}, aos_n[3] = {0, 0, 0};  // cleared by the reader (ZZUC slot 5)
    bool aos_on = false;
    void aos(int k, double q) {
        if (!aos_on) return;
        const double x = static_cast<double>(static_cast<std::int32_t>(q));
        aos_s[k] += x; aos_n[k] += 1.0; aos_s[0] += x; aos_n[0] += 1.0;
    }
    // CRUCIBLE_AOS=passive (probe): PM fills S+0x48 with orders inserted at their level after matching and S+0x90 with EXISTING orders
    // found on the opposite levels; an arriving order that crosses the opposite best does not count as rested, and of a trade's two
    // orders only the older number (the resting one) counts as matched.
    static bool aos_passive() { static const bool v = [] { const char* e = std::getenv("CRUCIBLE_AOS"); return e && std::string(e) == "passive"; }(); return v; }
    static bool aos_b_cancel() { static const bool v = [] { const char* e = std::getenv("CRUCIBLE_AOS_B"); return e && std::string(e) == "cancel"; }(); return v; }
    struct cx_info {
        bool buy = false;
        double px = 0;  // the cancelled order's price (yuan)
    } last_cx;
    long cx_hits = 0;  // cancels that hit a live order (ZZSF's slot-4 trigger)

    static std::int64_t ticks(double px) { return std::llround(px * 1e4); }
    static double yuan(std::int64_t t) { return static_cast<double>(t) / 1e4; }

    std::int64_t best(side_t sd) const {
        if (sd == bid) return bids.empty() ? 0 : bids.begin()->first;
        return asks.empty() ? 0 : asks.begin()->first;
    }

    // ---- price cage (tickaudit CrossCheck / FastBook): no reference -> no hold
    std::int64_t buy_ref() const { return !asks.empty() ? best(ask) : !bids.empty() ? best(bid) : last; }
    std::int64_t sell_ref() const { return !bids.empty() ? best(bid) : !asks.empty() ? best(ask) : last; }
    bool outside_cage(bool buy, std::int64_t px) const {
        if (px <= 0) return false;
        const std::int64_t ref = buy ? buy_ref() : sell_ref();
        if (ref <= 0) return false;
        const std::int64_t ten = 10 * tick;
        if (buy) return px * 100 > ref * 102 && px > ref + ten;
        return px * 100 < ref * 98 && px < ref - ten;
    }

    template <class M>
    static void put(M& m, order& o) {
        auto& l = m[o.px];
        l.qty += o.rem;
        ++l.cnt;
        l.q.push_back(o.no);
    }
    void enter(order& o) {
        o.held = false;
        o.in_book = true;
        total[o.buy ? bid : ask] += o.rem;
        if (o.buy) put(bids, o);
        else put(asks, o);
    }
    template <class M>
    void take(M& m, std::int64_t px, double qty, bool leaves) {
        auto it = m.find(px);
        if (it == m.end()) return;
        it->second.qty -= qty;
        if (!leaves) return;
        ++it->second.stale;
        if (--it->second.cnt <= 0) m.erase(it);
        else if (it->second.stale * 2 > it->second.q.size()) {
            it->second.stale = 0;
            compact(it->second);
        }
    }
    void reduce(order& o, double qty, bool leaves) {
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

    // An order arrives. px <= 0 and !floating = not booked (best-own with an empty own side). cage_now = continuous / pause.
    void add(std::int64_t no, double px_yuan, double qty, bool buy, int type, double t, double s, bool cage_now) {
        ++n_orders;
        if (no <= 0 || qty <= 0) return;
        if (orders.count(no)) return;  // a duplicate number keeps the first
        order o;
        o.no = no;
        o.qty = o.rem = qty;
        o.buy = buy;
        o.t = t;
        o.s = s;
        o.floating = type == market;
        o.px = type == best_own ? best(buy ? bid : ask) : (o.floating ? 0 : ticks(px_yuan));
        if (auto g = gone.find(no); g != gone.end()) {  // deleted before it arrived
            gone.erase(g);
            return;
        }
        if (auto d = debt.find(no); d != debt.end()) {  // filled before it arrived
            o.rem -= d->second;
            if (o.floating && o.rem > 0) o.px = last;  // its earlier fills priced it
            debt.erase(d);
            if (o.rem <= 1e-9) return;
        }
        const bool to_book = o.px > 0;
        o.held = to_book && cage_now && cage && outside_cage(buy, o.px);
        auto& slot = orders.emplace(no, o).first->second;
        if (slot.held) {
            (buy ? held_buy : held_sell).push_back(no);
            ++n_held;
        } else if (to_book) {
            const bool crosses = buy ? (!asks.empty() && slot.px >= best(ask)) : (!bids.empty() && slot.px <= best(bid));
            enter(slot);
            if (!(aos_passive() && crosses)) aos(1, slot.rem);
        }
    }

    // A cancel record (SZ cancel, SH D): book its qty / count / resting time on the order's side, then remove the order.
    void cancel(std::int64_t no, double qty, double s) {
        if (no > 0) {
            if (auto it = orders.find(no); it != orders.end()) {
                const order& o = it->second;
                const double q = qty > 0 ? std::min(qty, o.rem) : o.rem;
                const int sd = o.buy ? 0 : 1;
                cx_qty[sd] += q;
                cx_cnt[sd] += 1;
                cx_age[sd] += s - o.s;
                if (aos_b_cancel() && o.in_book) aos(2, o.rem);
                last_cx.buy = o.buy;
                last_cx.px = yuan(o.px);
                ++cx_hits;
            }
        }
        remove(no);
    }

    void remove(std::int64_t no) {
        ++n_cancels;
        if (no <= 0) return;
        auto it = orders.find(no);
        if (it == orders.end()) {
            gone.insert(no);
            return;
        }
        if (it->second.in_book) reduce(it->second, it->second.rem, true);
        orders.erase(it);
    }

    void fill(std::int64_t no, std::int64_t px, double qty, bool resting = true) {
        if (no <= 0) return;
        auto it = orders.find(no);
        if (it == orders.end()) {
            debt[no] += qty;
            ++n_debt;
            return;
        }
        order& o = it->second;
        if (o.held) enter(o);  // the exchange already booked it
        const double q = std::min(qty, o.rem);
        if (o.in_book && !aos_b_cancel() && resting) aos(2, o.rem);  // a resting order taken by a match: its qty before the fill
        if (o.in_book) {
            if (o.floating && o.px != px) {  // a market order's remainder follows the trade price
                reduce(o, o.rem, true);
                o.rem -= q;
                o.px = px;
                if (o.rem > 1e-9) enter(o);
            } else {
                o.rem -= q;
                reduce(o, q, o.rem <= 1e-9);
            }
        } else {
            o.rem -= q;
            if (o.floating && o.rem > 1e-9) {
                o.px = px;
                enter(o);
            }
        }
        if (o.rem <= 1e-9) orders.erase(it);
    }

    void trade(std::int64_t buy_no, std::int64_t sell_no, double px_yuan, double qty) {
        ++n_fills;
        const std::int64_t px = ticks(px_yuan);
        const bool p = aos_passive();
        fill(buy_no, px, qty, !p || buy_no < sell_no);
        fill(sell_no, px, qty, !p || sell_no < buy_no);
        last = px;
    }

    // ---- PM's own book rule (misc::ob: order entry 0x887a0, trade entry 0x88020, cancel 0x15ab70, reduce 0x87310): the default.
    // No cage. In continuous trading an arriving order that crosses the opposite best is matched AT ORDER TIME against the
    // opposite book (best level first, queue order); both numbers get h2[no] += matched ("pre-matched"), the remainder rests.
    // A trade or cancel record first drains h2[no] and only what is left of it reduces the order; a trade for an unknown
    // number with no h2 entry is dropped. 1204 grade against the exchange-faithful book: exact >= .999 on 101 columns
    // (was 55), zzal.a SH / SZ .595 / .872 -> 1.0000 / .9997. CRUCIBLE_BOOK=old | pmall keep the two losing variants until
    // 1202 / 1203 confirm.
    static int pm_mode() {
        static const int v = [] {
            const char* e = std::getenv("CRUCIBLE_BOOK");
            return !e ? 1 : std::string(e) == "old" ? 0 : std::string(e) == "pmall" ? 3 : std::string(e) == "pmcont" ? 4 : std::string(e) == "pmloc" ? 5 : 1;  // default = PM's rule; old = the exchange-faithful book; pmall = cross in every phase
        }();
        return v;
    }
    std::unordered_map<std::int64_t, double> h2;  // order number -> qty matched at order time, not yet confirmed by trades
    // cross_now = PM's one gate (slot 3 0x898e0 sets it per record, 0x887a0 tests it before the cross): time of day of rec+0x20
    // (the exchange stamp) >= 09:30:00; before that an order only rests. No lunch / 14:57 gate. Probes: pmcont = continuous
    // trading only (the first form graded), pmloc = the same test on the local receive time.
    void pm_add(std::int64_t no, double px_yuan, double qty, bool buy, int type, double t, double s, bool cross_now) {
        ++n_orders;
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
        if (auto g = gone.find(no); g != gone.end()) {
            gone.erase(g);
            return;
        }
        if (auto d = debt.find(no); d != debt.end()) {
            o.rem -= d->second;
            debt.erase(d);
            if (o.rem <= 1e-9) return;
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
            aos(1, slot.rem);
        }
    }
    void pm_fill(std::int64_t no, std::int64_t px, double qty) {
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
        if (o.in_book && q > 0) aos(2, o.rem);
        o.rem -= q;
        if (o.in_book) reduce(o, q, o.rem <= 1e-9);
        if (o.rem <= 1e-9) orders.erase(it);
    }
    // A cancel is a trade without a counterparty (slot 5 0x871d0 -> 0x15ab70): drain h2 first, then the same reduce.
    void pm_cancel(std::int64_t no, double qty, double s) {
        ++n_cancels;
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
        if (o.in_book) reduce(o, q, o.rem <= 1e-9);
        if (o.rem <= 1e-9) orders.erase(it);
    }
    void pm_trade(std::int64_t buy_no, std::int64_t sell_no, double px_yuan, double qty) {
        ++n_fills;
        const std::int64_t px = ticks(px_yuan);
        pm_fill(buy_no, px, qty);
        pm_fill(sell_no, px, qty);
        last = px;
    }

    // Held orders enter (in arrival order) once the cage reference has moved enough.
    void promote() {
        if (held_buy.empty() && held_sell.empty()) return;
        const std::int64_t rb = buy_ref(), rs = sell_ref();
        if (rb == ref_b_last && rs == ref_s_last) return;
        ref_b_last = rb;
        ref_s_last = rs;
        auto run = [&](std::vector<std::int64_t>& held, bool buy) {
            std::size_t w = 0;
            for (std::size_t i = 0; i < held.size(); ++i) {
                auto it = orders.find(held[i]);
                if (it == orders.end() || !it->second.held) continue;
                if (outside_cage(buy, it->second.px)) {
                    held[w++] = held[i];
                    continue;
                }
                enter(it->second);
            }
            held.resize(w);
        };
        run(held_buy, true);
        run(held_sell, false);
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
    void build(const hob& bk) {
        for (int sd = 0; sd < 2; ++sd) {
            auto& O = o[sd];
            auto& L = l[sd];
            O.clear();
            L.clear();
            bk.levels(static_cast<hob::side_t>(sd), -1, [&](double px, double qty, int cnt, const hob::level& lv) {
                lvl x{px, qty, cnt, static_cast<std::uint32_t>(O.size()), 0};
                bk.queue(lv, [&](const hob::order& od) { O.push_back({od.t, od.s, od.rem}); });
                x.e = static_cast<std::uint32_t>(O.size());
                L.push_back(x);
            });
        }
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

// Session helpers on the exchange second of day (tickaudit base/Session.h).
inline bool hob_cont(double s) { return (s >= 34200 && s < 41400) || (s >= 46800 && s < 53820); }
inline bool hob_pause(double s) { return s >= 33900 && s < 34200; }  // 09:25-09:30

}  // namespace eng
