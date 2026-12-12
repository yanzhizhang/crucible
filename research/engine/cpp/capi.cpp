// The engine as a shared library with a C ABI (research/engine/pyengine.py loads it with ctypes): the same context and
// the same per-stock event loop as the binary (runner.hpp), fed by the caller one event or a batch at a time.
//   g++ -std=c++20 -O2 -DNDEBUG -ffp-contract=off -fPIC -shared -pthread capi.cpp -o libengine.so
// Every function returns >= 0 on success and a negative ce_* code on failure; ce_last_error() then holds the reason (per
// thread). No exception crosses the ABI. ONE context per process: the engine keeps its key lists as process globals and
// reads several env knobs once (some when the library is loaded), so set the environment before loading it.
// Threads: a context may be shared; a stock handle belongs to one thread at a time. Different stocks may run in parallel.
#include <cstdint>
#include <exception>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

#include "runner.hpp"

using namespace eng;

namespace {

enum : int { ce_ok = 0, ce_err_arg = -1, ce_err_input = -2, ce_err_state = -3, ce_err_internal = -4 };

thread_local std::string g_err;

int fail(int code, const std::string& what) {
    g_err = what;
    return code;
}

// Run f; an exception becomes a code and the last-error string.
template <class F>
auto guard(F&& f) noexcept -> decltype(f()) {
    try {
        return f();
    } catch (const std::bad_alloc&) {
        return fail(ce_err_internal, "out of memory");
    } catch (const std::exception& e) {
        return fail(ce_err_input, e.what());
    } catch (...) {
        return fail(ce_err_internal, "unknown exception");
    }
}

std::atomic<bool> g_made{false};  // a context was created in this process

}  // namespace

struct ce_engine {
    std::vector<std::string> args;  // owns what run_opts points into
    engine_ctx ctx;
    std::unordered_map<std::int32_t, std::size_t> range_of;  // sid -> index into ctx.ranges (the mapped event file)
};

struct ce_stock {
    ce_engine* eng;
    stock_runner run;
    std::string json;
    bool done = false;
    ce_stock(ce_engine* e, std::int32_t sid, const event* day, std::size_t n) : eng(e), run(e->ctx, sid, day, n) {}
};

// One order as the views report it.
struct ce_order_info {
    std::int64_t no;
    double px, qty, rem;  // price (yuan), original and remaining quantity
    double t, s;          // arrival: trading clock of local receipt, exchange second of day
    std::int32_t buy, in_book;
};

