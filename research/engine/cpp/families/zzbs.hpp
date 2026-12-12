// ZZBS (docs/specs/ZZBS.md; slot 7 tail, input side and a / b read; c = ZZJX's helpers): price vs the least- / most-traded
// cell. Last-value samplers per blen bin: B1 = snapshot last price, B2 = trade notional; P = last price, else (normal book)
// the mid / (crossed) rec+0x58 / (one side) its best, kept when 0 < P < 1e20. Slot 7: k = floor(clk / w) on B2, valid ->
// on a new bin recompute and output (0 on the other rows): m = min(k, last1, last2), window [s, m - 1) from the first in-range B1
// bin s (s < m - 2), copied unfiltered; qbt cells over the price range, V = summed notional, D = mean price; a = log(P /
// D[argmin nonzero V]), b = log(P / D[argmax V]). cfg <term>.blen / .qbt. Open: rec+0x58's field.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>

#include "zzzl.hpp"

namespace eng {

struct zzbs : family {
    struct term {
        std::string name;
        int qbt = 0;
        zzzl_bins b1, b2;
        long kc = -1;
        double a = 0, b = 0;
    };
    mutable std::vector<term> terms;
    double p = 0;  // [0x1f8]
    std::int32_t sid_ = 0;  // for the trace rows (outputs has no tape)
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzbs", "zzbs2"}) {
            const std::string n(nm);
            const double bl = rc((n + ".blen").c_str()), q = rc((n + ".qbt").c_str());
            if (!std::isnan(bl) && bl > 0 && !std::isnan(q) && q > 0) o.push_back(n);
        }
        return o;
    }
    zzbs() {
        for (const auto& n : names()) {
            term t;
            t.name = n;
            t.qbt = static_cast<int>(rc((n + ".qbt").c_str()));
            t.b1.init(rc((n + ".blen").c_str()));
            t.b2.init(rc((n + ".blen").c_str()));
            terms.push_back(std::move(t));
        }
    }
    static bool ok(double v) { return std::isfinite(v) && v > 0 && v < 1e20; }
    void on_trade(const tape& tp, double t, double, double amt, double) {
        if (terms.empty() || !(t > 0)) return;
        sid_ = tp.sid;
        for (auto& x : terms) {
            x.b2.push(t, amt);
            ptrace_().row(x.name.c_str(), "trd", tp.sid, {t, tp.ev_lsod, amt, static_cast<double>(x.b2.last)});  // trace: t local notional B2-last-bin
        }
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (terms.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        const double v = tp.snap_px;  // rec+0x60 (the tape keeps <= 0 as NaN)
        double P;
        if (v > 0) P = v;
        else {
            const bool hb = tp.bid >= 1e-10, ha = tp.ask >= 1e-10;
            if (hb && ha) P = tp.ask >= tp.bid ? 0.5 * (tp.bid + tp.ask) : tp.pc;  // normal -> mid, crossed -> rec+0x58 (LEVELS.md)
            else P = hb ? tp.bid : (ha ? tp.ask : std::nan(""));
        }
        if (ok(P)) p = P;
        sid_ = tp.sid;
        for (auto& x : terms) {
            x.b1.push(t, v > 0 ? v : 0.0);
            // trace: t local last(rec+0x60) pre-close(rec+0x58 reading) bid ask P-stored B1-last-bin
            ptrace_().row(x.name.c_str(), "snap", tp.sid, {t, lsod, v, tp.pc, tp.bid, tp.ask, p, static_cast<double>(x.b1.last)});
        }
    }
    // slot 7 recompute (ZZBS.md a / b read): m = min(k, last1, last2); s = the first B1 bin (from 0) with a finite 0 < x <
    // 1e20, s < m - 2 required; X = B1[s, m - 1), Y = B2[s, m - 1) copied as they are; ZZJX's grid / sums / means
    void compute(term& x, long k) const {
        x.a = x.b = 0;
        if (x.b1.last < 0 || x.b2.last < 0) return;
        // m = k: the window is [s, k - 1) whatever the samplers' last bins are (probe, 000001 1204: both window extracts end at
        // k - 1 on 4,737 of 4,737 recomputes of zzbs2 and 471 of 471 of zzbs). Taking min(k, last1, last2) cut it one bin short
        // whenever no trade had landed in the current bin yet. A bin the trade sampler has not reached reads as its gap fill
        // would leave it, the last pushed value. Graded 2026-12-09: zzbs2.b .9645 -> .9999, zzbs.b .9942 -> 1.0000 (1204), the
        // same on 1208 / 1207, nothing down.
        const long m = k;
        if (m <= 0) return;
        long s0 = -1;
        for (long i = 0; i < static_cast<long>(x.b1.v.size()); ++i)
            if (ok(x.b1.v[static_cast<std::size_t>(i)])) {
                s0 = i;
                break;
            }
        if (s0 < 0 || !(s0 < m - 2)) return;
        std::vector<double> X, Y;
        // probe CRUCIBLE_ZZBS_Y=zero: a trade-notional bin with no value (NaN) counts as 0, so it cannot poison a cell's V sum
        // (601186 1209: V[imax] = NaN from the bins before the first trade)
        static const bool y_zero = [] { const char* e = std::getenv("CRUCIBLE_ZZBS_Y"); return e && std::string(e) == "zero"; }();
        for (long i = s0; i < m - 1; ++i) {
            X.push_back(i <= x.b1.last ? x.b1.v[static_cast<std::size_t>(i)] : x.b1.lastx);
            const double y = i <= x.b2.last ? x.b2.v[static_cast<std::size_t>(i)] : x.b2.lastx;
            Y.push_back(y_zero && std::isnan(y) ? 0.0 : y);
        }
        double lo = X[0], hi = X[0];
        for (double xi : X) {
            if (xi < lo) lo = xi;
            if (xi > hi) hi = xi;
        }
        const int nb = x.qbt;
        std::vector<double> V(nb, 0.0), S(nb, 0.0), C(nb, 0.0);
        for (std::size_t i = 0; i < X.size(); ++i) {
            int c = 1;
            if (hi != lo) c = std::min(static_cast<int>(std::floor((X[i] - lo) / (hi - lo) * nb)) + 1, nb);
            V[c - 1] += Y[i];
            S[c - 1] += X[i];
            C[c - 1] += 1;
        }
        int imin = -1, imax = 0;
        double vmin = INFINITY, vmax = V[0];
        for (int c = 0; c < nb; ++c) {
            if (V[c] != 0 && V[c] < vmin) {
                vmin = V[c];
                imin = c;
            }
            if (V[c] > vmax) {
                vmax = V[c];
                imax = c;
            }
        }
        const double dmin = imin >= 0 && C[imin] ? S[imin] / C[imin] : 0.0, dmax = C[imax] ? S[imax] / C[imax] : 0.0;
        if (imin >= 0 && dmin != 0) {
            x.a = std::log(p / dmin);
            x.b = dmax == 0 ? 0.0 : std::log(p / dmax);
        }
        // probe CRUCIBLE_ZZBS_B=free: b = log(P / D[argmax V]) even when no cell has notional yet (601186 1209 09:30:13: flat
        // window 5.76, V all 0, P 5.77; PM's zzbs2.b = log(5.77 / 5.76) where ours stayed 0 until a trade landed)
        static const bool b_free = [] { const char* e = std::getenv("CRUCIBLE_ZZBS_B"); return e && std::string(e) == "free"; }();
        if (b_free && imin < 0 && dmax != 0) x.b = std::log(p / dmax);
        // trace: k m s window-length lo hi i_min i_max V[i_min] V[i_max] D[i_min] D[i_max] P a b
        ptrace_().row(x.name.c_str(), "out", sid_, {static_cast<double>(k), static_cast<double>(m), static_cast<double>(s0), static_cast<double>(X.size()), lo, hi,
                                                  static_cast<double>(imin), static_cast<double>(imax), imin >= 0 ? V[imin] : 0.0, V[imax], dmin, dmax, p, x.a, x.b});
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& n : names()) {
            o.push_back(n + ".a");
            o.push_back(n + ".b");
        }
        return o;
    }
    double* outputs(double* o, double t) const {
        for (auto& x : terms) {
            const long k = static_cast<long>(std::floor(t / x.b2.w));  // 0x133790 on B2: valid when 0 <= k < n
            // The pair is output on the first row of a new bin only, 0 on every other row (1204: PM's zzbs.b is non-zero on
            // exactly one row per 30 s per stock, the first at or after each bin boundary, and 0 between; smallest non-zero
            // |value| 1e-16, so no threshold).
            const bool fresh = k >= 0 && k < static_cast<long>(x.b2.v.size()) && k > x.kc;
            if (fresh) {
                x.kc = k;
                compute(x, k);
            }
            *o++ = fresh ? x.a : 0.0;
            *o++ = fresh ? x.b : 0.0;
        }
        return o;
    }
};

}  // namespace eng
