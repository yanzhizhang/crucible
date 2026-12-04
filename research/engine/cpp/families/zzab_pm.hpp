// ZZAB terms zzab / zzab2 (docs/specs/ZZAB.md; vtable 0x1b1530, slots 5 0xc3400 / 7 0xc3610 / 12 0xc3720, read on screen
// 2026-12-04):
//   slot 5 (stock snapshot, session window, trading clock e > 0 unless byte [0x170]): px = the snapshot's LAST price
//     (rec+0x60; 1203 capture back-solve zzab_solve.py: PM's implied Ema r = last / (1 + out) is smooth, with mid it is not,
//     and a stock whose last never moved reads 2.2e-16); NaN / 0 -> skip. Probe CRUCIBLE_ZZAB_PX=mid keeps decoded::px_of. Ema@0xf8.push(e, px) (weight [0x108], sum [0x110]);
//     sampler@0x130.push(e, px) (0x133d50: width DWORD [0x130] = blen, count DWORD [0x134], vector [0x158]).
//   slot 7: e <= 0 -> 0; r = sum / weight (0 when weight == 0); r <= 0 (or NaN) -> 0; else B[k] / r - 1 (17aa40 = 1.0),
//     k = floor(e / blen), B[k] = NaN (17aa20) outside [0, count).
//   loadCp (zzab2 only: key zzab2.loadCp): the Ema restored from yesterday's .jz zzab2.r.sum / wgt / t.
// Assumed (unread): count = ceil(14400 / blen) as zzzl_bins; byte [0x170] off.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "decoded.hpp"
#include "outs.hpp"
#include "zzzl.hpp"

namespace eng {

struct zzab_pm : family {
    struct term {
        std::string name;
        pm_ema e;
        zzzl_bins b;
        bool load = false;
    };
    std::vector<term> terms;
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzab", "zzab2"})
            if (!std::isnan(rc((std::string(nm) + ".hl").c_str())) && !std::isnan(rc((std::string(nm) + ".blen").c_str())))
                o.emplace_back(nm);
        return o;
    }
    zzab_pm() {
        for (const auto& n : names()) {
            term t;
            t.name = n;
            t.e.half = rc((n + ".hl").c_str());
            t.b.init(rc((n + ".blen").c_str()));
            const double lc = rc((n + ".loadCp").c_str());
            t.load = !std::isnan(lc) && lc != 0;
            terms.push_back(std::move(t));
        }
    }
    void seed(const std::vector<double>* row) {
        for (auto& t : terms) {
            if (!t.load) continue;
            const double s = seed_of(row, t.name + ".r.sum"), w = seed_of(row, t.name + ".r.wgt"), tt = seed_of(row, t.name + ".r.t");
            if (std::isnan(s) || std::isnan(w) || std::isnan(tt)) continue;
            t.e.s = s;
            t.e.w = w;
            carry_time(t.e, tt);
            t.e.has_t = true;
        }
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (terms.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        static const bool mid = [] { const char* e = std::getenv("CRUCIBLE_ZZAB_PX"); return e && std::string(e) == "mid"; }();
        const double px = mid ? decoded::px_of(tp) : tp.snap_px;
        if (!(px > 0)) return;
        for (auto& tm : terms) {
            tm.e.update(t, px);
            tm.b.push(t, px);
        }
    }
    static std::vector<std::string> out_names() { return names(); }
    double* outputs(double* o, double t) const {
        for (const auto& tm : terms) {
            if (!(t > 0)) {
                *o++ = 0.0;
                continue;
            }
            const double r = tm.e.w == 0 ? 0.0 : tm.e.s / tm.e.w;
            if (!(r > 0)) {
                *o++ = 0.0;
                continue;
            }
            const long k = static_cast<long>(std::floor(t / tm.b.w));
            const double v = (k >= 0 && k < static_cast<long>(tm.b.v.size())) ? tm.b.v[static_cast<std::size_t>(k)] : std::nan("");
            *o++ = v / r - 1.0;
        }
        return o;
    }
};

}  // namespace eng
