// ZZEG output (docs/specs/ZZEG.md; vtable 0x1b1f10, slots 5 0xdbe20 / 7 0xdc150 read on screen 2026-12-04):
//   slot 5 (stock snapshot, session window, trading clock e > 0 unless byte [0x179]): H [0x128] / L [0x130] extended by
//     rec+0x78 / rec+0x80 (the channel, already exact in the engine: chan_high / chan_low); span [0x138] = (H + L) * 0.5
//     (176480 = 0.5); Ema@0x148.push(e, span) (weight [0x158], sum [0x160], t [0x168]).
//   slot 7: e <= 0 -> 0; weight == 0 or mean == 0 -> the output is not written (holds its previous value; probe
//     CRUCIBLE_ZZEG_W0=mid -> the span instead, the 11-30 relay's reading); else span / mean.
//   loadCp (zzeg.loadCp): the Ema and span restored from yesterday's .jz zzeg.c.rEma.sum / wgt / t, zzeg.c.span.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "decoded.hpp"
#include "outs.hpp"
#include "zzeg.hpp"

namespace eng {

struct zzeg_pm : family {
    bool on = false, load = false;
    pm_ema e;
    double span = 0;
    mutable double last = 0;
    static bool w0_mid() {
        static const bool v = [] { const char* x = std::getenv("CRUCIBLE_ZZEG_W0"); return x && std::string(x) == "mid"; }();
        return v;
    }
    zzeg_pm() {
        e.half = rc("zzeg.hl");
        if (const char* x = std::getenv("CRUCIBLE_ZZEG_HL")) e.half = std::atof(x);  // probe: the rule path's 300 s
        on = !std::isnan(e.half);
        const double lc = rc("zzeg.loadCp");
        load = !std::isnan(lc) && lc != 0;
    }
    void dump(std::string& o, const tape&) const {
        if (on && load) put_ema(o, "zzeg.c.rEma", e);
    }
    void seed(const std::vector<double>* row) {
        if (!on || !load) return;
        const double s = seed_of(row, "zzeg.c.rEma.sum"), w = seed_of(row, "zzeg.c.rEma.wgt"), t = seed_of(row, "zzeg.c.rEma.t");
        if (!std::isnan(s) && !std::isnan(w) && !std::isnan(t)) {
            e.s = s;
            e.w = w;
            carry_time(e, t);
            e.has_t = true;
        }
        const double sp = seed_of(row, "zzeg.c.span");
        if (!std::isnan(sp)) span = sp;
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        static const bool all = std::getenv("CRUCIBLE_ZZEG_ALL") != nullptr;  // probe: every snapshot, as the rule path
        if (!on || (!all && (!outs::in_window(lsod) || !(t > 0)))) return;
        const double m = chan_span(tp);
        if (std::isnan(m)) return;
        span = m;
        e.update(t, span);
    }
    double out(double t) const {
        if (!(t > 0)) return last = 0.0;
        const double m = e.w == 0 ? 0.0 : e.s / e.w;
        if (e.w == 0 || m == 0) return w0_mid() ? (last = span) : last;
        return last = span / m;
    }
};

// Term zzeg2: the same class with no hl and no loadCp in its cfg, so nothing is restored from the .jz: H / L start unset (today's
// snapshot high / low only), the Ema starts empty. Half-life = the ctor's default when hl is absent: NOT READ YET; the probe
// CRUCIBLE_ZZEG2_HL sets it (default here: zzeg's hl), "inf" = no decay. Under grade against PM's zzeg2 column.
struct zzeg2_pm : family {
    pm_ema e;
    double H = 0, L = 0, span = 0;
    mutable double last = 0;
    zzeg2_pm() {
        e.half = rc("zzeg.hl");
        if (const char* x = std::getenv("CRUCIBLE_ZZEG2_HL")) e.half = std::string(x) == "inf" ? 1e300 : std::atof(x);
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (std::isnan(e.half) || !outs::in_window(lsod) || !(t > 0)) return;
        const double h = tp.raw_hi, l = tp.raw_lo;
        if (H == 0) H = h;
        else if (h > 0 && h > H) H = h;
        if (L == 0) L = l;
        else if (l > 0 && L > l) L = l;
        span = (H + L) * 0.5;
        e.update(t, span);
    }
    static std::vector<std::string> out_names() { return {"zzeg2"}; }
    double* outputs(double* o, double t) const {
        if (!(t > 0)) {
            *o++ = last = 0.0;
            return o;
        }
        const double m = e.w == 0 ? 0.0 : e.s / e.w;
        if (!(e.w == 0 || m == 0)) last = span / m;
        *o++ = last;
        return o;
    }
};

}  // namespace eng
