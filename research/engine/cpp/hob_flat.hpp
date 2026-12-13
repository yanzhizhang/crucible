// hob_flat: the book of hob.hpp (same rule, same results, same member names) stored flat.
// - price levels: one int32 per grid price per side (g_lo .. g_hi every g_step ticks) pointing into a level pool, with a
//   bitmap of the used prices; a price off the grid or out of its range goes to a small sorted list per side (exact, slower)
// - orders: a pool of slots found by order number through an open-addressing map
// - a level's queue: pool nodes linked by int32 in arrival order
// hob.hpp keeps a left order's number in its level's queue until the queue is compacted, and tells a live entry by looking the
// number up. So a number that is used again while an old entry of it is still queued makes that old entry live again. To keep
// this exactly, nodes are unlinked at the same moments hob.hpp compacts (not when the order leaves), and a slot is kept, marked
// absent, while a node still points to it.
// Call init() before the day to pre-size everything (then no allocation while running, unless a size is exceeded and a pool
// grows). Without init() the grid is set up around the first resting limit price and the pools grow as needed.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <unistd.h>

namespace eng {

struct hob_flat {
    enum side_t { bid = 0, ask = 1 };
    enum ord_t { limit = 0, market = 1, best_own = 2 };
    struct order {
        std::int64_t no = 0, px = 0;  // px in 1e-4 yuan ticks
        double qty = 0, rem = 0;
        double t = 0, s = 0;
        double ls = 0;  // arrival local second of day (unclamped; CRUCIBLE_ZZYJ_AGE)
        bool buy = false, in_book = false;
        bool mkt = false;  // a market order remainder rested by CRUCIBLE_MKT=defer / touch
        bool bo = false;   // a best-own (U) order
        bool is_mkt = false;  // a market order (SZ ordType 1)
        double rpx = 0;       // the order record's own price (yuan; a market order's may be 0)
    };

    // int64 key (> 0; 0 marks a free cell) -> V. Linear probing, load <= 1/2, erase by shifting back.
    template <class V>
    struct imap {
        struct ent {
            std::int64_t k = 0;
            V v{};
        };
        std::vector<ent> e;
        std::size_t n = 0, mask = 0;
        int shift = 60;
        imap() { init(8); }
        void init(std::size_t want) {  // room for want keys
            std::size_t cap = 16;
            int bits = 4;
            while (cap < want * 2) cap <<= 1, ++bits;
            e.assign(cap, ent{});
            mask = cap - 1;
            shift = 64 - bits;
            n = 0;
        }
        std::size_t home(std::int64_t k) const { return static_cast<std::size_t>((static_cast<std::uint64_t>(k) * 0x9E3779B97F4A7C15ull) >> shift); }
        const ent* find(std::int64_t k) const {
            if (k == 0) return nullptr;
            for (std::size_t i = home(k);; i = (i + 1) & mask) {
                if (e[i].k == k) return &e[i];
                if (e[i].k == 0) return nullptr;
            }
        }
        ent* find(std::int64_t k) { return const_cast<ent*>(static_cast<const imap*>(this)->find(k)); }
        ent* insert(std::int64_t k, const V& v) {  // k must not be there
            if ((n + 1) * 2 > e.size()) grow();
            std::size_t i = home(k);
            while (e[i].k != 0) i = (i + 1) & mask;
            e[i].k = k;
            e[i].v = v;
            ++n;
            return &e[i];
        }
        V& ref(std::int64_t k) {  // as map[k]
            ent* p = find(k);
            return (p ? p : insert(k, V{}))->v;
        }
        void erase(ent* p) {
            std::size_t i = static_cast<std::size_t>(p - e.data()), j = i;
            for (;;) {
                j = (j + 1) & mask;
                if (e[j].k == 0) break;
                const std::size_t h = home(e[j].k);
                if (i <= j ? (i < h && h <= j) : (i < h || h <= j)) continue;  // e[j] is not past its home: stays
                e[i] = e[j];
                i = j;
            }
            e[i].k = 0;
            --n;
        }
        void grow() {
            std::vector<ent> old;
            old.swap(e);
            init(old.size());
            for (const ent& x : old)
                if (x.k != 0) insert(x.k, x.v);
        }
        std::size_t size() const { return n; }
        bool empty() const { return n == 0; }
    };

    // One order slot. present = the order is known (hob.hpp: it is in `orders`). refs = queue nodes pointing here.
    struct slot {
        std::int64_t first = 0;
        order second;
        std::int32_t refs = 0;  // free slot: next free
        bool present = false;
    };
    // The orders by number: find() / end() / count() / size() as the map in hob.hpp (find(no)->second is the order).
    struct order_table {
        std::vector<slot> pool;
        imap<std::int32_t> idx;  // number -> slot, also for an absent slot that a node still points to
        std::int32_t free_head = -1;
        std::size_t live = 0;
        const slot* end() const { return nullptr; }
        slot* end() { return nullptr; }
        const slot* find(std::int64_t no) const {
            const auto* p = idx.find(no);
            return p && pool[p->v].present ? &pool[p->v] : nullptr;
        }
        slot* find(std::int64_t no) { return const_cast<slot*>(static_cast<const order_table*>(this)->find(no)); }
        std::size_t count(std::int64_t no) const { return find(no) ? 1 : 0; }
        std::size_t size() const { return live; }
        bool empty() const { return live == 0; }
        std::int32_t emplace(std::int64_t no, const order& o) {  // no must not be present
            std::int32_t si;
            if (auto* p = idx.find(no)) si = p->v;  // an absent slot still queued somewhere: the same slot again
            else {
                if (free_head >= 0) {
                    si = free_head;
                    free_head = pool[si].refs;
                } else {
                    si = static_cast<std::int32_t>(pool.size());
                    pool.emplace_back();
                }
                pool[si].refs = 0;
                pool[si].first = no;
                idx.insert(no, si);
            }
            pool[si].second = o;
            pool[si].present = true;
            ++live;
            return si;
        }
        void release(std::int32_t si) {
            idx.erase(idx.find(pool[si].first));
            pool[si].first = 0;
            pool[si].refs = free_head;
            free_head = si;
        }
        void erase(slot* s) {
            s->present = false;
            --live;
            if (s->refs == 0) release(static_cast<std::int32_t>(s - pool.data()));
        }
        void unref(std::int32_t si) {
            const std::int32_t r = --pool[si].refs;
            if (r == 1) --multi, ++multi_gen;
            if (r == 0 && !pool[si].present) release(si);
        }
        std::size_t multi = 0;  // slots that two or more queue nodes point to (a re-used number): book_flat rebuilds in full
        std::uint64_t multi_gen = 0;  // bumped whenever multi changes, so an interval with multi > 0 is seen even if it ends at 0
    };

