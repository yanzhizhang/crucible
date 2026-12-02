// ZZBS (docs/specs/ZZBS.md; slot 7 tail + input side exact, a461a4d): price vs the least- / most-traded cell of the window.
// Samplers (blen, last value per bin): B1 = snapshot last price, B2 = trade notional (price * qty). P = last price if > 0,
// else (two-sided, bid < ask) the snapshot's rec+0x58 / one side's best / a crossed book's mid; stored if 0 < P < 1e20.
// Slot 7, recomputed once per new B1 bin (else cached): grid of qbt cells over the window's price min..max (ZZJX's
// 0x134470), V[c] = sum of the notionals in cell c, i_min = argmin of V over nonzero cells, i_max = argmax over all (strict,
// first wins), D[c] = mean price of cell c; a = log(P / D[i_min]), b = log(P / D[i_max]); no nonzero cell / D == 0 -> 0.
// GUESSED (ZZJX analogy, unread): the window = all bins 0..k with a finite 0 < price < 1e20 (a missing notional reads 0);
// the slot 7 validity check = bins k and k - 1 valid. cfg <term>.blen, <term>.qbt.
#pragma once

#include <algorithm>
#include <cmath>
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
        for (auto& x : terms) x.b2.push(t, amt);
        (void)tp;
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
        for (auto& x : terms) x.b1.push(t, v > 0 ? v : 0.0);
    }
    void compute(term& x) const {
        const long k = x.b1.last;
        x.a = x.b = 0;
        if (k < 1 || !ok(x.b1.v[static_cast<std::size_t>(k)]) || !ok(x.b1.v[static_cast<std::size_t>(k - 1)])) return;
        std::vector<double> X, Y;
        for (long i = 0; i <= k; ++i) {
            const double xi = x.b1.v[static_cast<std::size_t>(i)];
            if (!ok(xi)) continue;
            const double yi = static_cast<std::size_t>(i) < x.b2.v.size() ? x.b2.v[static_cast<std::size_t>(i)] : 0.0;
            X.push_back(xi);
            Y.push_back(std::isnan(yi) ? 0.0 : yi);
        }
        if (X.empty()) return;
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
        if (imin < 0) return;
        const double dmin = C[imin] ? S[imin] / C[imin] : 0.0, dmax = C[imax] ? S[imax] / C[imax] : 0.0;
        if (dmin == 0) return;
        x.a = std::log(p / dmin);
        x.b = dmax == 0 ? 0.0 : std::log(p / dmax);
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
            if (!(t > 0)) {
                *o++ = 0.0;
                *o++ = 0.0;
                continue;
            }
            if (x.b1.last > x.kc) {
                x.kc = x.b1.last;
                compute(x);
            }
            *o++ = x.a;
            *o++ = x.b;
        }
        return o;
    }
};

}  // namespace eng
