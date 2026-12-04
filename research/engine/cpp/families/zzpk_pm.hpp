// ZZPK intraday output (docs/specs/ZZPK.md, slots 5 0xfddc0 / 7 0xfdfa0 read on screen 2026-12-04):
//   slot 5 (stock snapshot, session window, trading clock t > 0 unless byte [0x150]):
//     C [0x108] = rec+0x60 (as recorded); D [0x110] = rec+0x70 when D == 0 and rec+0x70 > 0; Ema@0x118.push(t, C);
//     H [0xf8]  = rec+0x78 when H == 0, else max with rec+0x78 > 0; L [0x100] = rec+0x80 when L == 0, else min with > 0.
//   slot 7: t <= 0 -> 0; else (2 (H - L) - |C - D|) / (sum / weight) of the Ema (weight [0x128], sum [0x130]); a zero
//     weight divides by 0 (no guard).
// UNREAD bindings, probes: byte [0x150] (CRUCIBLE_ZZPK_PRE=1 -> pre-open snapshots update too) and the key zzpk.loadCp
// (CRUCIBLE_ZZPK_D=pc -> D seeded with the previous close instead of the first open).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzpk_pm : family {
    bool on = false;
    pm_ema e;
    double H = 0, L = 0, C = 0, D = 0;
    static bool env_is(const char* var, const char* val) {
        const char* x = std::getenv(var);
        return x && std::string(x) == val;
    }
    static bool pre() { static const bool v = env_is("CRUCIBLE_ZZPK_PRE", "1"); return v; }
    static bool d_pc() { static const bool v = env_is("CRUCIBLE_ZZPK_D", "pc"); return v; }
    // loadCp: PM restores H / L / D and the Ema from yesterday's .jz (keys zzpk.high / low / open / p.sum / p.wgt / p.t; the
    // last price is not saved). Probe CRUCIBLE_ZZPK_SEED = all (default) | nod (no D) | ema (Ema only) | 0 (none).
    static std::string seed_mode() {
        const char* x = std::getenv("CRUCIBLE_ZZPK_SEED");
        return x ? std::string(x) : std::string("all");
    }
    void seed(const std::vector<double>* row) {
        static const std::string m = seed_mode();
        if (!on || m == "0") return;
        auto z = [](double v) { return std::isnan(v) ? 0.0 : v; };
        const double s = seed_of(row, "zzpk.p.sum"), w = seed_of(row, "zzpk.p.wgt"), t = seed_of(row, "zzpk.p.t");
        if (!std::isnan(s) && !std::isnan(w) && !std::isnan(t)) {
            e.s = s;
            e.w = w;
            carry_time(e, t);
            e.has_t = true;
            // probe CRUCIBLE_ZZPK_EMAT: zero -> the carried time restarts at 0 (decays over today's clock); <number> -> t -= number.
            // Default keeps p.t (with max() time it never decays today, while p.wgt ~86 after a full day says PM's does).
            if (const char* x = std::getenv("CRUCIBLE_ZZPK_EMAT")) {
                if (std::string(x) == "zero") e.t = 0.0;
                else e.t = t - std::atof(x);
            }
        }
        if (m == "ema") return;
        H = z(seed_of(row, "zzpk.high"));
        L = z(seed_of(row, "zzpk.low"));
        if (m != "nod") D = z(seed_of(row, "zzpk.open"));
    }
    void dump(std::string& o, const tape&) const {
        if (on) put_ema(o, "zzpk.p", e);
    }
    zzpk_pm() {
        e.half = rc("zzpk.hl");
        on = !std::isnan(e.half);
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!on || !outs::in_window(lsod)) return;
        if (!(t > 0) && !pre()) return;
        C = tp.raw_px;
        if (D == 0) {
            const double d = d_pc() ? tp.pc : tp.raw_op;
            if (d > 0) D = d;
        }
        e.update(t, C);
        const double h = tp.raw_hi, l = tp.raw_lo;
        if (H == 0) H = h;
        else if (h > 0 && h > H) H = h;
        if (L == 0) L = l;
        else if (l > 0 && L > l) L = l;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzpk.hl"))) o.emplace_back("zzpk");
        return o;
    }
    double* outputs(double* o, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
            *o++ = 0.0;
            return o;
        }
        double num = H - L;
        num = num + num;
        num = num - std::fabs(C - D);
        const double div = e.w != 0 || std::isnan(e.w) ? e.s / e.w : 0.0;
        *o++ = num / div;
        return o;
    }
};

}  // namespace eng