    struct qnode {
        std::int32_t next, slot;
    };
    struct level {
        double qty = 0;
        int cnt = 0;
        std::int64_t px = 0;
        std::int32_t head = -1, tail = -1;  // queue nodes, arrival order (free level: head = next free)
        std::int32_t hint = -1;             // no node before this one is live (valid while epoch == revive)
        std::uint32_t qn = 0, stale = 0;    // nodes queued; orders that left since the last compaction (hob.hpp q.size(), stale)
        std::uint64_t epoch = 0;
        std::uint64_t ver = 0;  // stamped from ver_clock whenever the level's live orders or their remainders may change
    };
    // One side. Dense rank r = 0 is the best grid price (bid: g_hi, ask: g_lo), so a forward scan is best first on both sides.
    struct side_book {
        struct far {
            std::int64_t px;
            std::int32_t lv;
        };
        std::vector<std::int32_t> slot;   // rank -> level, -1 none
        std::vector<std::uint64_t> bits;  // used ranks
        std::int32_t n = 0;               // grid size
        std::int32_t dbest = 0, dworst = -1;  // first / last used rank (n / -1 when none)
        std::vector<far> out;             // levels with no grid slot, best first
        std::size_t nlev = 0;
        bool empty() const { return nlev == 0; }
        std::size_t size() const { return nlev; }
    };

    order_table orders;
    side_book bids, asks;
    std::vector<level> lv;
    std::vector<qnode> nd;
    std::int32_t lv_free = -1, nd_free = -1;
    std::uint64_t revive = 0;  // bumped when a re-used number makes old queue nodes live again
    // level versions: each book starts from its own base, so two books (or a book and a re-made one) never share a stamp
    static std::uint64_t ver_base() {
        static std::atomic<std::uint64_t> n{0};
        return (n.fetch_add(1, std::memory_order_relaxed) + 1) << 40;
    }
    std::uint64_t ver_clock = ver_base();
    std::int64_t g_lo = 0, g_hi = -1, g_step = 100;
    std::int32_t g_n = 0;
    bool auto_grid = true;      // move / refine the grid when prices fall outside it (never changes results)
    std::size_t grow_at = 48;
    static constexpr std::int32_t max_dense = 1 << 20;
    static constexpr std::int64_t mkt_buy = 10000000000LL;  // ticks(1e6)

    double total[2] = {0, 0};
    std::int64_t last = 0;
    long n_orders = 0, n_fills = 0, n_cancels = 0;
    double now_s = 0;
    double snap_bid = 0, snap_ask = 0;  // the latest snapshot's bid1 / ask1 price (CRUCIBLE_BESTOWN_SNAP)
    double cx_qty[2] = {0, 0}, cx_cnt[2] = {0, 0}, cx_age[2] = {0, 0};
    double aos_s[3] = {0, 0, 0}, aos_n[3] = {0, 0, 0};
    double aos_q[3] = {0, 0, 0};  // sums of squared sizes, read only by the CRUCIBLE_ZZUC_DUMP probe
    bool aos_on = false;
    double rest_no = 0, rest_px = 0, rest_qty = 0, rest_rem = 0, rest_buy = 0;
    double cx_lv1 = 0;  // the arriving order's qty crossed at its first price level (CRUCIBLE_AOS_SIZE=lvl1)
    int cx_nlv = 0;     // price levels it crossed (CRUCIBLE_AOS_SIZE=multi)
    // probe CRUCIBLE_AOS_SIZE (ZZUG table dumps): rem (default) = the remainder that rests; qty = the order's full size;
    // all = qty, and fully crossed orders count too; lvl1 = qty less only what it crossed at its first price level;
    // multi = qty when it crossed more than one level, else rem
    static int aos_size() {
        static const int v = [] { const char* e = std::getenv("CRUCIBLE_AOS_SIZE"); const std::string s = e ? e : "";
                                  return s == "qty" ? 1 : s == "all" ? 2 : s == "lvl1" ? 3 : s == "multi" ? 4 : 0; }();
        return v;
    }
    double rest_size(double qty, double rem) const {
        switch (aos_size()) {
            case 1: case 2: return qty;
            case 3: return qty - cx_lv1;
            case 4: return cx_nlv > 1 ? qty : rem;
            default: return rem;
        }
    }
    void aos(int k, double q) {
        if (!aos_on) return;
        const double x = static_cast<double>(static_cast<std::int32_t>(q));
        aos_s[k] += x; aos_n[k] += 1.0; aos_s[0] += x; aos_n[0] += 1.0;
        aos_q[k] += x * x; aos_q[0] += x * x;
        if (aos_wrap()) aos_s[k] = wrap_int32(aos_s[k]), aos_s[0] = wrap_int32(aos_s[0]);
    }
    struct cx_info {
        bool buy = false;
        double px = 0;
        double rpx = 0;     // the cancelled order's record price (yuan)
        bool mkt = false;   // it was a market order
    } last_cx;
    bool cx_hit = false;
    long cx_hits = 0;

    static std::int64_t ticks(double px) { return std::llround(px * 1e4); }
    static double yuan(std::int64_t t) { return static_cast<double>(t) / 1e4; }

    // Pre-size for one day: price band (yuan), grid step in ticks (100 = 0.01 yuan), the most orders known at one time.
    void init(double lo_yuan, double hi_yuan, std::int64_t step, std::size_t max_orders) {
        if (step < 1) step = 1;
        std::int64_t lo = ticks(lo_yuan) / step * step, hi = (ticks(hi_yuan) + step - 1) / step * step;
        if (lo < step) lo = step;
        if (hi < lo) hi = lo;
        if ((hi - lo) / step + 1 > max_dense) hi = lo + (max_dense - 1) * step;
        set_grid(lo, hi, step);
        orders.pool.reserve(max_orders);
        orders.idx.init(max_orders * 3);
        h2.init(max_orders);
        nd.reserve(max_orders * 2 + 64);
        lv.reserve(std::min<std::size_t>(max_orders, static_cast<std::size_t>(g_n) * 2) + 64);
        bids.out.reserve(64);
        asks.out.reserve(64);
        aff.reserve(4);
    }
    // Write every page init() reserved, so no event takes a page fault. Only on an empty book, right after init().
    void prefault() {
        auto touch = [](auto& v) {
            v.resize(v.capacity());
            v.clear();
        };
        touch(orders.pool);
        touch(nd);
        touch(lv);
    }

