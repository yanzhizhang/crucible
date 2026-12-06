// ZZVX outputs (docs/specs/ZZVX.md, slots 5 0x121700 / 7 0x121cc0). Per snapshot in the session window (trading clock t > 0):
//   H / L = running extremes of the snapshot's day high / low, carried across days (seed zzvx.high / low; 0 = unset).
//   Chain O on r = H - L (skipped when r <= 0): trEmaO <- r; trDEmaO <- mean(trEmaO); rEmaO <- mean(trEmaO) / mean(trDEmaO).
//   Chain D on d = h - l of the snapshot itself (only when h > 0 and l > 0): trEmaD, trDEmaD, rEmaD the same way.
//   Each input is the mean right after the previous Ema's update; all six updates at t. Outputs: zzvx = mean(rEmaO),
//   zzvx.a = mean(rEmaD); 0 before the open. loadCp: the six Emas from zzvx.<name>.sum / wgt / t.
// The Ema half-life is cfg zzvx.hl when the private file has it, else 30 s (the span that matches PM's day-end file).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzvx_pm : family {
    pm_ema o[3], d[3];  // trEma, trDEma, rEma of each chain
    double H = 0, L = 0;
    static constexpr const char* nm[3] = {"trEma", "trDEma", "rEma"};
    static double mean(const pm_ema& e) { return e.w != 0 ? e.s / e.w : 0.0; }
    zzvx_pm() {
        const double h = rc("zzvx.hl");
        for (int i = 0; i < 3; ++i) o[i].half = d[i].half = std::isnan(h) ? 30.0 : h;
    }
    void seed(const std::vector<double>* row, bool carry_day) {
        auto ld = [&](pm_ema& e, const std::string& k) {
            const double s = seed_of(row, k + ".sum"), w = seed_of(row, k + ".wgt"), t = seed_of(row, k + ".t");
            if (std::isnan(s) || std::isnan(w) || std::isnan(t)) return;
            e.s = s;
            e.w = w;
            carry_time(e, t);
            e.has_t = true;
        };
        for (int i = 0; i < 3; ++i) {
            ld(o[i], std::string("zzvx.") + nm[i] + "O");
            ld(d[i], std::string("zzvx.") + nm[i] + "D");
        }
        if (!carry_day) return;
        const double h = seed_of(row, "zzvx.high"), l = seed_of(row, "zzvx.low");
        if (h > 0) H = h;
        if (l > 0) L = l;
    }
    static void chain(pm_ema* c, double t, double x) {
        c[0].update(t, x);
        c[1].update(t, mean(c[0]));
        c[2].update(t, mean(c[0]) / mean(c[1]));
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!outs::in_window(lsod) || !(t > 0)) return;
        const double h = tp.raw_hi, l = tp.raw_lo;
        if (H == 0) H = h;
        else if (h > 0 && h > H) H = h;
        if (L == 0) L = l;
        else if (l > 0 && L > l) L = l;
        const double r = H - L;
        if (r > 0) chain(o, t, r);
        if (h > 0 && l > 0) chain(d, t, h - l);
    }
    void dump(std::string& out, const tape&) const {
        for (int i = 0; i < 3; ++i) {
            put_ema(out, std::string("zzvx.") + nm[i] + "O", o[i]);
            put_ema(out, std::string("zzvx.") + nm[i] + "D", d[i]);
        }
        put(out, "zzvx.high", H);
        put(out, "zzvx.low", L);
    }
    static std::vector<std::string> out_names() { return {"zzvx", "zzvx.a"}; }
    double* outputs(double* out, double t) const {
        const bool on = t > 0;
        // The model column zzvx.a is the chain on the CARRIED running range (O): PM's value is exactly 1 on most rows, also in
        // the first minute -- a range that does not move (yesterday's extremes) gives ratio 1, while the chain on today's own
        // range starts far from 1 (the engine had .51 there). So the two outputs trade places against the spec's order.
        *out++ = on ? mean(d[2]) : 0.0;
        *out++ = on ? mean(o[2]) : 0.0;
        return out;
    }
};

}  // namespace eng