extern "C" {

#define CE_API __attribute__((visibility("default")))

CE_API const char* ce_last_error(void) { return g_err.c_str(); }

CE_API std::int64_t ce_event_size(void) { return static_cast<std::int64_t>(sizeof(event)); }

// 1 = the flat book (the default), 0 = the node book (-DCRUCIBLE_HOB_NODE).
CE_API int ce_flat_book(void) {
#ifdef CRUCIBLE_HOB_FLAT
    return 1;
#else
    return 0;
#endif
}

// The binary's command line without argv[0]: <events.bin | -> <rules.tsv | -> <ignored> [options]. "-" for the events =
// the caller brings them (then no ex-rights rescale and no CRUCIBLE_PREFAULT sizing: both read the file). --cols <file>
// alone turns the scored rows on ("*" = every mark key); --marks needs no --marks-out; --rows / --marks-out / --grade
// paths are not written by the library.
CE_API int ce_engine_new(int argc, const char* const* argv, ce_engine** out) {
    return guard([&]() -> int {
        if (!out || argc < 3 || !argv) return fail(ce_err_arg, "ce_engine_new wants <events.bin | -> <rules.tsv | -> <out> [options]");
        *out = nullptr;
        if (g_made.exchange(true))
            return fail(ce_err_state, "one engine context per process (the key lists are process globals; a context whose inputs failed to load counts)");
        auto e = std::make_unique<ce_engine>();
        e->args.emplace_back("engine");
        for (int i = 0; i < argc; ++i) e->args.emplace_back(argv[i] ? argv[i] : "");
        std::vector<char*> av;
        for (auto& a : e->args) av.push_back(a.data());
        std::string err;
        e->ctx.o.lib = true;
        const bool bad = e->ctx.o.parse(static_cast<int>(av.size()), av.data(), err) != 0;
        if (bad || e->ctx.o.grade_path) {  // nothing global was touched yet: the caller may try again
            g_made = false;
            return fail(ce_err_arg, bad ? err : "--grade is the binary's: the library hands the rows to the caller");
        }
        if (e->ctx.load(err)) return fail(ce_err_input, err);
        for (std::size_t r = 0; r < e->ctx.ranges.size(); ++r) e->range_of.emplace(e->ctx.ev[e->ctx.ranges[r].first].sid, r);
        *out = e.release();
        return ce_ok;
    });
}

CE_API void ce_engine_free(ce_engine* e) { delete e; }

// The keys of one mark row (every value the engine can report), and the marks.
CE_API std::int64_t ce_n_keys(const ce_engine* e) { return e ? static_cast<std::int64_t>(e->ctx.nk) : fail(ce_err_arg, "null engine"); }
CE_API const char* ce_key(const ce_engine* e, std::int64_t i) {
    return e && i >= 0 && static_cast<std::size_t>(i) < e->ctx.nk ? e->ctx.mkeys[static_cast<std::size_t>(i)].c_str() : nullptr;
}
CE_API std::int64_t ce_n_marks(const ce_engine* e) { return e ? static_cast<std::int64_t>(e->ctx.nm) : fail(ce_err_arg, "null engine"); }
CE_API const double* ce_marks(const ce_engine* e) { return e ? e->ctx.o.marks.data() : nullptr; }

// The columns of a scored row (0 = rows are off). A row record is ce_row_len doubles: sid (int64 bits), exchange second,
// trading clock, local second, then the columns. ce_col_known: 1 = a mark key, 0 = unknown to the engine (always NaN).
CE_API std::int64_t ce_n_cols(const ce_engine* e) { return e ? static_cast<std::int64_t>(e->ctx.want_rows ? e->ctx.nc : 0) : fail(ce_err_arg, "null engine"); }
CE_API const char* ce_col(const ce_engine* e, std::int64_t i) {
    return e && i >= 0 && static_cast<std::size_t>(i) < e->ctx.cols.size() ? e->ctx.cols[static_cast<std::size_t>(i)].c_str() : nullptr;
}
CE_API int ce_col_known(const ce_engine* e, std::int64_t i) {
    if (!e || i < 0 || static_cast<std::size_t>(i) >= e->ctx.col_at.size()) return fail(ce_err_arg, "no such column");
    return e->ctx.col_at[static_cast<std::size_t>(i)] >= 0 ? 1 : 0;
}
CE_API std::int64_t ce_row_len(const ce_engine* e) { return e ? static_cast<std::int64_t>(e->ctx.want_rows ? e->ctx.rec_len : 0) : fail(ce_err_arg, "null engine"); }

// The stocks of the mapped event file, file order: sid, its events (a pointer into the mapping, valid while the context
// lives) and their count.
CE_API std::int64_t ce_n_stocks(const ce_engine* e) { return e ? static_cast<std::int64_t>(e->ctx.ranges.size()) : fail(ce_err_arg, "null engine"); }
CE_API int ce_stock_events(const ce_engine* e, std::int64_t i, std::int32_t* sid, const event** ev, std::int64_t* n) {
    if (!e || i < 0 || static_cast<std::size_t>(i) >= e->ctx.ranges.size()) return fail(ce_err_arg, "no such stock index");
    const auto& rg = e->ctx.ranges[static_cast<std::size_t>(i)];
    if (sid) *sid = e->ctx.ev[rg.first].sid;
    if (ev) *ev = e->ctx.ev + rg.first;
    if (n) *n = static_cast<std::int64_t>(rg.second - rg.first);
    return ce_ok;
}

// The rule-Ema seeding counters the binary logs at the end: Emas seeded, stocks created.
CE_API void ce_seed_counts(const ce_engine* e, std::int64_t* emas, std::int64_t* stocks) {
    if (emas) *emas = e ? static_cast<std::int64_t>(e->ctx.n_rule_seeded.load()) : 0;
    if (stocks) *stocks = e ? static_cast<std::int64_t>(e->ctx.n_rule_stocks.load()) : 0;
}

// One stock at the start of its day, seeded from the context (seed / prev / chan / band / sod).
CE_API int ce_stock_new(ce_engine* e, std::int32_t sid, ce_stock** out) {
    return guard([&]() -> int {
        if (!e || !out) return fail(ce_err_arg, "null argument");
        *out = nullptr;
        const event* day = nullptr;
        std::size_t n = 0;
        if (auto it = e->range_of.find(sid); it != e->range_of.end()) {  // its day in the mapped file: the flat book's prefault sizing
            const auto& rg = e->ctx.ranges[it->second];
            day = e->ctx.ev + rg.first;
            n = rg.second - rg.first;
        }
        *out = new ce_stock(e, sid, day, n);
        return ce_ok;
    });
}

CE_API void ce_stock_free(ce_stock* s) { delete s; }

// Apply events in order. Each scored snapshot writes one row record into rows (cap_rows records of ce_row_len doubles).
// Stops before a snapshot when rows is full; *n_done = events applied. Returns the rows written.
CE_API std::int64_t ce_feed(ce_stock* s, const event* ev, std::int64_t n, double* rows, std::int64_t cap_rows, std::int64_t* n_done) {
    return guard([&]() -> std::int64_t {
        if (n_done) *n_done = 0;
        if (!s || (n > 0 && !ev) || n < 0) return fail(ce_err_arg, "null stock or events");
        if (s->done) return fail(ce_err_state, "feed after finish");
        const bool want = s->eng->ctx.want_rows;
        const std::size_t len = s->eng->ctx.rec_len;
        if (want && cap_rows > 0 && !rows) return fail(ce_err_arg, "null row buffer");
        std::int64_t k = 0, i = 0;
        for (; i < n; ++i) {
            if (want && ev[i].kind == 0 && k >= cap_rows) break;  // only a snapshot can write a row
            if (s->run.feed(ev[i], want ? rows + static_cast<std::size_t>(k) * len : nullptr)) ++k;
            if (want && k < cap_rows && s->run.take_pending(rows + static_cast<std::size_t>(k) * len)) ++k;  // CRUCIBLE_OPEN_ROW
        }
        if (n_done) *n_done = i;
        return k;
    });
}

// Close the day: the marks no event reached, then the state as JSON (owned by the stock, valid until it is freed).
CE_API int ce_finish(ce_stock* s, const char** json, std::int64_t* len) {
    return guard([&]() -> int {
        if (!s) return fail(ce_err_arg, "null stock");
        if (!s->done) {
            s->json = s->run.finish();
            s->done = true;
        }
        if (json) *json = s->json.data();
        if (len) *len = static_cast<std::int64_t>(s->json.size());
        return ce_ok;
    });
}

// The stock's mark rows: ce_n_marks x ce_n_keys doubles, NaN for a mark not passed yet (all filled after ce_finish).
CE_API const double* ce_mark_rows(const ce_stock* s) { return s && !s->run.mout.empty() ? s->run.mout.data() : nullptr; }

// ---- read-only views of the book (side: 0 = bid, 1 = ask), as it stands after the last event fed ----

// Best bid / ask in yuan, 0 for an empty side.
CE_API int ce_best(const ce_stock* s, double* bid, double* ask) {
    return guard([&]() -> int {
        if (!s) return fail(ce_err_arg, "null stock");
        const hob& b = s->run.st.book;
        if (bid) *bid = hob::yuan(b.best(hob::bid));
        if (ask) *ask = hob::yuan(b.best(hob::ask));
        return ce_ok;
    });
}

// The first n levels of a side, best first (n < 0 = all): price, quantity, order count. Returns the levels on the side;
// at most cap are written.
CE_API std::int64_t ce_levels(const ce_stock* s, int side, std::int64_t n, std::int64_t cap, double* px, double* qty, std::int64_t* cnt) {
    return guard([&]() -> std::int64_t {
        if (!s || (side != 0 && side != 1)) return fail(ce_err_arg, "null stock or bad side");
        std::int64_t k = 0;
        s->run.st.book.levels(static_cast<hob::side_t>(side), n < 0 ? -1 : static_cast<int>(std::min<std::int64_t>(n, 1 << 30)),
                              [&](double p, double q, int c, const hob::level&) {
                                  if (k < cap) {
                                      if (px) px[k] = p;
                                      if (qty) qty[k] = q;
                                      if (cnt) cnt[k] = c;
                                  }
                                  ++k;
                              });
        return k;
    });
}

// The resting orders of the level at a price, queue order. Returns how many rest there (0 = no such level); at most cap
// are written.
CE_API std::int64_t ce_queue(const ce_stock* s, int side, double price, std::int64_t cap, ce_order_info* out) {
    return guard([&]() -> std::int64_t {
        if (!s || (side != 0 && side != 1)) return fail(ce_err_arg, "null stock or bad side");
        const hob& b = s->run.st.book;
        const std::int64_t want = hob::ticks(price);
        std::int64_t k = 0;
        b.levels(static_cast<hob::side_t>(side), -1, [&](double p, double, int, const hob::level& l) {
            if (hob::ticks(p) != want) return;
            b.queue(l, [&](const hob::order& o) {
                if (k < cap && out) out[k] = {o.no, hob::yuan(o.px), o.qty, o.rem, o.t, o.s, o.buy ? 1 : 0, o.in_book ? 1 : 0};
                ++k;
            });
        });
        return k;
    });
}

// One order by number: 1 = known (it may have left the book: in_book 0), 0 = unknown.
CE_API int ce_order(const ce_stock* s, std::int64_t no, ce_order_info* out) {
    return guard([&]() -> int {
        if (!s) return fail(ce_err_arg, "null stock");
        if (no <= 0) return 0;
        const hob& b = s->run.st.book;
        const auto it = b.orders.find(no);
        if (it == b.orders.end()) return 0;
        const hob::order& o = it->second;
        if (out) *out = {o.no, hob::yuan(o.px), o.qty, o.rem, o.t, o.s, o.buy ? 1 : 0, o.in_book ? 1 : 0};
        return 1;
    });
}

}  // extern "C"