    side_book& side(side_t sd) { return sd == bid ? bids : asks; }
    const side_book& side(side_t sd) const { return sd == bid ? bids : asks; }
    bool dense_ok(std::int64_t px) const { return g_n > 0 && px >= g_lo && px <= g_hi && (px - g_lo) % g_step == 0; }
    std::int32_t rank(bool isb, std::int64_t px) const { return static_cast<std::int32_t>(isb ? (g_hi - px) / g_step : (px - g_lo) / g_step); }
    std::int64_t rank_px(bool isb, std::int32_t r) const { return isb ? g_hi - static_cast<std::int64_t>(r) * g_step : g_lo + static_cast<std::int64_t>(r) * g_step; }
    static std::int32_t next_bit(const side_book& s, std::int32_t from) {  // first used rank >= from, or n
        if (from >= s.n) return s.n;
        std::size_t w = static_cast<std::size_t>(from) >> 6;
        std::uint64_t x = s.bits[w] & (~std::uint64_t{0} << (from & 63));
        for (;;) {
            if (x) return static_cast<std::int32_t>(w * 64 + static_cast<std::size_t>(__builtin_ctzll(x)));
            if (++w == s.bits.size()) return s.n;
            x = s.bits[w];
        }
    }
    static std::int32_t prev_bit(const side_book& s, std::int32_t from) {  // last used rank <= from, or -1
        if (from < 0) return -1;
        std::size_t w = static_cast<std::size_t>(from) >> 6;
        std::uint64_t x = s.bits[w] & (~std::uint64_t{0} >> (63 - (from & 63)));
        for (;;) {
            if (x) return static_cast<std::int32_t>(w * 64 + 63 - static_cast<std::size_t>(__builtin_clzll(x)));
            if (w-- == 0) return -1;
            x = s.bits[w];
        }
    }
    // Level walk, best first: the grid and the far list merged by price.
    struct cur {
        std::int32_t r;
        std::size_t o;
    };
    static cur begin(const side_book& s) { return {s.dbest, 0}; }
    std::int32_t next(const side_book& s, bool isb, cur& c) const {  // the next level, -1 at the end
        const bool hd = c.r < s.n, ho = c.o < s.out.size();
        bool dense = hd;
        if (hd && ho) {
            const std::int64_t dp = rank_px(isb, c.r), op = s.out[c.o].px;
            dense = isb ? dp > op : dp < op;
        } else if (!hd && !ho) return -1;
        if (!dense) return s.out[c.o++].lv;
        const std::int32_t li = s.slot[c.r];
        c.r = next_bit(s, c.r + 1);
        return li;
    }
    // The same from the far end.
    struct rcur {
        std::int32_t r;
        std::size_t o;  // far entries left
    };
    static rcur rbegin(const side_book& s) { return {s.dworst, s.out.size()}; }
    std::int32_t rnext(const side_book& s, bool isb, rcur& c) const {
        const bool hd = c.r >= 0, ho = c.o > 0;
        bool dense = hd;
        if (hd && ho) {
            const std::int64_t dp = rank_px(isb, c.r), op = s.out[c.o - 1].px;
            dense = isb ? dp < op : dp > op;
        } else if (!hd && !ho) return -1;
        if (!dense) return s.out[--c.o].lv;
        const std::int32_t li = s.slot[c.r];
        c.r = prev_bit(s, c.r - 1);
        return li;
    }
    std::int32_t first(side_t sd) const {  // the best level, -1 when the side is empty
        const side_book& s = side(sd);
        cur c = begin(s);
        return next(s, sd == bid, c);
    }
    std::int32_t find_level(side_t sd, std::int64_t px) const {
        const side_book& s = side(sd);
        if (dense_ok(px)) return s.slot[rank(sd == bid, px)];
        for (const auto& f : s.out)
            if (f.px == px) return f.lv;
        return -1;
    }
    void place(side_t sd, std::int32_t li) {  // put an existing level where its price belongs
        side_book& s = side(sd);
        const bool isb = sd == bid;
        const std::int64_t px = lv[li].px;
        if (dense_ok(px)) {
            const std::int32_t r = rank(isb, px);
            s.slot[r] = li;
            s.bits[static_cast<std::size_t>(r) >> 6] |= std::uint64_t{1} << (r & 63);
            if (r < s.dbest) s.dbest = r;
            if (r > s.dworst) s.dworst = r;
        } else {
            std::size_t k = 0;
            while (k < s.out.size() && (isb ? s.out[k].px > px : s.out[k].px < px)) ++k;
            s.out.insert(s.out.begin() + static_cast<std::ptrdiff_t>(k), side_book::far{px, li});
        }
    }
    void set_grid(std::int64_t lo, std::int64_t hi, std::int64_t step) {  // (re)build the grid; levels keep their indices
        std::vector<std::int32_t> keep[2];
        for (int sd = 0; sd < 2; ++sd) {
            const side_book& s = side(static_cast<side_t>(sd));
            cur c = begin(s);
            for (std::int32_t li; (li = next(s, sd == bid, c)) >= 0;) keep[sd].push_back(li);
        }
        g_lo = lo;
        g_step = step;
        g_n = static_cast<std::int32_t>((hi - lo) / step + 1);
        g_hi = lo + static_cast<std::int64_t>(g_n - 1) * step;
        for (int sd = 0; sd < 2; ++sd) {
            side_book& s = side(static_cast<side_t>(sd));
            s.slot.assign(static_cast<std::size_t>(g_n), -1);
            s.bits.assign((static_cast<std::size_t>(g_n) + 63) / 64, 0);
            s.n = g_n;
            s.dbest = g_n;
            s.dworst = -1;
            s.out.clear();
            for (std::int32_t li : keep[sd]) place(static_cast<side_t>(sd), li);
        }
    }
    void fit_grid(side_t sd, std::int64_t px) {  // a level is about to be made at px, which has no grid slot
        if (!auto_grid || px == 1 || px == mkt_buy || px > 4000000000LL) return;
        if (g_n == 0) {  // first resting limit price: 0.5x .. 2x around it
            const std::int64_t st = px % 100 == 0 ? 100 : px % 10 == 0 ? 10 : 100;
            std::int64_t lo = px / 2 / st * st, hi = (px * 2 + st - 1) / st * st;
            if (lo < st) lo = st;
            if ((hi - lo) / st + 1 > max_dense) {
                lo = std::max(st, (px / st - max_dense / 2) * st);
                hi = lo + (max_dense - 1) * st;
            }
            set_grid(lo, hi, st);
            return;
        }
        if (px >= g_lo && px <= g_hi) {  // inside the range, off the grid: a finer step (0.001-yuan instruments)
            const std::int64_t g = std::gcd(g_step, (px - g_lo) % g_step);
            if (g >= 10 && (g_hi - g_lo) / g + 1 <= max_dense) set_grid(g_lo, g_hi, g);
            return;
        }
        if (side(sd).out.size() < grow_at) return;
        std::int64_t lo = px, hi = px;  // too many levels outside: move the grid over the prices in use
        for (const level& l : lv_used()) {
            if (l.px == 1 || l.px == mkt_buy || l.px > 4000000000LL) continue;
            lo = std::min(lo, l.px);
            hi = std::max(hi, l.px);
        }
        lo = lo * 4 / 5 / g_step * g_step;
        hi = (hi * 5 / 4 + g_step - 1) / g_step * g_step;
        if (lo < g_step) lo = g_step;
        if ((hi - lo) / g_step + 1 > max_dense) {
            grow_at *= 2;
            return;
        }
        set_grid(lo, hi, g_step);
        const std::size_t m = std::max(bids.out.size(), asks.out.size());
        if (m * 2 >= grow_at) grow_at = m * 2 + 16;
    }
    std::vector<level> lv_used() const {  // the levels in use (grid changes only)
        std::vector<level> v;
        for (int sd = 0; sd < 2; ++sd) {
            const side_book& s = side(static_cast<side_t>(sd));
            cur c = begin(s);
            for (std::int32_t li; (li = next(s, sd == bid, c)) >= 0;) v.push_back(lv[li]);
        }
        return v;
    }
    std::int32_t new_level(side_t sd, std::int64_t px) {
        if (!dense_ok(px)) fit_grid(sd, px);
        std::int32_t li;
        if (lv_free >= 0) {
            li = lv_free;
            lv_free = lv[li].head;
        } else {
            li = static_cast<std::int32_t>(lv.size());
            lv.emplace_back();
        }
        lv[li] = level{};
        lv[li].ver = ++ver_clock;
        lv[li].px = px;
        lv[li].epoch = revive;
        place(sd, li);
        ++side(sd).nlev;
        return li;
    }
    void erase_level(side_t sd, std::int32_t li) {
        side_book& s = side(sd);
        level& l = lv[li];
        for (std::int32_t i = l.head; i >= 0;) {
            const std::int32_t nx = nd[i].next;
            orders.unref(nd[i].slot);
            nd[i].next = nd_free;
            nd_free = i;
            i = nx;
        }
        if (dense_ok(l.px)) {
            const std::int32_t r = rank(sd == bid, l.px);
            s.slot[r] = -1;
            s.bits[static_cast<std::size_t>(r) >> 6] &= ~(std::uint64_t{1} << (r & 63));
            if (r == s.dbest) s.dbest = next_bit(s, r + 1);
            if (r == s.dworst) s.dworst = prev_bit(s, r - 1);
        } else {
            for (std::size_t k = 0; k < s.out.size(); ++k)
                if (s.out[k].lv == li) {
                    s.out.erase(s.out.begin() + static_cast<std::ptrdiff_t>(k));
                    break;
                }
        }
        --s.nlev;
        l.head = lv_free;
        lv_free = li;
    }
    bool alive(std::int32_t ni) const {
        const slot& s = orders.pool[nd[ni].slot];
        return s.present && s.second.in_book;
    }
    std::int32_t first_live(level& l) {  // first live node of the queue, -1 none
        std::int32_t i = (l.epoch == revive && l.hint >= 0) ? l.hint : l.head;
        while (i >= 0 && !alive(i)) i = nd[i].next;
        l.hint = i;
        l.epoch = revive;
        return i;
    }

