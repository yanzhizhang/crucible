// The engine binary (C++20): events.bin + rules.tsv (+ prev.bin) -> the day-end state as JSON, one thread per stock chunk.
//   engine <events.bin> <rules.tsv | -> <out.json> [--prev prev.bin] [--chan chan.bin] [--band band.bin] [--threads N] [--marks t1,t2,... --marks-out marks.bin]
// rules.tsv "-" = the built-in table of the family classes (families/*.hpp); engine --print-rules prints it.
// --marks also writes the state as of each trading-clock mark (every event with t <= mark applied) for the model scan.
// --seed seed.bin: yesterday's carried values for the decoded families (run_cpp writes it from --prev).
// --tab tab.bin: prior-day time tables (sod.py write_tables), looked up per stock by the families (daytab.hpp).
// --sod sod.bin: start-of-day constants (research/engine/sod.py), one extra column each.
// --rows rows.bin --cols cols.txt [--rows-window a,b]: after every snapshot with exchange second in [a, b) (default
// 09:30:00 .. 14:57:00), one row of the cols.txt keys (one mark key per line, in order; a key the engine lacks = NaN).
// The work itself lives in runner.hpp (engine_ctx = everything the stocks share, stock_runner = one stock's event loop);
// this file is the batch driver: arguments, threads, the output files, the profile / latency reports.
#include <malloc.h>
#include <pthread.h>
#include <sched.h>

#include "runner.hpp"

using namespace eng;

