// ZZXU (docs/specs/ZZXU.md, complete): a SuperTrend on the day's (H + L) / 2 with an EMA-of-range width, band updated at most
// once per 60 s of trading clock; outputs zzxu.a = ssqrt(EMA range / EMA price), zzxu.b = active band / EMA price.
// Config: zzxu.hl (default 300), zzxu.tm (default 3). Seeded from yesterday's slot-12 save (seed keys zzxu.*, seed.bin).
// Separate from families/zzxu.hpp (the older candidate search), whose state keys stay as they were.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

// Yesterday's carried values (run_cpp --prev -> seed.bin): one global key list, a vector per stock.
inline std::vector<std::string>& seed_keys() {
    static std::vector<std::string> k;
    return k;
}
inline double seed_of(const std::vector<double>* row, const char* key) {
    if (!row) return qnan;
    const auto& ks = seed_keys();
    for (std::size_t i = 0; i < ks.size(); ++i)
        if (ks[i] == key) return (*row)[i];
    return qnan;
}

struct zzxu_pm : family {
    pm_ema ep, er;  // Ema@0x130 (price), Ema@0x160 (range)
    double hh = 0, ll = 0, last = 0, lo_b = 0, up_b = 0, dir = 0, gate_t = 0, tm = 3.0;
    zzxu_pm() {
        const double hl = rc("zzxu.hl"), t = rc("zzxu.tm");
        ep.half = er.half = std::isnan(hl) ? 300.0 : hl;
        if (!std::isnan(t)) tm = t;
    }
    // slot-12 carry: EMA sums / weights / times, H, L, the bands, last, dir ([0x128] is not carried)
    void seed(const std::vector<double>* row) {
        auto ema = [&](pm_ema& e, const char* s, const char* w, const char* t) {
            const double vs = seed_of(row, s), vw = seed_of(row, w), vt = seed_of(row, t);
            if (std::isnan(vs) || std::isnan(vw) || std::isnan(vt)) return;
            e.s = vs;
            e.w = vw;
            e.t = vt;
            e.has_t = true;
        };
        ema(ep, "zzxu.p.sum", "zzxu.p.wgt", "zzxu.p.t");
        ema(er, "zzxu.a.sum", "zzxu.a.wgt", "zzxu.a.t");
        auto v = [&](double& x, const char* k) {
            const double y = seed_of(row, k);
            if (!std::isnan(y)) x = y;
        };
        v(hh, "zzxu.high");
        v(ll, "zzxu.low");
        v(lo_b, "zzxu.lower");
        v(up_b, "zzxu.upper");
        v(last, "zzxu.last");
        v(dir, "zzxu.dir");
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!(lsod >= 34199.99999) || !(t >= 0)) return;
        const double p = tp.snap_px;
        if (!(p > 0)) return;
        ep.update(t, p);
        const double h = tp.hi_f, l = tp.lo_f;
        if (h > 0 && (hh == 0 || h > hh)) hh = h;
        if (l > 0 && (ll == 0 || l < ll)) ll = l;
        last = p;
        er.update(t, hh - ll);
        if (t - gate_t < 60.0) return;
        gate_t = t;
        const double m = 0.5 * (hh + ll), x = tm * (er.w != 0 ? er.s / er.w : 0.0), lo = m - x, hi = m + x;
        if (p > up_b) {
            dir = 1.0;
            lo_b = std::max(lo_b, lo);
            up_b = hi;
        } else if (p < lo_b) {
            dir = -1.0;
            lo_b = lo;
            up_b = std::min(up_b, hi);
        } else if (dir > 0) {
            lo_b = std::max(lo_b, lo);
        } else if (dir < 0) {
            up_b = std::min(up_b, hi);
        }
    }
    static std::vector<std::string> out_names() { return {"zzxu.a", "zzxu.b"}; }
    double* outputs(double* o, double t) const {
        if (!(t > 0)) {
            *o++ = 0.0;
            *o++ = 0.0;
            return o;
        }
        const double r = er.w != 0 ? er.s / er.w : 0.0, p = ep.w != 0 ? ep.s / ep.w : 0.0;
        const double x = r / p;
        *o++ = x == 0 ? 0.0 : std::copysign(std::sqrt(std::fabs(x)), x);
        *o++ = (dir > 0 ? lo_b : up_b) / p;
        return o;
    }
};

}  // namespace eng
