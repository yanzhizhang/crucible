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

struct zzxu_pm : family {
    pm_ema ep, er;  // Ema@0x130 (price), Ema@0x160 (range)
    double hh = 0, ll = 0, last = 0, lo_b = 0, up_b = 0, dir = 0, gate_t = 0, tm = 3.0;
    zzxu_pm() {
        const double hl = rc("zzxu.hl"), t = rc("zzxu.tm");
        ep.half = er.half = std::isnan(hl) ? 300.0 : hl;
        if (!std::isnan(t)) tm = t;
    }
    // slot-12 carry: EMA sums / weights / times, H, L, the bands, last, dir ([0x128] is not carried)
    // day_keys false (CRUCIBLE_DAY_RESET=1): H / L start fresh, as in PM's evening job (its intrading .jz = today only)
    void seed(const std::vector<double>* row, bool day_keys = true) {
        auto ema = [&](pm_ema& e, const char* s, const char* w, const char* t) {
            const double vs = seed_of(row, s), vw = seed_of(row, w), vt = seed_of(row, t);
            if (std::isnan(vs) || std::isnan(vw) || std::isnan(vt)) return;
            e.s = vs;
            e.w = vw;
            carry_time(e, vt);
            e.has_t = true;
        };
        ema(ep, "zzxu.p.sum", "zzxu.p.wgt", "zzxu.p.t");
        ema(er, "zzxu.a.sum", "zzxu.a.wgt", "zzxu.a.t");
        auto v = [&](double& x, const char* k) {
            const double y = seed_of(row, k);
            if (!std::isnan(y)) x = y;
        };
        if (day_keys) {
            v(hh, "zzxu.high");
            v(ll, "zzxu.low");
        }
        v(lo_b, "zzxu.lower");
        v(up_b, "zzxu.upper");
        v(last, "zzxu.last");
        v(dir, "zzxu.dir");
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        snap_mh(tp, t, lsod);
        // session windows only: PM makes ~4 pushes between 11:29:57 and 13:00:03 (lunch cuts), the engine made ~174 more
        if (!outs::in_window(lsod) || !(t >= 0)) return;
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
        // dir flips on a break of the active band; then the dir-side band ratchets and the off-side band is rewritten from the
        // basic band (09:35 cut, 300 stocks: PM's upper is reset on .96 of the dir +1 stocks, its lower on every dir -1 stock)
        if (p > up_b) dir = 1.0;
        else if (p < lo_b) dir = -1.0;
        if (dir > 0) {
            lo_b = std::max(lo_b, lo);
            up_b = hi;
        } else if (dir < 0) {
            lo_b = lo;
            up_b = std::min(up_b, hi);
        }
    }
    static std::vector<std::string> out_names() { return {"zzxu.a", "zzxu.b"}; }
    // day-end state under PM's key names (the seed's): the two Emas, the band, and ZZMH's carried Ema when it is on
    void dump(std::string& o, const tape&) const {
        put_ema(o, "zzxu.p", ep);
        put_ema(o, "zzxu.a", er);
        put(o, "zzxu.high", hh);
        put(o, "zzxu.low", ll);
        put(o, "zzxu.last", last);
        put(o, "zzxu.lower", lo_b);
        put(o, "zzxu.upper", up_b);
        put(o, "zzxu.dir", dir);
        if (mh_on) put_ema(o, "zzmh.r", mh);
    }
    // ZZMH (docs/specs/ZZMH.md, loadCp keys r.sum / r.wgt / r.t / hm): zzmh.r is PM's Ema carried from yesterday's .jz
    // (time = max(t, now), so the carry is not decayed at the open: PM has a value on the first snapshot). hm itself is
    // today's high from 09:30 (the engine's fresh hm matched PM's day-end .jz, R193), so only the average is seeded.
    pm_ema mh;
    bool mh_on = false;
    double mh_k = 2.0, mh_m = qnan;
    void seed_mh(const std::vector<double>* row) {
        const double hl = rc("zzmh.hl"), k = rc("zzmh.s");
        mh.half = std::isnan(hl) ? 10.0 : hl;
        if (!std::isnan(k)) mh_k = k;
        mh_m = rc("zzmh.m");
        mh_on = !std::isnan(mh_m);
        const double vs = seed_of(row, "zzmh.r.sum"), vw = seed_of(row, "zzmh.r.wgt"), vt = seed_of(row, "zzmh.r.t");
        if (!std::isnan(vs) && !std::isnan(vw) && !std::isnan(vt)) {
            mh.s = vs;
            mh.w = vw;
            carry_time(mh, vt);
            mh.has_t = true;
        }
    }
    void snap_mh(const tape& tp, double t, double lsod) {  // session snapshots only: PM makes no push before 09:30 (cut dumps: 1 push by 09:30:03)
        if (!mh_on || !outs::in_window(lsod) || !(t > 0)) return;
        const double d = mh_k * (tp.hm - tp.snap_px) / tp.hm;
        mh.update(t, d * d);
    }
    double mh_out(double t) const {  // slot 7: y = mean / m, sign(y) sqrt|y|, 0 before the open or with no weight
        if (!mh_on || !(t > 0) || mh.w == 0) return 0.0;
        const double y = (mh.s / mh.w) / mh_m;
        return y == 0 ? 0.0 : std::copysign(std::sqrt(std::fabs(y)), y);
    }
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
