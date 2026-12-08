// lag_journal: what a book (hob_node, hob_flat) needs to show itself as it was right after the latest ORDER record.
// PM keeps a per-level view ("lvlPlain": per price a qty, an order count, the order list) next to its order-level book and
// refreshes it only when an order record has been applied; trade and cancel records between two order records change the
// order-level book at once but reach the level view with the next order record. CRUCIBLE_LVL_LAG=1 (runner.hpp) turns the
// journal on; book_flat::build_lag (hob.hpp) builds the level view from the live book plus the journal.
// While on, a trade / cancel record (rec_ctx 1 / 2) writes, before it changes anything:
// - per resting order, once: its number and its remaining qty, arrival t and s
// - per price level, once: its qty and order count, exact (the qty is a running double sum: it is restored, not re-added)
// - per price level whose queue is about to lose entries (a compaction, the level erased), once: the queue's order numbers
// No order arrives between two order records, so a queue only loses entries there: the saved queue, or the live one when
// none was saved, is the queue as the order record left it, and an entry was live then when its number is journaled or
// still live now. That holds for the old entries of a re-used number too (hob_flat.hpp), which have no place of their own
// in any arrival order and may sit in levels the journal does not name: a book that has seen a re-used number wake old
// entries has every queue entry looked up (B::lag_slow). The runner clears the journal right after every order record.
// Off: one branch per site.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace eng {

struct lag_journal {
    struct ord {
        std::int64_t no;
        double rem, t, s;
    };
    struct lvl {
        std::int64_t px;       // ticks
        double qty;
        int cnt, side;         // side as hob::side_t (bid = 0, ask = 1)
        std::uint32_t qb, qe;  // the saved queue: Q[qb .. qe)
        bool has_q;
    };
    // int64 key -> index; cleared in O(1) by a generation stamp, nothing allocated until the first entry
    struct tab {
        struct cell {
            std::int64_t k;
            std::uint32_t gen;
            std::int32_t v;
        };
        std::vector<cell> c;
        std::uint32_t gen = 1;
        std::size_t n = 0;
        std::size_t home(std::int64_t k) const { return static_cast<std::size_t>((static_cast<std::uint64_t>(k) * 0x9E3779B97F4A7C15ull) >> 20) & (c.size() - 1); }
        std::int32_t find(std::int64_t k) const {
            if (n == 0) return -1;
            for (std::size_t i = home(k);; i = (i + 1) & (c.size() - 1)) {
                if (c[i].gen != gen) return -1;
                if (c[i].k == k) return c[i].v;
            }
        }
        void put(std::int64_t k, std::int32_t v) {  // k must not be there
            if ((n + 1) * 2 > c.size()) grow();
            std::size_t i = home(k);
            while (c[i].gen == gen) i = (i + 1) & (c.size() - 1);
            c[i] = cell{k, gen, v};
            ++n;
        }
        void grow() {
            std::vector<cell> old;
            old.swap(c);
            c.assign(old.empty() ? 64 : old.size() * 2, cell{0, 0, 0});
            const std::uint32_t g = gen;
            gen = 1;
            n = 0;
            for (const cell& x : old)
                if (x.gen == g) put(x.k, x.v);
        }
        void clear() {
            if (n == 0) return;
            n = 0;
            if (++gen == 0) {
                for (cell& x : c) x.gen = 0;
                gen = 1;
            }
        }
    };

    bool on = false;
    std::vector<ord> O;
    std::vector<lvl> L;
    std::vector<std::int64_t> Q;
    tab ot, lt;

    bool pending() const { return !O.empty() || !L.empty(); }
    void clear() {
        if (!pending()) return;
        O.clear();
        L.clear();
        Q.clear();
        ot.clear();
        lt.clear();
    }
    // A resting order is about to be reduced or to leave the book.
    void order(std::int64_t no, double rem, double t, double s) {
        if (ot.find(no) >= 0) return;
        ot.put(no, static_cast<std::int32_t>(O.size()));
        O.push_back({no, rem, t, s});
    }
    const ord* find_order(std::int64_t no) const {
        const std::int32_t i = ot.find(no);
        return i < 0 ? nullptr : &O[static_cast<std::size_t>(i)];
    }
    // A level's qty or count is about to change; returns its entry.
    lvl& level(int side, std::int64_t px, double qty, int cnt) {
        const std::int64_t key = px * 2 + side;
        std::int32_t i = lt.find(key);
        if (i < 0) {
            i = static_cast<std::int32_t>(L.size());
            lt.put(key, i);
            L.push_back({px, qty, cnt, side, 0, 0, false});
        }
        return L[static_cast<std::size_t>(i)];
    }
    // A level's queue is about to lose entries: walk(f) calls f(order number) for every entry, stale ones too, queue order.
    template <class W>
    void level_queue(int side, std::int64_t px, double qty, int cnt, W&& walk) {
        lvl& l = level(side, px, qty, cnt);
        if (l.has_q) return;
        l.has_q = true;
        l.qb = static_cast<std::uint32_t>(Q.size());
        walk([&](std::int64_t no) { Q.push_back(no); });
        l.qe = static_cast<std::uint32_t>(Q.size());
    }
};

}  // namespace eng
