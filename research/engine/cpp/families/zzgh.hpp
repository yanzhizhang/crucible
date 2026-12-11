// zzgh / zzgh2: per slot the buy / sell trade-amount imbalance as a code 0..4 (edges -0.6 / -0.2 / 0.2 / 0.6, empty slot 2),
// trades placed by their local trading-clock time (r241: best of local / exchange / snapshot-gated; r242: amount weighting).
// cfg.json: zzgh blen 15 (948 slots), zzgh2 blen 10 (1422 slots). zzgh.nb: the session's amount imbalance (+ variants);
// zzgh2.nb / zzgh.nb|slots: the imbalance over slots 0 .. n-2 (the last slot dropped, r225b's best).
#pragma once

#include <cstdlib>

#include "variants.hpp"
#include "base.hpp"

namespace eng {

template <int N>
struct zzgh_t : family {
    static constexpr status st = status::guessed;
    std::vector<double> buy = std::vector<double>(N, 0.0), sell = std::vector<double>(N, 0.0);
    long last_k = -1;          // the latest bin a trade went into
    std::vector<double> tab;   // T: yesterday's per-bin table (seed <name>.c.0 .. c.<nb-1>)
    double off = 0.0;          // [0xf8]: the offset, seed <name>.nb (0 when nothing is loaded)
    // the dumped <name>.nb: the imbalance x of the latest output call that computed one, yesterday's value until then (PM's
    // cuts, 1204: at 09:30:03 the seed is untouched; at 09:30:30 zzgh.nb is the imbalance of the trades up to 09:30:15 = bins
    // 0 .. m-1 of that call, and zzgh2.nb differs because its bins are 10 s)
    mutable double nbv = 0.0;
    // (PM's four cuts match to the last bit; the code's offset stays yesterday's value all day)
    static double imb(double b, double s) { return b + s ? (b - s) / (b + s) : qnan; }
    mutable std::int32_t sid_ = 0;  // for the trace row (out has no tape)
    mutable bool bins_done = false;
    long side_k[2] = {-1, -1};      // the latest bin each side pushed into (buy, sell)
    double side_x[2] = {0.0, 0.0};  // and the amount of its latest trade
    void on_trade(const tape& tp, double t, double s, double amt, double side) {
        sid_ = tp.sid;
        // CRUCIBLE_ZZGH_CLK=exch: place trades on the EXCHANGE trading clock (probe for the overnight table's opening bins)
        static const bool exch = [] { const char* e = std::getenv("CRUCIBLE_ZZGH_CLK"); return e && std::string(e) == "exch"; }();
        if (exch) t = s < 46800.0 ? s - 34200.0 : s - 39600.0;
        if (34200 <= s && s < 53820 && 0 <= t && t < session) {
            std::size_t k = static_cast<std::size_t>(std::floor(t / (session / N)));
            // Each side is PM's binned sampler (0x133d50): a push that skips bins fills them with the LAST PUSHED VALUE, the
            // amount of that side's previous trade, so a bin with no buy (sell) trade holds the last buy (sell) fill's amount
            // (probe, 600958 1204: PM's buy bins 20, 33, 43 = 40,000, 39,200, 799 where the ring has no buy). Graded
            // 2026-12-10: zzgh.b / zzgh2.b 1.0000 on six days, state .93-.99 -> .995-1.000.
            if (side > 0 || side < 0) {
                const int sd = side > 0 ? 0 : 1;
                std::vector<double>& v = sd == 0 ? buy : sell;
                if (side_k[sd] >= 0)
                    for (long j = side_k[sd] + 1; j < static_cast<long>(k); ++j) v[static_cast<std::size_t>(j)] = side_x[sd];
                if (static_cast<long>(k) > side_k[sd]) side_k[sd] = static_cast<long>(k);
                side_x[sd] = amt;
            }
            buy[k] += side > 0 ? amt : 0.0;
            sell[k] += side < 0 ? amt : 0.0;
            if (static_cast<long>(k) > last_k) last_k = static_cast<long>(k);
        }
    }
    // ZZGH slot-12 carry from yesterday's .jz: T[i] = c.<i> for every bin i (the band codes, 0 = no entry); the offset [0xf8]
    // = <name>.nb, which PM stores as a float (the whole-day imbalance), not a count
    void seed(const std::vector<double>* row, const std::string& name) {
        tab.assign(N, 0.0);
        for (std::size_t i = 0; i < N; ++i) {
            const double v = seed_of(row, name + ".c." + std::to_string(i));
            tab[i] = std::isnan(v) ? 0.0 : v;
        }
        const double nb = seed_of(row, name + ".nb");
        if (!std::isnan(nb)) off = nb;
        nbv = off;
    }
    // ZZGH slot 7 (docs/specs/ZZGH.md): a = imbalance of the mean buy / sell amount over the last m bins, b = 25m + 5c + T[m].
    // Window = bins 0 .. m-1 (0x133ca0(B, end = m, start = 0), relay 2026-12-02). Open: the sampler holds the last value
    // pushed and forward-fills skipped bins; here a bin is the bin's trade-amount sum and a no-trade bin is 0 (the day-end
    // codes, with empty = 2, matched PM ~97% that way). Re-check if zzgh.b disagrees on 97.
    void out(double*& o, double t) const {
        const double w = session / N;
        if (!(t > 0)) {
            *o++ = 0.0;
            *o++ = 0.0;
            return;
        }
        long m = static_cast<long>(std::floor(t / w));
        if (std::fmod(t, w) < static_cast<double>(static_cast<long>(w) / 2)) m -= 1;
        if (m <= 0 || last_k < 0) {
            *o++ = 0.0;
            *o++ = 0.0;
            return;
        }
        double sa = 0, sb = 0, n = 0;
        for (long k = 0; k < m && k < N; ++k, n += 1) {
            sa += buy[static_cast<std::size_t>(k)];
            sb += sell[static_cast<std::size_t>(k)];
        }
        const double a = n > 0 ? sa / n : 0.0, b = n > 0 ? sb / n : 0.0;
        if (a == 0 || b == 0 || std::isnan(a) || std::isnan(b)) {
            *o++ = 0.0;
            *o++ = 0.0;
            return;
        }
        const double x = (a - b) / (a + b), y = x - off;
        nbv = x;
        const int c = y > 0.6 ? 4 : y > 0.2 ? 3 : y > -0.2 ? 2 : y > -0.6 ? 1 : 0;
        const double tm = static_cast<std::size_t>(m) < tab.size() ? tab[static_cast<std::size_t>(m)] : 0.0;
        // trace CRUCIBLE_ZZGH_BINS_T=<trading clock>: at the first output call at or after it, one row per bin of the window:
        // "<term> bin <sid> t k buy sell" (to set beside PM's extracted arrays)
        static const double bins_t = [] { const char* e = std::getenv("CRUCIBLE_ZZGH_BINS_T"); return e && *e ? std::atof(e) : -1.0; }();
        if (bins_t >= 0 && !bins_done && t >= bins_t) {
            bins_done = true;
            for (long k = 0; k < m && k < N; ++k)
                ptrace_().row(N == 948 ? "zzgh" : "zzgh2", "bin", sid_, {t, static_cast<double>(k), buy[static_cast<std::size_t>(k)], sell[static_cast<std::size_t>(k)]});
        }
        // trace: t m last_trade_bin mean_buy mean_sell bins x offset y code T[m] b
        ptrace_().row(N == 948 ? "zzgh" : "zzgh2", "out", sid_, {t, static_cast<double>(m), static_cast<double>(last_k), a, b, n, x, off, y, static_cast<double>(c), tm,
                                                              25.0 * static_cast<double>(m) + 5.0 * c + tm});
        *o++ = x;
        *o++ = 25.0 * static_cast<double>(m) + 5.0 * c + tm;
    }
    double nb_slots() const {
        double b = 0, s = 0;
        for (int k = 0; k + 1 < N; ++k) { b += buy[k]; s += sell[k]; }
        return imb(b, s);
    }
    void codes(std::string& o, const char* name) const {
        for (int k = 0; k < N; ++k) {
            double b = buy[k], s = sell[k];
            int code = gh_empty;
            if (b + s > 0) {
                double x = (b - s) / (b + s);
                code = 0;
                for (double e : gh_edges) code += e <= x;  // searchsorted right: a value on an edge goes up
            }
            // a bin the day has not reached keeps yesterday's value in PM's dump (cut dumps: PM == seed there on every stock)
            const double v = (k > last_k && static_cast<std::size_t>(k) < tab.size()) ? tab[static_cast<std::size_t>(k)] : static_cast<double>(code);
            put(o, std::string(name) + ".c." + std::to_string(k), v);
        }
    }
};

struct zzgh : zzgh_t<948> {
    static constexpr const char* stem = "zzgh";
    void dump(std::string& o, const tape& t) {
        put(o, "zzgh.nb", nbv);
        put(o, "zzgh.nb|sess", imb(t.buy, t.sell));
        put(o, "zzgh.nb|slots", nb_slots());
        put(o, "zzgh.nb|vol", imb(t.nb_vol[0], t.nb_vol[1]));
        put(o, "zzgh.nb|cnt", imb(t.nb_cnt[0], t.nb_cnt[1]));
        put(o, "zzgh.nb|snappx", imb(t.nb_snappx[0], t.nb_snappx[1]));
        put(o, "zzgh.nb|ord", imb(t.nb_ord[0], t.nb_ord[1]));
        put(o, "zzgh.nb|ordvol", imb(t.nb_ordvol[0], t.nb_ordvol[1]));
        codes(o, "zzgh");
        if (std::getenv("ZZGH_PROBE"))
            for (int k = 0; k < 948; ++k) {
                put(o, "zzghb.c." + std::to_string(k), buy[k]);
                put(o, "zzghs.c." + std::to_string(k), sell[k]);
            }
    }
};

struct zzgh2 : zzgh_t<1422> {
    static constexpr const char* stem = "zzgh2";
    void dump(std::string& o, const tape&) {
        put(o, "zzgh2.nb", nbv);
        put(o, "zzgh2.nb|slots", nb_slots());
        codes(o, "zzgh2");
    }
};

}  // namespace eng
