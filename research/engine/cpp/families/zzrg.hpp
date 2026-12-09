// ZZRG (docs/specs/ZZRG.md) and ZZZS (docs/specs/ZZZS.md), both closed 2026-12-02 (ce55a56c). Slot 5 on snapshots in the
// local session windows with trading clock > 0.
// ZZRG: P = best-level mid; Ema1.push(P); m = Ema1 mean AFTER the push (0 with no weight); Ema2.push((P - m)^2 / m);
//       out = ssqrt(Ema2 mean), 0 with no weight. cfg zzrg.hl for both Emas.
// ZZZS: H / L = running high / low of the raw snapshot fields (a stored 0 is replaced by the next value: no > 0 test),
//       F0 = the first nonzero snapshot open; stop if F0 + H + p + L <= 0 or NaN; Ema1.push(p - F0), Ema2.push(H - L);
//       stop if Ema2 has no weight or a zero mean; R = mean1 / mean2, Ema3.push(R). out a = R, b = R - Ema3 mean.
//       cfg zzzs.hl for the three Emas. They are loaded from yesterday's .jz (zzzs.c / h / r).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzrg : family {
    bool rg_on = false, zs_on = false;
    pm_ema rg1, rg2;
    pm_ema zs1, zs2, zs3;
    double hh = 0, ll = 0, f0 = 0, r = 0;
    zzrg() {
        const double a = rc("zzrg.hl"), b = rc("zzzs.hl");
        rg_on = !std::isnan(a);
        zs_on = !std::isnan(b);
        rg1.half = rg2.half = a;
        zs1.half = zs2.half = zs3.half = b;
    }
    // ZZZS loadCp: its three Emas come from yesterday's .jz, in slot 12's save order: zzzs.c (p - F0), zzzs.h (H - L), zzzs.r (R)
    void seed(const std::vector<double>* row) {
        if (!zs_on) return;
        if (rc("zzzs.loadCp") == 0) return;  // PM's cfg loadCp false: nothing carried (exactly 0; absent = load)
        auto ld = [&](pm_ema& e, const std::string& k) {
            const double s = seed_of(row, k + ".sum"), w = seed_of(row, k + ".wgt"), t = seed_of(row, k + ".t");
            if (std::isnan(s) || std::isnan(w) || std::isnan(t)) return;
            e.s = s;
            e.w = w;
            carry_time(e, t);
            e.has_t = true;
        };
        ld(zs1, "zzzs.c");
        ld(zs2, "zzzs.h");
        ld(zs3, "zzzs.r");
    }
    void dump(std::string& o, const tape&) const {
        if (!zs_on) return;
        put_ema(o, "zzzs.c", zs1);
        put_ema(o, "zzzs.h", zs2);
        put_ema(o, "zzzs.r", zs3);
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!outs::in_window(lsod) || !(t > 0)) return;
        if (rg_on) {
            const double p = outs::mid_of(tp);
            if (!std::isnan(p)) {
                rg1.update(t, p);
                const double m = rg1.w != 0 ? rg1.s / rg1.w : 0.0, d = p - m;
                rg2.update(t, m != 0 ? d * d / m : 0.0);
            }
        }
        if (zs_on) {
            const double p = tp.snap_px > 0 ? tp.snap_px : 0.0;  // rec+0x60 as recorded (the tape keeps <= 0 as NaN)
            double h = tp.raw_hi, l = tp.raw_lo;
            if (hh == 0 || h > hh) hh = h;
            else h = hh;
            if (ll == 0 || l < ll) ll = l;
            else l = ll;
            if (f0 == 0) f0 = tp.raw_op;
            const double g = f0 + hh + p + ll;
            if (!(g > 0)) return;
            zs1.update(t, p - f0);
            zs2.update(t, hh - ll);
            if (zs2.w == 0) return;
            const double m2 = zs2.s / zs2.w;
            if (m2 == 0) return;
            const double m1 = zs1.w != 0 ? zs1.s / zs1.w : 0.0;
            r = m1 / m2;
            zs3.update(t, r);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzrg.hl"))) o.emplace_back("zzrg");
        if (!std::isnan(rc("zzzs.hl"))) {
            o.emplace_back("zzzs.a");
            o.emplace_back("zzzs.b");
        }
        return o;
    }
    double* outputs(double* o, double t) const {
        const bool on = t > 0;
        if (rg_on) {
            const double v = rg2.w != 0 ? rg2.s / rg2.w : 0.0;
            *o++ = on ? std::copysign(std::sqrt(std::fabs(v)), v) : 0.0;
        }
        if (zs_on) {
            *o++ = on ? r : 0.0;
            *o++ = on ? (zs3.w != 0 ? r - zs3.s / zs3.w : r) : 0.0;
        }
        return o;
    }
};

}  // namespace eng
