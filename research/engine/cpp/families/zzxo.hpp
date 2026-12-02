// zzxo: last trade price (pinned); a 30-slot 10 s snapshot-price grid ending at 14:57:00 local (guess).
#pragma once

#include "base.hpp"

namespace eng {

// N slots: slot k = the last snapshot price received at or before 14:57:00 - (N - 1 - k) x 10 s, local time.
template <int N>
struct price_grid : family {
    double g[N];
    price_grid() { for (double& x : g) x = qnan; }
    void on_snap(const tape& t, double, double, double lsod, double) {
        if (std::isnan(t.snap_px)) return;
        for (int k = 0; k < N; ++k)
            if (lsod <= 53820 - (N - 1 - k) * 10) g[k] = t.snap_px;
    }
    void dump_grid(std::string& o, const char* prefix) {
        for (int k = 0; k < N; ++k) put(o, prefix + std::to_string(k), g[k]);
    }
};

struct zzxo : price_grid<30> {
    static constexpr const char* stem = "zzxo";
    static constexpr status st = status::pinned;
    // ZZXO slot 7 (docs/specs/ZZXO.md, complete): -(sum i x_i) / (sum x_i), i = 1..n, over the last n bins of a w-second
    // binned snapshot price (each bin = the last price pushed, skipped bins forward-filled, zero-initialised); a window
    // reaching before today's first bin is completed with yesterday's tail (seed zzxo.r.*). Guessed: w = 10 s and
    // n = cfg zzxo.blen (default 30), the grid the .jz state matches; the sentinel flag [0x108] from cfg zzxo.dump.
    double w = 10.0;
    int n = 30;
    bool sentinel = false;
    std::vector<double> bins = std::vector<double>(1440, 0.0), tail;
    long k = -1;
    zzxo() {
        const double b = rc("zzxo.blen"), d = rc("zzxo.dump");
        if (b > 0) n = static_cast<int>(b);
        sentinel = d == 1.0;
        bins.assign(static_cast<std::size_t>(std::ceil(14400.0 / w)), 0.0);
    }
    void seed(const std::vector<double>* row) {
        tail.clear();
        for (int i = 0;; ++i) {
            const double v = seed_of(row, "zzxo.r." + std::to_string(i));
            if (std::isnan(v)) break;
            tail.push_back(v);
        }
    }
    void on_snap(const tape& tp, double t, double s, double lsod, double amount) {
        price_grid<30>::on_snap(tp, t, s, lsod, amount);
        const double p = tp.snap_px;
        if (!(p > 0)) return;
        const long b = static_cast<long>(std::floor(t / w));
        if (b < 0 || b >= static_cast<long>(bins.size())) return;
        if (k >= 0)
            for (long j = k + 1; j < b; ++j) bins[static_cast<std::size_t>(j)] = bins[static_cast<std::size_t>(k)];
        bins[static_cast<std::size_t>(b)] = p;
        if (b > k) k = b;
    }
    void out(double*& o, double t) const {
        if (!(t > 0)) {
            *o++ = 0.0;
            return;
        }
        std::vector<double> win;
        if (k + 1 < n) {
            if (sentinel) {
                *o++ = -static_cast<double>(n / 2);
                return;
            }
            const long need = n - (k + 1);  // from yesterday's tail, then today's bins 0..k
            for (long j = std::max(0L, static_cast<long>(tail.size()) - need); j < static_cast<long>(tail.size()); ++j)
                win.push_back(tail[static_cast<std::size_t>(j)]);
            for (long j = 0; j <= k; ++j) win.push_back(bins[static_cast<std::size_t>(j)]);
        } else {
            for (long j = k + 1 - n; j <= k; ++j) win.push_back(bins[static_cast<std::size_t>(j)]);
        }
        double s0 = 0, s1 = 0;
        for (std::size_t i = 0; i < win.size(); ++i) {
            s0 += win[i];
            s1 += static_cast<double>(i + 1) * win[i];
        }
        *o++ = s0 == 0 ? -0.0 : -(s1 / s0);
    }
    void dump(std::string& o, const tape& t) {
        put(o, "zzxo.last", t.last);
        dump_grid(o, "zzxo.r.");
    }
};

}  // namespace eng