int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--print-rules")) {  // the built-in table in rules.tsv form
        static const char* clocks[] = {"snap", "trade", "both", "bothn", "all", "bothc", "tradec"};
        for (const auto& r : builtin_rules())
            std::printf("%s\t%s%s%s\t%.17g\t%s\t%s\n", r.name.c_str(), clocks[r.clock], r.mod.empty() ? "" : "_", r.mod.c_str(), r.half, r.what.c_str(), r.seed.c_str());
        return 0;
    }
    if (argc < 4) {
        std::fprintf(stderr, "usage: engine <events.bin> <rules.tsv> <out.json> [--prev prev.bin] [--threads N] [--marks a,b --marks-out f]\n");
        return 2;
    }
    engine_ctx ctx;
    std::string err;
    if (const int rc = ctx.o.parse(argc, argv, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return rc;
    }
    const run_opts& o = ctx.o;
    int threads = o.threads;
    auto t0 = std::chrono::steady_clock::now();
    if (const int rc = ctx.load(err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return rc;
    }
    const event* ev = ctx.ev;
    const auto& ranges = ctx.ranges;
    const std::size_t nk = ctx.nk, nm = ctx.nm, nc = ctx.nc, rec_len = ctx.rec_len;
    std::vector<std::string> out(ranges.size());
    std::vector<std::vector<double>> mout(nm ? ranges.size() : 0);
    std::ofstream rows_f;
    std::mutex rows_mu;
    std::uint64_t n_rows = 0;
    // rows.bin: "CRURW001", n_cols (u32), pad (u32), keys length (u64), keys (newline-joined), resolved flag per column (u8, padded
    // to 8); then records until EOF: sid (i64), exchange second, trading clock, local second, the n_cols values.
    if (o.rows_out) {
        rows_f.open(o.rows_out, std::ios::binary);
        std::string keys;
        for (const auto& c : ctx.cols) keys += c + '\n';
        const std::uint32_t nc = static_cast<std::uint32_t>(ctx.cols.size()), pad = 0;
        const std::uint64_t kl = keys.size();
        rows_f.write("CRURW001", 8);
        rows_f.write(reinterpret_cast<const char*>(&nc), 4);
        rows_f.write(reinterpret_cast<const char*>(&pad), 4);
        rows_f.write(reinterpret_cast<const char*>(&kl), 8);
        rows_f.write(keys.data(), static_cast<std::streamsize>(kl));
        std::string flags(ctx.cols.size(), '\0');
        for (std::size_t i = 0; i < ctx.cols.size(); ++i) flags[i] = ctx.col_at[i] >= 0 ? 1 : 0;
        flags.resize((flags.size() + 7) / 8 * 8, '\0');
        rows_f.write(flags.data(), static_cast<std::streamsize>(flags.size()));
    }
    std::mutex prof_mu;
    prof_acc prof_tot;
    lat_acc lat_tot;
    // Jitter knobs, no effect on any output. CRUCIBLE_PIN=1: worker i stays on the i-th CPU this process may run on (so
    // `taskset -c <list>` picks the cores, and two runs on one box must be given different lists). A stock's state is
    // allocated and first written by the worker that runs it, so with pinning it also lives on that worker's NUMA node.
    // CRUCIBLE_PREFAULT=1: freed memory stays in the process (no trim, no per-vector mmap) so big buffers are not faulted
    // in again per stock; with the flat book (-DCRUCIBLE_HOB_FLAT) the book is also sized for the stock's whole day and
    // its pages written before the first event (stock_runner). The event file is already mapped with MAP_POPULATE.
    const bool pin = std::getenv("CRUCIBLE_PIN") && *std::getenv("CRUCIBLE_PIN") == '1';
    std::vector<int> cpus;
    if (pin) {
        cpu_set_t cs;
        CPU_ZERO(&cs);
        if (sched_getaffinity(0, sizeof cs, &cs) == 0)
            for (int c = 0; c < CPU_SETSIZE; ++c)
                if (CPU_ISSET(c, &cs)) cpus.push_back(c);
        std::fprintf(stderr, "pin: %zu CPUs allowed, %d workers%s\n", cpus.size(), threads,
                     static_cast<std::size_t>(threads) > cpus.size() ? " (more workers than CPUs: the rest share)" : "");
    }
    if (ctx.prefault) {
        mallopt(M_TRIM_THRESHOLD, -1);
        mallopt(M_MMAP_MAX, 0);
    }
    std::vector<std::size_t> order(ranges.size());  // largest stocks first: the last thread to finish is not stuck on a big one
    for (std::size_t r = 0; r < order.size(); ++r) order[r] = r;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) {
        return ranges[x].second - ranges[x].first > ranges[y].second - ranges[y].first;
    });
    std::atomic<std::size_t> next{0};
    auto work = [&](int ti) {
        if (pin && !cpus.empty()) {
            cpu_set_t one;
            CPU_ZERO(&one);
            CPU_SET(cpus[static_cast<std::size_t>(ti) % cpus.size()], &one);
            pthread_setaffinity_np(pthread_self(), sizeof one, &one);
        }
        for (std::size_t q; (q = next.fetch_add(1)) < ranges.size();) {
            const std::size_t r = order[q];
            const event* const day = ev + ranges[r].first;
            const std::size_t n_day = ranges[r].second - ranges[r].first;
            std::vector<double> rbuf;  // this stock's row records
            if (ctx.want_rows) {  // sized once: at most one record per in-window snapshot
                std::size_t nsnap = 0;
                for (std::size_t i = 0; i < n_day; ++i) nsnap += day[i].kind == 0 && day[i].s >= o.row_lo && day[i].s < o.row_hi;
                rbuf.resize((o.rows_out ? nsnap : 1) * rec_len);  // grade only: one record at a time
            }
            stock_runner run(ctx, day->sid, day, n_day);
            double* rp = rbuf.data();
            for (std::size_t i = 0; i < n_day; ++i) {
                if (run.feed(day[i], rp) && o.rows_out) rp += rec_len;
                if (run.take_pending(rp) && o.rows_out) rp += rec_len;  // CRUCIBLE_OPEN_ROW: the deferred open row
            }
            out[r] = run.finish();
            if (run.take_pending(rp) && o.rows_out) rp += rec_len;
            if (nm) mout[r] = std::move(run.mout);
            if (o.rows_out && rp != rbuf.data()) {
                std::lock_guard<std::mutex> g(rows_mu);
                rows_f.write(reinterpret_cast<const char*>(rbuf.data()), static_cast<std::streamsize>((rp - rbuf.data()) * 8));
                n_rows += static_cast<std::uint64_t>(rp - rbuf.data()) / rec_len;
            }
        }
        if (g_prof) {  // fold this thread's timers into the totals before the thread (and its thread_local) ends
            std::lock_guard<std::mutex> g(prof_mu);
            const auto& a = prof_local();
            if (prof_tot.seg_ns.size() < a.seg_ns.size()) prof_tot.seg_ns.resize(a.seg_ns.size(), 0);
            for (std::size_t s = 0; s < a.seg_ns.size(); ++s) prof_tot.seg_ns[s] += a.seg_ns[s];
            prof_tot.row_ns += a.row_ns;
            prof_tot.all_ns += a.all_ns;
            prof_tot.flat_ns += a.flat_ns;
        }
        if (g_lat) {
            std::lock_guard<std::mutex> g(prof_mu);
            const auto& a = lat_local();
            lat_tot.ev.merge(a.ev);
            lat_tot.row.merge(a.row);
            lat_tot.tick.merge(a.tick);
        }
    };
    if (threads < 1) threads = 1;
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; ++i) pool.emplace_back(work, i);
    work(0);
    for (auto& t : pool) t.join();
    std::fprintf(stderr, "rule Emas seeded: %zu over %zu stocks (%zu rules, %zu seed keys)\n", ctx.n_rule_seeded.load(), ctx.n_rule_stocks.load(), ctx.rules.size(), seed_keys().size());
    if (std::getenv("CRUCIBLE_PEEK")) std::fprintf(stderr, "CRUCIBLE_PEEK: %ld rows read the peek book\n", eng::stock_runner::peek_rows_total.load());
    if (g_lat) {
        lat_tot.ev.print("event");
        lat_tot.row.print("row");
        lat_tot.tick.print("tick");
    }
    if (g_prof) {  // summed over threads: CPU seconds, not wall
        std::printf("profile: stocks %.2fs cpu, of which scored rows %.2fs, events %.2fs\n", prof_tot.all_ns * 1e-9,
                    prof_tot.row_ns * 1e-9, (prof_tot.all_ns - prof_tot.row_ns) * 1e-9);
        std::printf("profile: flat book copy %.2fs (inside scored rows, in no block)\n", prof_tot.flat_ns * 1e-9);
        std::vector<std::pair<std::int64_t, std::size_t>> by;
        for (std::size_t s = 0; s < prof_tot.seg_ns.size(); ++s) by.emplace_back(prof_tot.seg_ns[s], s);
        std::sort(by.rbegin(), by.rend());
        for (const auto& [ns, s] : by) {
            if (ns <= 0) continue;
            const std::string nm = s < ctx.plan.start.size() && ctx.plan.start[s] < ctx.mkeys.size() ? family_stem(ctx.mkeys[ctx.plan.start[s]]) : "?";
            std::printf("profile: block %2zu %-8s %8.3fs\n", s, nm.c_str(), ns * 1e-9);
        }
    }
    std::ofstream f(o.state_out, std::ios::binary);
    f << '{';
    for (std::size_t r = 0; r < ranges.size(); ++r) {
        if (r) f << ',';
        f << '"' << ev[ranges[r].first].sid << "\":" << out[r];
    }
    f << "}\n";
    if (nm) {  // "CRUMK001", n_stocks, n_marks, n_keys, marks, keys (newline-joined, length-prefixed), then per stock: sid (int64) + values
        std::ofstream g(o.marks_out, std::ios::binary);
        std::string keys;
        for (const auto& k : ctx.mkeys) keys += k + '\n';
        const std::uint64_t ns = ranges.size(), kl = keys.size();
        const std::uint32_t m32 = static_cast<std::uint32_t>(nm), k32 = static_cast<std::uint32_t>(nk);
        g.write("CRUMK001", 8);
        g.write(reinterpret_cast<const char*>(&ns), 8);
        g.write(reinterpret_cast<const char*>(&m32), 4);
        g.write(reinterpret_cast<const char*>(&k32), 4);
        g.write(reinterpret_cast<const char*>(o.marks.data()), static_cast<std::streamsize>(nm * 8));
        g.write(reinterpret_cast<const char*>(&kl), 8);
        g.write(keys.data(), static_cast<std::streamsize>(kl));
        for (std::size_t r = 0; r < ranges.size(); ++r) {
            const std::int64_t sid = ev[ranges[r].first].sid;
            g.write(reinterpret_cast<const char*>(&sid), 8);
            g.write(reinterpret_cast<const char*>(mout[r].data()), static_cast<std::streamsize>(nm * nk * 8));
        }
    }
    if (o.grade_path) ctx.grader.finish(o.grade_out, ctx.col_at);
    if (o.rows_out) {
        std::size_t hit = 0;
        for (int c : ctx.col_at) hit += c >= 0;
        std::printf("engine: %llu rows x %zu columns (%zu known to the engine) -> %s\n", static_cast<unsigned long long>(n_rows), nc, hit, o.rows_out);
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("engine: %zu stocks, %llu events, %zu rules, %d threads, %.2fs\n", ranges.size(),
                static_cast<unsigned long long>(ctx.h.n_events), ctx.rules.size(), threads, sec);
    return 0;
}
