// ZZEF (docs/specs/ZZEF.md, slot 5 exact 2026-12-03): EMA of the level-qty imbalance change while the touch stands still.
// Per snapshot (session windows): mid = (ask0 + bid0) / 2 when both >= 1e-10 and ask >= bid, else NaN. Only when the previous
// mid > 0 and |prev - mid| < 1e-5: over lvlIdxList, dB += bidq[i] - prev_bid[i], dA += askq[i] - prev_ask[i] (a level past
// the depth reads 0: the snapshot's own 0); D = |dB| + |dA| > 1e-5 -> Ema.push((dB - dA) / D). Always: prev = mid and the
// current 10 levels. Out = the Ema sum decayed to now. cfg <term>.hl, <term>.lvlIdxList.<i> (flattened on 97).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzef : family {
    struct term {
        std::string name;
        std::vector<int> lv;
        pm_ema e;
    };
    std::vector<term> terms;
    double pmid = std::nan("");
    double pb[10] = {}, pa[10] = {};
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzef", "zzef2"})
            if (!std::isnan(rc((std::string(nm) + ".hl").c_str())) && !std::isnan(rc((std::string(nm) + ".lvlIdxList.0").c_str())))
                o.emplace_back(nm);
        return o;
    }
    zzef() {
        for (const auto& nm : names()) {
            term t;
            t.name = nm;
            t.e.half = rc((nm + ".hl").c_str());
            for (int j = 0; j < 10; ++j) {
                const double v = rc((nm + ".lvlIdxList." + std::to_string(j)).c_str());
                if (!std::isnan(v) && v >= 0 && v < 10) t.lv.push_back(static_cast<int>(v));
            }
            terms.push_back(std::move(t));
        }
    }
    static double z(double v) { return std::isnan(v) ? 0.0 : v; }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (terms.empty() || !outs::in_window(lsod) || !tp.lv) return;
        const double a0 = tp.ask, b0 = tp.bid;
        double mid = (a0 >= 1e-10 && b0 >= 1e-10 && a0 >= b0) ? 0.5 * (a0 + b0) : std::nan("");
        // one-sided quote (variants.hpp one_side_pm, PM quirk #28): with one side of the quote empty PM's mid is still a number, so the touch
        // "stands still" and every snapshot pushes -- 603893 1208 at limit-up: PM adds exactly +1 per snapshot while the bid
        // queue grows (dA = 0, dB > 0) and -1 when it shrinks; the engine pushed nothing. Which number PM uses is not read:
        // the side that is there (any constant gives the same pushes while the side stays empty).
        if (one_side_pm() && std::isnan(mid) && (a0 >= 1e-10) != (b0 >= 1e-10)) mid = a0 >= 1e-10 ? a0 : b0;
        if (pmid > 0 && std::fabs(pmid - mid) < 1e-5) {
            for (auto& x : terms) {
                double dB = 0, dA = 0;
                for (int i : x.lv) {
                    dB += z(tp.lv_bid_q(i)) - pb[i];
                    dA += z(tp.lv_ask_q(i)) - pa[i];
                }
                const double D = std::fabs(dB) + std::fabs(dA);
                if (D > 1e-5) x.e.update(t, (dB - dA) / D);
            }
        }
        pmid = mid;
        for (int i = 0; i < 10; ++i) {
            pb[i] = z(tp.lv_bid_q(i));
            pa[i] = z(tp.lv_ask_q(i));
        }
    }
    static std::vector<std::string> out_names() { return names(); }
    double* outputs(double* o, double t) const {
        for (const auto& x : terms) *o++ = t > 0 ? ema_decayed_sum(x.e, t) : 0.0;
        return o;
    }
};

}  // namespace eng