    std::int64_t best(side_t sd) const {
        const std::int32_t li = first(sd);
        return li < 0 ? 0 : lv[li].px;
    }

    void enter(std::int32_t si) {
        slot& s = orders.pool[si];
        order& o = s.second;
        o.in_book = true;
        const side_t sd = o.buy ? bid : ask;
        total[sd] += o.rem;
        std::int32_t li = find_level(sd, o.px);
        if (li < 0) li = new_level(sd, o.px);
        level& l = lv[li];
        l.ver = ++ver_clock;
        l.qty += o.rem;
        ++l.cnt;
        std::int32_t ni;
        if (nd_free >= 0) {
            ni = nd_free;
            nd_free = nd[ni].next;
        } else {
            ni = static_cast<std::int32_t>(nd.size());
            nd.emplace_back();
        }
        nd[ni] = qnode{-1, si};
        if (l.tail >= 0) nd[l.tail].next = ni;
        else l.head = ni;
        l.tail = ni;
        ++l.qn;
        if (s.refs++ > 0) {  // older nodes of this number are live again
            ++revive;
            if (s.refs == 2) ++orders.multi, ++orders.multi_gen;
        }
    }
    static int purge_mode() {  // as hob.hpp
        static const int v = [] {
            const char* e = std::getenv("CRUCIBLE_BOOK_PURGE");
            const std::string x(e ? e : "");
            return x == "off" ? 0 : x == "trade" ? 3 : 1;
        }();
        return v;
    }
    // CRUCIBLE_TRACE_XC=<dir>: one line per arrival-cross take, to <dir>/<pid>.xc (all stocks): sid, aggressor no, maker no, price,
    // qty taken, maker exch s, aggressor exch s, aggressor type, maker remainder BEFORE the take, aggressor order qty
    static FILE* xc_file() {
        static FILE* f = [] {
            const char* e = std::getenv("CRUCIBLE_TRACE_XC");
            if (!e || !*e) return static_cast<FILE*>(nullptr);
            const std::string p = std::string(e) + "/" + std::to_string(::getpid()) + ".xc";
            return std::fopen(p.c_str(), "w");
        }();
        return f;
    }
    int rec_ctx = 0;
    long n_purged = 0;
    long n_unmatched = 0;  // fills that found no order and no h2 entry
    // CRUCIBLE_TRACE_UNMATCHED: 1 = every unmatched fill, a price in yuan = only fills at that price (takers never rest, so
    // the unfiltered list is mostly them)
    bool trace_unmatched(std::int64_t px) const {
        static const std::int64_t v = [] {
            const char* e = std::getenv("CRUCIBLE_TRACE_UNMATCHED");
            return !e ? std::int64_t{0} : std::string(e) == "1" ? std::int64_t{-1} : ticks(std::atof(e));
        }();
        if (!(v < 0 || (v > 0 && px == v))) return false;
        return trace_unmatched_sid_ok();
    }
    bool trace_unmatched_sid_ok() const {  // CRUCIBLE_TRACE_SIDS, when set, limits the book traces to these stocks
        static const std::vector<std::int32_t> sids = [] {
            std::vector<std::int32_t> o;
            for (const char* q = std::getenv("CRUCIBLE_TRACE_SIDS"); q && *q;) {
                o.push_back(static_cast<std::int32_t>(std::strtol(q, nullptr, 10)));
                q = std::strchr(q, ',');
                if (q) ++q;
            }
            return o;
        }();
        return sids.empty() || std::find(sids.begin(), sids.end(), sid) != sids.end();
    }
    std::int32_t sid = 0;  // the stock, for traces only
    double ev_s = 0;       // exchange second of the record being applied (CRUCIBLE_BOOK_AHEAD=cont)
    int ev_mkt = 0;        // market of the record being applied (lake.py: 3553 SH, 3554 SZ)
    static int ahead_mode() {  // as hob.hpp
        static const int v = [] {
            const char* e = std::getenv("CRUCIBLE_BOOK_AHEAD");
            const std::string x(e ? e : "");
            return x == "off" ? 0 : x == "px" ? 2 : x == "trade" ? 3 : x == "both" ? 4 : x == "bo" ? 5 : x == "own" ? 1 : 6;
        }();
        return v;
    }
    // probe CRUCIBLE_BOOK_AHEAD=trade: the drop runs in the level at the TRADE's price (at_px), not x's resting level; when x
    // rests elsewhere (a U order priced a tick off) that whole level goes. both = x's level and the trade's level
    void drop_ahead(const order& x, std::int64_t at_px = 0) {  // as hob.hpp: the live orders queued ahead of x in its level leave the book
        const side_t sd = x.buy ? bid : ask;
        const std::int64_t lpx = at_px > 0 ? at_px : x.px;
        const std::int32_t li = find_level(sd, lpx);
        if (li < 0) return;
        level& l = lv[li];
        l.ver = ++ver_clock;
        for (std::int32_t i = l.head; i >= 0; i = nd[i].next) {
            slot& s = orders.pool[nd[i].slot];
            if (s.first == x.no) break;
            if (!s.present || !s.second.in_book) continue;
            if (s.second.px != lpx) continue;  // an entry whose order now rests at another price (as hob.hpp)
            order& y = s.second;
            total[y.buy ? bid : ask] -= y.rem;
            l.qty -= y.rem;
            --l.cnt;
            ++l.stale;
            y.in_book = false;
            ++n_purged;
            if (watch_px() != 0) lvl_log.push_back({3.0, static_cast<double>(s.first), y.rem, 0.0, y.buy ? 1.0 : 0.0, yuan(y.px)});
            // PM forgets a dropped order: its later fills and cancel find nothing (7 days: zzaa / zzsf.c / zzho / zzho2 to 0 on
            // 1201 / 1207 / 1208, zzop.a fixed or better, no column worse with the SH biz_index order)
            orders.erase(&s);
        }
    }
    void purge_better(side_t sd, std::int32_t keep) {  // drop every level better than `keep`, with its orders
        for (;;) {
            const std::int32_t j = first(sd);
            if (j < 0 || j == keep) break;
            for (std::int32_t i = lv[j].head; i >= 0; i = nd[i].next) {
                slot& s = orders.pool[nd[i].slot];
                if (s.present && s.second.in_book) {
                    total[s.second.buy ? bid : ask] -= s.second.rem;
                    s.second.in_book = false;
                    ++n_purged;
                    if (watch_px() != 0) lvl_log.push_back({3.0, static_cast<double>(s.first), s.second.rem, 0.0, s.second.buy ? 1.0 : 0.0, yuan(s.second.px)});
                }
            }
            erase_level(sd, j);
        }
    }
    void take(side_t sd, std::int64_t px, double qty, bool leaves) {
        const std::int32_t li = find_level(sd, px);
        if (li < 0) return;
        level& l = lv[li];
        l.ver = ++ver_clock;
        l.qty -= qty;
        const int pm = purge_mode();
        if (pm == 3 && rec_ctx == 1) purge_better(sd, li);
        if (!leaves) return;
        ++l.stale;
        if (--l.cnt <= 0) {
            if (pm == 1 && rec_ctx == 1) purge_better(sd, li);
            erase_level(sd, li);
        } else if (static_cast<std::size_t>(l.stale) * 2 > l.qn) {
            l.stale = 0;
            compact(l);
        }
    }
    struct lvl_ev {
        double what, no, qty, rem, buy, px;
    };
    std::vector<lvl_ev> lvl_log;
    static std::int64_t watch_px() {  // as hob.hpp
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
        if (leaves) o.in_book = false;
        take(o.buy ? bid : ask, o.px, qty, leaves);
    }
    void compact(level& l) {  // unlink the nodes that are not live
        std::int32_t prev = -1;
        for (std::int32_t i = l.head; i >= 0;) {
            const std::int32_t nx = nd[i].next;
            if (alive(i)) prev = i;
            else {
                if (prev >= 0) nd[prev].next = nx;
                else l.head = nx;
                orders.unref(nd[i].slot);
                nd[i].next = nd_free;
                nd_free = i;
                --l.qn;
            }
            i = nx;
        }
        l.tail = prev;
        l.hint = -1;
    }

