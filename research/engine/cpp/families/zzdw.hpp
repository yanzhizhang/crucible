// ZZDW (docs/specs/ZZDW.md, complete): at the first snapshot of each blen-second bin, push (total resting bid order count -
// yesterday's ZZHL 'n' at the current minute) into an EMA (hl); output = cbrt(EMA mean), 0 with no weight.
// Guessed: the new-bin trigger fires once per bin (index >= next, next = index + 1); ZZHL read at the latest exchange second.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzdw : family {
    bool on = false;
    double w = 0;
    long next = 0;
    pm_ema e;
    const day_table* thl = nullptr;
    int f_n = -1;
    double last_v = 0;  // the latest bin's total resting bid order count (CRUCIBLE_ZZDW_DUMP)
    zzdw() {
        const double hl = rc("zzdw.hl"), bl = rc("zzdw.blen");
        on = !std::isnan(hl) && bl > 0;
        e.half = hl;
        w = bl;
        if ((thl = find_table("ZZHL"))) f_n = thl->field("n");
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!on || !outs::in_window(lsod) || !(t > 0)) return;
        const long k = static_cast<long>(std::floor(t / w));
        if (k < next) return;
        next = k + 1;
        double v = 0;  // total resting bid order count (the level counts summed over the whole bid side)
        tp.book.levels(hob::bid, -1, [&](double, double, int cnt, const hob::level&) { v += cnt; });
        last_v = v;
        const double f = thl ? thl->at(tp.sid, f_n, tab_seek("zzdw", tp.ev_lsod, tp.book.now_s)) : qnan;
        e.update(t, v - f);
    }
    static std::vector<std::string> out_names() {
        if (std::isnan(rc("zzdw.hl"))) return {};
        return {"zzdw"};
    }
    double* outputs(double* o) const {
        if (!on) return o;
        // CRUCIBLE_ZZDW_DUMP=1: the raw total resting bid order count at the latest bin (ZZHL n candidate)
        static const bool dump = [] { const char* e = std::getenv("CRUCIBLE_ZZDW_DUMP"); return e && *e == '1'; }();
        if (dump) {
            *o++ = last_v;
            return o;
        }
        *o++ = e.w != 0 ? std::cbrt(e.s / e.w) : 0.0;
        return o;
    }
};

}  // namespace eng
