// ZZSA terms zzsa / zzsa2 (docs/specs/ZZSA.md), outputs <term>.a / <term>.b, per the 1203 capture back-solve
// (2026-12-04, /tmp/q5/sa.py over capture.bin.pm.parquet joined to the exchange-time asof snapshot):
//   high / (1 + a) == low / (1 + b) on 100% of nonzero rows (median rel. gap 2.6e-10, float32 capture), so
//   a = H[k] / r - 1, b = L[k] / r - 1 with H / L = the snapshot's day HIGH (rec+0x78) / LOW (rec+0x80) binned by trading
//   clock, and r = ONE number per row that moves: zzsa2's r equals zzab2's implied Ema (last / (1 + zzab2)) on 72% of rows
//   (<1e-6), so r = Ema of the LAST price as in families/zzab_pm.hpp. This overrides the spec's "P = mid" and
//   "q = [0x198] constant" readings, which the capture contradicts (mid: 0.02% of rows, a constant q: 1-2% drift).
//   Unread: the exact bin rule (zzzl_bins as zzab), the r <= 0 / NaN branch (here 0, as zzab), loadCp seeding (the .jz has
//   no zzsa key; probe CRUCIBLE_ZZSA_SEED=ab seeds <term> from zzab<suffix>.r.sum / wgt / t).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "decoded.hpp"
#include "outs.hpp"
#include "zzzl.hpp"

namespace eng {

struct zzsa_pm : family {
    struct term {
        std::string name;
        pm_ema e;
        zzzl_bins h, l;
        bool load = false;
    };
    std::vector<term> terms;
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzsa", "zzsa2"})
            if (!std::isnan(rc((std::string(nm) + ".hl").c_str())) && !std::isnan(rc((std::string(nm) + ".blen").c_str())))
                o.emplace_back(nm);
        return o;
    }
    zzsa_pm() {
        for (const auto& n : names()) {
            term t;
            t.name = n;
            t.e.half = rc((n + ".hl").c_str());
            t.h.init(rc((n + ".blen").c_str()));
            t.l.init(rc((n + ".blen").c_str()));
            const double lc = rc((n + ".loadCp").c_str());
            t.load = !std::isnan(lc) && lc != 0;
            terms.push_back(std::move(t));
        }
    }
    void seed(const std::vector<double>* row) {
        static const bool ab = [] { const char* e = std::getenv("CRUCIBLE_ZZSA_SEED"); return e && std::string(e) == "ab"; }();
        for (auto& t : terms) {
            if (!t.load) continue;
            const std::string k = ab ? "zzab" + t.name.substr(4) : t.name;
            const double s = seed_of(row, k + ".r.sum"), w = seed_of(row, k + ".r.wgt"), tt = seed_of(row, k + ".r.t");
            if (std::isnan(s) || std::isnan(w) || std::isnan(tt)) continue;
            t.e.s = s;
            t.e.w = w;
            carry_time(t.e, tt);
            t.e.has_t = true;
        }
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (terms.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        const double px = tp.snap_px;
        if (!(px > 0)) return;
        for (auto& tm : terms) {
            tm.e.update(t, px);
            if (tp.hi_f > 0) tm.h.push(t, tp.hi_f);
            if (tp.lo_f > 0) tm.l.push(t, tp.lo_f);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& n : names()) {
            o.push_back(n + ".a");
            o.push_back(n + ".b");
        }
        return o;
    }
    static double at(const zzzl_bins& b, long k) {
        return (k >= 0 && k < static_cast<long>(b.v.size())) ? b.v[static_cast<std::size_t>(k)] : std::nan("");
    }
    double* outputs(double* o, double t) const {
        for (const auto& tm : terms) {
            const double r = tm.e.w == 0 ? 0.0 : tm.e.s / tm.e.w;
            if (!(t > 0) || !(r > 0)) {
                *o++ = 0.0;
                *o++ = 0.0;
                continue;
            }
            const long k = static_cast<long>(std::floor(t / tm.h.w));
            *o++ = (at(tm.h, k) - r) / r;  // slot 7 rows 57-76: (P_k - q) / q (H / r - 1 differs by 1 float32 ulp on ~3% of rows)
            *o++ = (at(tm.l, k) - r) / r;
        }
        return o;
    }
};

}  // namespace eng
