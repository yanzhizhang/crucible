// ZZLF (docs/specs/ZZLF.md, slot 7 0xf7bc0): bid-minus-ask imbalance of the size placed within the last lt seconds and still
// resting within lvlId rungs of the mid, a rung being s / 10 with s the stock's daily ZZDS scale. Per side, walk the levels
// from the best price while the level lies inside rung lvlId (ask: price < mid + lvlId * s / 10; bid: mirrored); per level sum
// the sizes of the orders with arrival >= t - lt; out = (S_bid - S_ask) / (S_bid + S_ask), 0 on a zero sum or s <= 0.
// NOT BUILT: the per-bin order-size bound (cfg low, a quantile code; high is unset) -- its table is not among the hstats
// cubes, so every order passes. The scale field is ZZDS 'mb' by grade (1204 pearson: mb .86, ms .03, msr .00);
// CRUCIBLE_ZZLF_S picks another.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"
#include "zzhi.hpp"

namespace eng {

struct zzlf : family {
    bool on = false;
    int lvl = 1;
    double lt = 0;
    const day_table* tds = nullptr;
    mutable std::int32_t ssid = -1;
    mutable double sc = std::nan("");
    static const char* scale_field() {
        const char* e = std::getenv("CRUCIBLE_ZZLF_S");
        return e ? e : "mb";
    }
    zzlf() {
        const double l = rc("zzlf.lvlId");
        lt = rc("zzlf.lt");
        tds = find_table("ZZDS");
        on = !std::isnan(lt) && tds != nullptr;
        lvl = std::isnan(l) ? 1 : static_cast<int>(l);
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzlf.lt")) && find_table("ZZDS")) o.emplace_back("zzlf");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (ssid != tp.sid) {
            ssid = tp.sid;
            sc = zzhi::day_mean(tds, tp.sid, scale_field());
        }
        const double m = outs::mid_of(tp);
        if (!(t > 0) || !(sc > 0) || !std::isfinite(sc) || std::isnan(m) || lvl <= 0) {
            *o++ = 0.0;
            return o;
        }
        thread_local book_flat own;
        if (!tp.flat.valid) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        const double reach = static_cast<double>(lvl) * sc / 10.0, eps = 1e-5;
        double s[2] = {0, 0};
        for (int sd = 0; sd < 2; ++sd) {
            const auto& O = F.o[sd];
            for (const auto& L : F.l[sd]) {
                const bool in = sd == hob::ask ? L.px + eps < m + reach : L.px - eps > m - reach;
                if (!in) break;
                double lv = 0;
                for (std::uint32_t i = L.b; i < L.e; ++i)
                    if (O[i].t >= t - lt) lv += O[i].rem;
                s[sd] += lv;
            }
        }
        const double sum = s[hob::ask] + s[hob::bid], x = sum == 0 ? 0.0 : (s[hob::bid] - s[hob::ask]) / sum;
        *o++ = std::isfinite(x) ? x : 0.0;
        return o;
    }
};

}  // namespace eng
