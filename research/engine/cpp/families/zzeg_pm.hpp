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
        tp.zzeg_span = span;
        e.update(t, span);
    }
    double out(double t) const {
        if (!(t > 0)) return last = 0.0;
        const double m = e.w == 0 ? 0.0 : e.s / e.w;
        if (e.w == 0 || m == 0) return w0_mid() ? (last = span) : last;
        return last = span / m;
    }
};

// Term zzeg2 (cfg: prevDays and blen, no hl, no loadCp). It is NOT zzeg: pearson(PM zzeg2, PM zzeg) = .70 on 1204, and where
// PM's zzeg rests at exactly 1 its zzeg2 still moves on 22 % of rows. Graded so far: today's range with an empty Ema .71
// (hl 300; .41-.73 over hl 30 .. inf); zzeg's own carried state .70 (it is then zzeg itself). This form, under grade: the
// channel starts from the previous days' high / low (chan.bin, the prevDays input) instead of the seed, the Ema starts empty,
// half-life 300 s (the ctor default when hl is absent; CRUCIBLE_ZZEG2_HL overrides).
struct zzeg2_pm : family {
    pm_ema e;
    double span = 0;
    mutable double last = 0;
    zzeg2_pm() {
        e.half = 300.0;
        if (const char* x = std::getenv("CRUCIBLE_ZZEG2_HL")) e.half = std::string(x) == "inf" ? 1e300 : std::atof(x);
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!outs::in_window(lsod) || !(t > 0)) return;
        // probe CRUCIBLE_ZZEG2_CHAN=trade: today's part of the channel from the trades alone (PM's probe, 601816 1203: H / L
        // change only in the trade hook, slot 3); default: the snapshot's fields widened by the trades (day_high / day_low)
        static const bool tr = [] { const char* x = std::getenv("CRUCIBLE_ZZEG2_CHAN"); return x && std::string(x) == "trade"; }();
        const double h = nmax(tp.ch0_h, tr ? tp.high : day_high(tp)), l = nmin(tp.ch0_l, tr ? tp.low : day_low(tp));
        if (std::isnan(h) || std::isnan(l)) return;
        span = (h + l) / 2;
        e.update(t, span);
        // trace: t local channel_high(prev days) channel_low day_high day_low span ema_mean
        ptrace_().row("zzeg2", "snap", tp.sid, {t, lsod, tp.ch0_h, tp.ch0_l, day_high(tp), day_low(tp), span, e.w == 0 ? 0.0 : e.s / e.w});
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
