// ZZJA (docs/specs/ZZJA.md; solved 2026-12-04 on the 1203 capture, research/engine/zzja_solve.py / zzja_match.py):
//   slot 5 (stock snapshot, session window): C [0x128] = rec+0x30 = the snapshot's day-cumulative AMOUNT.
//   slot 7: t <= 0 -> 0; k = floor(t / 60) + 15 (t = the lunch-free trading clock; k indexes minutes from 09:15), k <= 256;
//     h = H[k]; h == 0 / NaN -> output skipped (held); else out = ssqrt(C / h * S).
//   H = mean over p1..pN of 1min_src dollarVolumeTotal (sod.py table ZZJAH field h<N>), S [0x130] = mean over the same days
//   of CEDxr4d/daily EOD 'tot' (sod key zzja.s<N>), N = cfg zzja.prevDays (private; read here, never printed).
//   Fit on 1203: H at median max-dev 6.6e-8, S ratio 1 within 6.3e-9 (both float32-capture precision).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzja : family {
    bool on = false;
    const day_table* tm = nullptr;
    int fh = -1, ks = -1;
    double c = 0;
    mutable double held = 0;
    zzja() {
        const double n = rc("zzja.prevDays");
        if (std::isnan(n) || n < 1) return;
        const std::string d = std::to_string(static_cast<int>(n));
        tm = find_table("ZZJAH");
        if (tm) fh = tm->field("h" + d);
        ks = sod_index("zzja.s" + d);
        on = tm && fh >= 0 && ks >= 0;
    }
    void on_snap(const tape& tp, double, double, double lsod, double amount) {
        if (!on || !outs::in_window(lsod)) return;
        const double a = tp.lv_cum_a();
        c = std::isnan(a) ? amount : a;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzja.prevDays")) && find_table("ZZJAH")) o.emplace_back("zzja");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
            *o++ = held = 0.0;
            return o;
        }
        const long k = static_cast<long>(std::floor(t / 60.0)) + 15;
        if (k > 256) {
            *o++ = held;
            return o;
        }
        const double h = tm->at_row(tp.sid, fh, k);
        if (h == 0 || std::isnan(h)) {
            *o++ = held;
            return o;
        }
        const double x = c / h * tp.sod_at(ks);
        held = x < 0 ? -std::sqrt(-x) : std::sqrt(x);
        *o++ = held;
        return o;
    }
};

}  // namespace eng
