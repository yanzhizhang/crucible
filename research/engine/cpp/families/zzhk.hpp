// ZZHK (docs/specs/ZZHK.md, formula-first ed462ad): book qty imbalance over an EMA-adapted depth, computed in slot 7.
// Per output call (t > 0): count each side's levels inside the band, push the counts into two Emas (hl); n_side =
// round(Ema mean) (weight 0 -> 0); S_side = qty of the first n_side levels; zzhk = (S_bid - S_ask) / (S_bid + S_ask), NaN
// -> 0. cfg zzhk.hl, zzhk.lvlId. GUESSED (open in the spec): the band = levels within lvlId ticks (0.01) of the side's best,
// the count -> depth pairing bid -> bid, S = level qty, bid-first sign.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzhk : family {
    bool on = false;
    double band = 0;
    mutable pm_ema eb, ea;
    zzhk() {
        const double h = rc("zzhk.hl"), l = rc("zzhk.lvlId");
        on = !std::isnan(h) && !std::isnan(l);
        if (!on) return;
        eb.half = ea.half = h;
        band = l * 0.01;
    }
    static void walk(const tape& tp, hob::side_t sd, double band, double& cnt, std::vector<double>& q) {
        cnt = 0;
        q.clear();
        double best = std::nan("");
        tp.book.levels(sd, -1, [&](double px, double qty, int, const hob::level&) {
            if (std::isnan(best)) best = px;
            q.push_back(qty);
            if (std::fabs(px - best) <= band + 1e-9) cnt += 1;
        });
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzhk.hl")) && !std::isnan(rc("zzhk.lvlId"))) o.emplace_back("zzhk");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
            *o++ = 0.0;
            return o;
        }
        double cb, ca;
        std::vector<double> qb, qa;
        walk(tp, hob::bid, band, cb, qb);
        walk(tp, hob::ask, band, ca, qa);
        eb.update(t, cb);
        ea.update(t, ca);
        const long nb = eb.w != 0 ? std::lround(eb.s / eb.w) : 0, na = ea.w != 0 ? std::lround(ea.s / ea.w) : 0;
        double sb = 0, sa = 0;
        for (long i = 0; i < nb && i < static_cast<long>(qb.size()); ++i) sb += qb[static_cast<std::size_t>(i)];
        for (long i = 0; i < na && i < static_cast<long>(qa.size()); ++i) sa += qa[static_cast<std::size_t>(i)];
        const double x = (sb - sa) / (sb + sa);
        *o++ = (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) ? 0.0 : x;
        return o;
    }
};

}  // namespace eng