    struct touched {
        bool buy;
        double q, px;
    };
    std::vector<touched> aff;
    imap<double> h2;  // order number -> qty matched at order time, not yet confirmed by trades
    int pre_k = 0, pre_ko = 0, pre_kw = 0;
    double pre_bid = 0, pre_ask = 0;
    int pre_lvl = -1;
    int rank_of(side_t sd, std::int64_t px) const {  // levels of the side strictly better than px
        const side_book& s = side(sd);
        const bool isb = sd == bid;
        std::int64_t r = 0;  // grid ranks [0, r) are better
        if (s.n > 0) {
            if (isb) r = px >= g_hi ? 0 : (g_hi - px + g_step - 1) / g_step;
            else r = px <= g_lo ? 0 : (px - g_lo + g_step - 1) / g_step;
            if (r > s.n) r = s.n;
        }
        int k = 0;
        const std::size_t full = static_cast<std::size_t>(r) >> 6;
        for (std::size_t w = 0; w < full; ++w) k += __builtin_popcountll(s.bits[w]);
        if (r & 63) k += __builtin_popcountll(s.bits[full] & ((std::uint64_t{1} << (r & 63)) - 1));
        for (const auto& f : s.out) {
            if (!(isb ? f.px > px : f.px < px)) break;
            ++k;
        }
        return k;
    }
    double first_not_1e6(side_t sd) const {
        const side_book& s = side(sd);
        cur c = begin(s);
        for (std::int32_t li; (li = next(s, sd == bid, c)) >= 0;)
            if (yuan(lv[li].px) != 1e-6) return yuan(lv[li].px);
        return 0;
    }
    void pre_state(bool buy, double p) {
        pre_bid = first_not_1e6(bid);
        pre_ask = first_not_1e6(ask);
        pre_lvl = -1;
        const side_t sd = buy ? bid : ask;
        if (std::fabs(p) <= 2e6) {
            // only the tick nearest to p can be within 1e-9 of it, so test that one level and count the better ones
            const std::int64_t c = ticks(p);
            if (c > 0 && find_level(sd, c) >= 0 && std::fabs(yuan(c) - p) < 1e-9) pre_lvl = rank_of(sd, c);
        } else {  // NaN or huge: the plain scan of hob.hpp
            const side_book& s = side(sd);
            cur c = begin(s);
            int k = 0;
            for (std::int32_t li; (li = next(s, buy, c)) >= 0;) {
                if (std::fabs(yuan(lv[li].px) - p) < 1e-9) { pre_lvl = k; break; }
                ++k;
            }
        }
    }
    int count_worse(side_t sd, double p, bool above) const {
        const side_book& s = side(sd);
        rcur c = rbegin(s);
        int k = 0;
        for (std::int32_t li; (li = rnext(s, sd == bid, c)) >= 0;) {
            const double y = yuan(lv[li].px);
            if (above ? !(p < y) : !(y < p)) break;
            if (++k >= 10) break;
        }
        return k;
    }
    int count_inside(side_t sd, double p, bool below) const {
        const side_book& s = side(sd);
        cur c = begin(s);
        int k = 0;
        for (std::int32_t li; (li = next(s, sd == bid, c)) >= 0;) {
            const double y = yuan(lv[li].px);
            if (below ? !(y < p) : !(p < y)) break;
            if (++k >= 10) break;
        }
        return k;
    }
    static bool early_net() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_H3"); return !(e && std::string(e) == "off"); }();  // default net (SZ)
        return v;
    }
    std::unordered_map<std::int64_t, double> early_;  // CRUCIBLE_H3=net: qty filled / cancelled before the order's own record arrived
    // probe CRUCIBLE_REST_EDIT=<no>:x | <no>:c[:qty],...: change how ONE order's arrival is counted (aff / aos), nothing else.
    // x = its rest is not counted; c = a fully crossed order is counted as resting qty (default its order qty) at its price
    static std::pair<char, double> rest_edit(std::int64_t no) {
        static const std::vector<std::pair<std::int64_t, std::pair<char, double>>> v = [] {
            std::vector<std::pair<std::int64_t, std::pair<char, double>>> o;
            const char* e = std::getenv("CRUCIBLE_REST_EDIT");
            for (const char* p = e; p && *p;) {
                char* q = nullptr;
                const long long n = std::strtoll(p, &q, 10);
                char m = 0;
                double x = 0;
                if (q && *q == ':') m = q[1], q += 2;
                if (q && *q == ':') x = std::strtod(q + 1, &q);
                if (n > 0 && m) o.push_back({n, {m, x}});
                p = q && *q == ',' ? q + 1 : nullptr;
            }
            return o;
        }();
        for (const auto& x : v)
            if (x.first == no) return x.second;
        return {0, 0.0};
    }
    // probe CRUCIBLE_MKT=defer: a market order does not cross at arrival; its own trade records reduce the makers, and what is
    // left when the next unrelated record arrives rests at its last trade price (no cancel record = counterparty-best rest)
    static bool mkt_defer() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_MKT"); return e && std::string(e) == "defer"; }();
        return v;
    }
    // probe CRUCIBLE_MKT=touch: a market order crosses only the opposite best level at arrival, the rest is held like defer
    static bool mkt_touch() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_MKT"); return e && std::string(e) == "touch"; }();
        return v;
    }
    // probe CRUCIBLE_MKT=phantom: the order-time cross is the full sweep exactly as today (table, h2, stats); a market order
    // whose own trade records then leave part of it unfilled, with no cancel record, rests that part at its last trade price
    // in the price levels only (quiet: no aos, no cancel stats), and its stale taker h2 is dropped so later maker fills reach it
    static bool mkt_phantom() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_MKT"); return e && (std::string(e) == "phantom" || std::string(e) == "lazy"); }();
        return v;
    }
    // probe CRUCIBLE_MKT=lazy: as phantom, but the remainder enters the levels only when a later trade record names it (the
    // stream's first proof that it rests), at that trade's price; a cancel record first = it never shows
    static bool mkt_lazy() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_MKT"); return e && std::string(e) == "lazy"; }();
        return v;
    }
    std::unordered_map<std::int64_t, order> lazy_;  // lazy: unfilled market remainders not yet seen trading
    struct pend_t {
        std::int64_t no = 0, px = 0;
        order o;
        bool phantom = false;
    } pend;
    void flush_pending() {
        if (pend.no == 0) return;
        const std::int64_t no = pend.no;
        pend.no = 0;
        if (pend.o.rem <= 1e-9 || pend.px <= 0 || orders.count(no)) return;
        if (pend.phantom)
            if (auto* h = h2.find(no)) h2.erase(h);
        order o = pend.o;
        o.px = pend.px;
        if (pend.phantom && mkt_lazy()) {  // lazy: held until a trade record names it
            lazy_[no] = o;
            return;
        }
        o.mkt = pend.phantom || mkt_quiet();  // quiet: out of aos and the cancel stats
        const std::int32_t si = orders.emplace(no, o);
        enter(si);
        if (!o.mkt) aos(o.buy ? 2 : 1, aos_size() == 1 || aos_size() == 2 ? o.qty : o.rem);
    }
    // probe CRUCIBLE_MKT_QUIET=1: a rested market remainder sits in the levels but not in the rest-size (aos) or cancel stats
    static bool mkt_quiet() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_MKT_QUIET"); return e && *e == '1'; }();
        return v;
    }
    void add(std::int64_t no, double px_yuan, double qty, bool buy, int type, double t, double s, bool cross_now, double ls = 0) {
        ++n_orders;
        flush_pending();
        aff.clear();
        pre_k = buy ? count_inside(bid, px_yuan, false) : count_inside(ask, px_yuan, true);
        pre_state(buy, px_yuan);
        pre_ko = buy ? count_inside(ask, px_yuan, true) : count_inside(bid, px_yuan, false);
        pre_kw = buy ? count_worse(bid, px_yuan, false) : count_worse(ask, px_yuan, true);
        if (no <= 0 || qty <= 0) return;
        if (orders.count(no)) return;
        // CRUCIBLE_H3=net, SZ only (an SH taker's 'A' record follows its trades by design, carrying only the remainder, so netting
        // there counts every SH aggressive fill twice: 195.6M misses): trades that named this order arrived BEFORE it (300394 1209: a fill 954 ns ahead of its order, the only
        // such record in 7 days); they already took from the resting side, so the order crosses / rests only what is left
        if (early_net() && !early_.empty()) {
            const auto it = early_.find(no);
            if (it != early_.end()) {
                qty -= it->second;
                early_.erase(it);
                if (qty <= 1e-9) return;
            }
        }
        order o;
        o.no = no;
        o.qty = o.rem = qty;
        o.buy = buy;
        o.t = t;
        o.s = s;
        o.ls = ls;
        o.bo = type == best_own;
        o.is_mkt = type == market;
        o.rpx = px_yuan;
        const std::int64_t mkt = buy ? ticks(1e6) : 1;
        o.px = type == market ? mkt : type == best_own ? (best(buy ? bid : ask) > 0 ? best(buy ? bid : ask) : mkt) : ticks(px_yuan);
        // probe CRUCIBLE_BESTOWN_SNAP=1: a best-own order takes its own side's best from the latest SNAPSHOT (bid1 / ask1), not the
        // book (002384 1201 / 300122 1208: our book priced the U sell one tick above its fills, and zzqo / zzuc break there)
        static const bool bo_snap = [] { const char* e = std::getenv("CRUCIBLE_BESTOWN_SNAP"); return e && *e == '1'; }();
        if (bo_snap && type == best_own) {
            const double sp = buy ? snap_bid : snap_ask;
            if (sp > 0) o.px = ticks(sp);
        }
        if (type == market && cross_now && mkt_defer()) {
            pend.no = no, pend.px = 0, pend.o = o, pend.phantom = false;
            return;
        }
        // CRUCIBLE_TRACE_MKT=1: one stderr line per market order's order-time cross (price levels and qty taken; honours TRACE_SIDS)
        static const bool trace_mkt = [] { const char* e = std::getenv("CRUCIBLE_TRACE_MKT"); return e && *e == '1'; }();
        std::int64_t mk_last = 0;
        int mk_lv = 0;
        const double mk_q0 = o.rem;
        const bool opp_empty_at_arrival = best(buy ? ask : bid) <= 0;  // before the cross (CRUCIBLE_MKT_PRICED=empty)
        cx_lv1 = 0, cx_nlv = 0;
        if (o.px > 0 && cross_now) {
            const side_t opp = buy ? ask : bid;
            for (;;) {
                if (o.rem <= 1e-9) break;
                const std::int32_t bl = first(opp);
                const std::int64_t ob = bl < 0 ? 0 : lv[bl].px;
                if (ob <= 0 || (buy ? o.px < ob : o.px > ob)) break;
                const std::int32_t ni = first_live(lv[bl]);
                if (ni < 0) {  // a level with no live order: drop it and go on
                    erase_level(opp, bl);
                    continue;
                }
                slot& rs = orders.pool[nd[ni].slot];
                order& r = rs.second;
                const std::int64_t rno = rs.first;
                if (type == market && mkt_touch() && mk_last > 0 && lv[bl].px != mk_last) break;  // touch: first level only
                const double m = std::min(o.rem, r.rem);
                if (FILE* xf = xc_file())
                    std::fprintf(xf, "%d %lld %lld %.4f %g %.6f %.6f %d %g %g\n", sid, static_cast<long long>(no), static_cast<long long>(rno),
                                 yuan(lv[bl].px), m, r.s, ev_s, static_cast<int>(type), r.rem, o.qty);
                if (lv[bl].px != mk_last) mk_last = lv[bl].px, ++mk_lv;
                if (mk_lv == 1) cx_lv1 += m;
                cx_nlv = mk_lv;
                h2.ref(rno) += m;
                h2.ref(no) += m;
                r.rem -= m;
                o.rem -= m;
                reduce(r, m, r.rem <= 1e-9);
                if (r.rem <= 1e-9) orders.erase(&rs);
            }
            if (trace_mkt && type == market && trace_unmatched_sid_ok())
                std::fprintf(stderr, "MKTX sid=%d s=%.3f no=%lld buy=%d qty=%g taken=%g levels=%d last_px=%.4f rem=%g\n", sid, now_s,
                             static_cast<long long>(no), buy ? 1 : 0, o.qty, mk_q0 - o.rem, mk_lv, mk_last > 0 ? yuan(mk_last) : 0.0, o.rem);
            if (type == market && mkt_phantom() && o.rem <= 1e-9) {  // held with its full size: own trades decide what is left
                pend.no = no, pend.px = 0, pend.o = o, pend.phantom = true;
                pend.o.rem = o.qty;
                return;
            }
            if (o.rem <= 1e-9) {
                if (aos_size() == 2) aos(buy ? 2 : 1, o.qty);
                if (const auto ed = rest_edit(no); ed.first == 'c') {  // probe: count this fully crossed order as a rest
                    const double q = ed.second > 0 ? ed.second : o.qty;
                    aos(buy ? 2 : 1, q);
                    aff.push_back({buy, q, yuan(o.px)});
                }
                return;
            }
        }
        // probe CRUCIBLE_MKT_PRICED=norest: a MARKET order whose record carries a price > 0 does not rest its remainder (000002
        // 1201 zzho: PM's cancel of it finds nothing; 000988 1202 zzso: PM's post-order mid ignores it -- both priced market buys
        // at the limit with the ask side empty, which ours rested at the 1e6 market price)
        // =empty: only when the opposite side was EMPTY at arrival (nothing to cross; the exchange cancels such a remainder at once,
        // whatever the subtype). Plain norest is refuted: ~75 % of priced remainders rest and later trade as maker (97 census)
        static const int mkt_norest = [] {
            const char* e = std::getenv("CRUCIBLE_MKT_PRICED");
            const std::string v(e ? e : "");
            return v == "norest" ? 1 : v == "empty" ? 2 : v == "empty_all" ? 3 : 0;
        }();
        // empty_all: the zero-price market orders too (97 census: with the opposite side empty the exchange cancels both at once)
        if (mkt_norest && type == market && (px_yuan > 0 || mkt_norest == 3) && (mkt_norest == 1 || opp_empty_at_arrival)) return;
        // probe CRUCIBLE_MKT_REST=record | bottom: where a PRICED market order's remainder rests after its cross (ours: the 1e6 /
        // 1-tick market price, i.e. the TOP of its side, which zzso's mid then reads: 000988 1202). record = its record price;
        // bottom = the far end of its side (buy 1 tick, sell 1e6), out of every best / mid read
        static const int mkt_rest = [] {
            const char* e = std::getenv("CRUCIBLE_MKT_REST");
            const std::string v(e ? e : "");
            return v == "record" ? 1 : v == "bottom" ? 2 : 0;
        }();
        if (mkt_rest && type == market && px_yuan > 0) o.px = mkt_rest == 1 ? ticks(px_yuan) : (buy ? 1 : ticks(1e6));
        if (o.px > 0 && cross_now) {
            if (type == market && mkt_touch()) {  // held: rests at its last trade price (first level by default) unless cancelled
                pend.no = no, pend.px = mk_last, pend.o = o, pend.phantom = false;
                return;
            }
        }
        const std::int32_t si = orders.emplace(no, o);
        order& slot_ = orders.pool[si].second;
        if (slot_.px > 0) {
            enter(si);
            if (watched(slot_.px)) lvl_log.push_back({1.0, static_cast<double>(no), slot_.qty, slot_.rem, slot_.buy ? 1.0 : 0.0, yuan(slot_.px)});
            const bool skip_rest = rest_edit(no).first == 'x';  // probe CRUCIBLE_REST_EDIT=<no>:x
            if (!skip_rest) aos(slot_.buy ? 2 : 1, rest_size(slot_.qty, slot_.rem));
            rest_no = static_cast<double>(no), rest_px = yuan(slot_.px), rest_qty = slot_.qty, rest_rem = slot_.rem, rest_buy = slot_.buy ? 1.0 : 0.0;
            // CRUCIBLE_TRACE_AOS=<shares>: a stderr line per order that rests with at least that many shares (honours CRUCIBLE_TRACE_SIDS)
            static const double trace_aos = [] { const char* e = std::getenv("CRUCIBLE_TRACE_AOS"); return e && *e ? std::atof(e) : -1.0; }();
            if (trace_aos > 0 && slot_.rem >= trace_aos && trace_unmatched_sid_ok())
                std::fprintf(stderr, "AOS sid=%d s=%.3f no=%lld px=%.4f qty=%g rem=%g buy=%d type=%d aos_on=%d\n", sid, now_s, static_cast<long long>(no),
                             yuan(slot_.px), slot_.qty, slot_.rem, slot_.buy ? 1 : 0, type, aos_on ? 1 : 0);
            if (!skip_rest) aff.push_back({slot_.buy, slot_.rem, yuan(slot_.px)});
        }
    }
    // CRUCIBLE_TRACE_NO=<no,no,...>: trace line (stderr) per fill / cancel of these order numbers: what, no, qty, in_table,
    // in_book, rem, h2 left (diagnosis of the zzaa cancel counts)
    static bool trace_no(std::int64_t no) {
        static const std::vector<std::int64_t> v = [] {
            std::vector<std::int64_t> o;
            const char* e = std::getenv("CRUCIBLE_TRACE_NO");
            for (const char* q = e; q && *q;) {
                o.push_back(std::strtoll(q, nullptr, 10));
                q = std::strchr(q, ',');
                if (q) ++q;
            }
            return o;
        }();
        return !v.empty() && std::find(v.begin(), v.end(), no) != v.end();
    }
    void trace_ev(const char* what, std::int64_t no, double qty) {
        if (!trace_no(no)) return;
        const slot* it = orders.find(no);
        const auto* h = h2.find(no);
        std::fprintf(stderr, "TRACENO %s no=%lld qty=%g in_table=%d in_book=%d rem=%g h2=%g\n", what, static_cast<long long>(no), qty,
                     it ? 1 : 0, it && it->second.in_book ? 1 : 0, it ? it->second.rem : -1.0, h ? h->v : 0.0);
    }
    void fill(std::int64_t no, std::int64_t px, double qty) {
        if (no <= 0) return;
        trace_ev("fill_before", no, qty);
        if (!lazy_.empty()) {
            const auto lz = lazy_.find(no);
            if (lz != lazy_.end()) {  // lazy: the first trade naming the remainder: this fill is taken off, the rest rests at its price
                order o = lz->second;
                lazy_.erase(lz);
                o.px = px, o.mkt = true, o.rem -= qty;
                if (o.rem > 1e-9 && !orders.count(no)) enter(orders.emplace(no, o));
                return;
            }
        }
        if (pend.no == no && pend.phantom) {  // phantom: h2 nets exactly as in base, the held size tracks every own trade
            if (auto* h = h2.find(no)) {
                h->v -= qty;
                if (h->v <= 1e-9) h2.erase(h);
            }
            pend.o.rem -= qty, pend.px = px;
            return;
        }
        if (pend.no == no) {  // the held market order's own trade: first net its arrival cross (touch), then the remainder
            if (auto* h = h2.find(no)) {
                const double k = std::min(qty, h->v);
                h->v -= k, qty -= k;
                if (h->v <= 1e-9) h2.erase(h);
            }
            if (qty > 1e-9) pend.o.rem -= qty, pend.px = px;
            return;
        }
        slot* it = orders.find(no);
        auto* h = h2.find(no);
        if (!it && !h) {  // a fill whose number is in neither the table nor h2: dropped (CRUCIBLE_TRACE_UNMATCHED prints it)
            ++n_unmatched;
            if (early_net() && ev_mkt == 3554) early_[no] += qty;  // CRUCIBLE_H3=net (SZ only): the order arriving later crosses only the rest
            if (trace_unmatched(px))
                std::fprintf(stderr, "UNMATCHED sid=%d no=%lld px=%.4f qty=%g\n", sid, static_cast<long long>(no), yuan(px), qty);
            return;
        }
        if (!it) {
            if (h) {
                h->v -= qty;
                if (h->v <= 1e-9) h2.erase(h);
            }
            return;
        }
        if (h) {
            if (qty < h->v) {
                h->v -= qty;
                return;
            }
            qty -= h->v;
            h2.erase(h);
        }
        order& o = it->second;
        const double q = std::min(qty, o.rem);
        o.rem -= q;
        if (o.in_book) {
            if (const int am = ahead_mode(); am == 1 || (am == 2 && px != o.px) || am == 4 || am == 5 || am == 6) drop_ahead(o);
            // cont: the trade-price level drop for any maker resting off the trade price, continuous-session trades only
            const bool cont = ev_s >= 34200 && ev_s < 53820;
            if (const int am = ahead_mode(); ((am == 3 || am == 4) || (am == 5 && o.bo) || (am == 6 && cont)) && px != o.px) drop_ahead(o, px);
            else if (am == 3) drop_ahead(o);
            rec_ctx = 1;
            reduce(o, q, o.rem <= 1e-9);
            rec_ctx = 0;
        }
        if (o.rem <= 1e-9) orders.erase(it);
    }
    void cancel(std::int64_t no, double qty, double s) {
        ++n_cancels;
        if (pend.no != 0 && pend.no == no) pend.no = 0;  // a cancel record for the deferred remainder: it never rests
        if (!lazy_.empty()) lazy_.erase(no);
        flush_pending();
        if (no > 0) trace_ev("cancel_before", no, qty);
        aff.clear();
        cx_hit = false;
        pre_k = 0;
        if (no <= 0) return;
        slot* it = orders.find(no);
        if (it && !it->second.mkt) {
            const order& o = it->second;
            const double q = qty > 0 ? std::min(qty, o.rem) : o.rem;
            const int sd = o.buy ? 0 : 1;
            cx_qty[sd] += q;
            cx_cnt[sd] += 1;
            cx_age[sd] += s - o.s;
            last_cx.buy = o.buy;
            last_cx.px = yuan(o.px);
            last_cx.rpx = o.rpx;
            last_cx.mkt = o.is_mkt;
            pre_k = o.buy ? count_inside(bid, yuan(o.px), false) : count_inside(ask, yuan(o.px), true);
            cx_hit = true;
            ++cx_hits;
        }
        double left = qty > 0 ? qty : (it ? it->second.rem : 0.0);
        bool seen = it != nullptr;
        if (auto* h = h2.find(no)) {
            seen = true;
            if (h->v >= left) {
                h->v -= left;
                if (h->v <= 1e-9) h2.erase(h);
                return;
            }
            left -= h->v;
            h2.erase(h);
        }
        if (!it) {
            // CRUCIBLE_H3=net: a cancel for an order not seen yet is remembered like an early fill (the order rests only the rest)
            if (!seen && early_net() && ev_mkt == 3554 && left > 0) early_[no] += left;
            return;
        }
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
        if (pend.no != 0 && pend.no != buy_no && pend.no != sell_no) flush_pending();
        const std::int64_t px = ticks(px_yuan);
        fill(buy_no, px, qty);
        fill(sell_no, px, qty);
        last = px;
    }

    // Walk the first nlvl levels (nlvl < 0 = all) of one side, best first: f(price yuan, level qty, level count, level).
    template <class F>
    void levels(side_t sd, int nlvl, F&& f) const {
        const side_book& s = side(sd);
        cur c = begin(s);
        int k = 0;
        for (std::int32_t li; (li = next(s, sd == bid, c)) >= 0;) {
            if (nlvl >= 0 && k++ >= nlvl) break;
            const level& l = lv[li];
            f(yuan(l.px), l.qty, l.cnt, l);
        }
    }
    // The live orders of one level, queue order: g(order).
    template <class G>
    void queue(const level& l, G&& g) const {
        for (std::int32_t i = (l.epoch == revive && l.hint >= 0) ? l.hint : l.head; i >= 0; i = nd[i].next) {
            const slot& s = orders.pool[nd[i].slot];
            if (s.present && s.second.in_book) g(s.second);
        }
    }
};

}  // namespace eng
