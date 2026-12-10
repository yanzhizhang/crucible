// ZZLF (docs/specs/ZZLF.md, slot 7 0xf7bc0): bid-minus-ask imbalance of the size placed within the last lt seconds and still
// resting within lvlId rungs of the mid, a rung being s / 10 with s the stock's daily ZZDS scale. Per side, walk the levels
// from the best price while the level lies inside rung lvlId (ask: price < mid + lvlId * s / 10; bid: mirrored); per level sum
// the sizes of the orders with arrival >= t - lt; out = (S_bid - S_ask) / (S_bid + S_ask), 0 on a zero sum or s <= 0.
// The size bound: an order counts when its size >= the side's per-bin quantile q<low> of yesterday's ZZAC samplerR (as.q* for
// asks, bs.q* for bids; the 7 quantile codes of the spec are its q5 .. q98 columns; grid and cursor as ZZSO's). cfg high is
// unset. Scale: ZZDS 'vr' used RELATIVELY, reach = mid * lvlId * vr / 10 (ZZSO's band form with the same field).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"
#include "zzhi.hpp"
#include "zzso.hpp"
#include "variants.hpp"

namespace eng {

struct zzlf : family {
    bool on = false;
    int lvl = 1;
    double lt = 0;
    const day_table* tds = nullptr;
    const day_table* tac = nullptr;
    int fa = -1, fb = -1;
    mutable ac_grid grid;
    mutable std::int32_t ssid = -1;
    mutable double sc = std::nan("");
    // the scale is ZZSO's: s = sqrt(vr / 240), vr = the ZZDS 30-minute sampler's field at its first row (the ctor's label is
    // "vr"; PM's runtime); without that sod key, the ZZDS day mean of 'vr30'.
    // the mid is the BOOK's (best bid + best ask) / 2 at the row (probe, 600183 1204: PM's 0x1337e0 returns the average of the
    // live book's best levels; the snapshot quote's mid moved the reach and with it which levels are summed).
    int k30 = -1;  // sod key index of the 30-minute-sampler scale
    zzlf() {
        k30 = sod_index("zzso.vr");
        const double l = rc("zzlf.lvlId");
        lt = rc("zzlf.lt");
        tds = find_table("ZZDS");
        on = !std::isnan(lt) && tds != nullptr;
        const double lo = rc("zzlf.low");
        if ((tac = find_table("ZZAC")) && lo > 0) {
            const std::string q = "q" + std::to_string(static_cast<int>(lo));
            fa = tac->field("as." + q);
            fb = tac->field("bs." + q);
        }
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
            // s = sqrt(x / 240) with x the ZZDS 30-minute sampler's vr at its first row (<= 0 -> no scale)
            if (k30 >= 0) {
                const double x = tp.sod_at(k30);
                sc = x > 0 ? std::sqrt(x / 240.0) : std::nan("");
            } else
                sc = zzhi::day_mean(tds, tp.sid, "vr30");
            grid = ac_grid{};
        }
        const double m = zzso::book_mid(tp);
        if (!(t > 0) || !(sc > 0) || !std::isfinite(sc) || std::isnan(m) || lvl <= 0) {
            *o++ = 0.0;
            return o;
        }
        thread_local book_flat own;
        if (!tp.flat.valid) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        const double reach = m * static_cast<double>(lvl) * sc / 10.0, eps = 1e-5;
        double qlow[2] = {0, 0};  // [bid], [ask]: the size bound (0 = none)
        if (tac && fa >= 0 && fb >= 0) {
            if (!grid.built) grid.build(tac, tp.sid, fb, fa);
            qlow[hob::bid] = grid.q(tp.ev_lsod, true);
            qlow[hob::ask] = grid.q(tp.ev_lsod, false);
        }
        double s[2] = {0, 0};
        for (int sd = 0; sd < 2; ++sd) {
            const auto& O = F.o[sd];
            // PM's rung edges (slot 7 0xf7cc0..0xf7e31, read): ask_k = m * (1 + (s * k) / 10), bid_k = m * (1 - (s * k) / 10),
            // in exactly this order of operations (with the 30-minute vr; the day-mean fallback uses m +- reach)
            const bool plain = k30 >= 0;
            const double sk = (sc * static_cast<double>(lvl)) / 10.0;
            const double edge = sd == hob::ask ? m * (1.0 + sk) : m * (1.0 - sk);
            for (const auto& L : F.l[sd]) {
                const bool in = plain ? (sd == hob::ask ? L.px + eps < edge : L.px - eps > edge)
                                      : sd == hob::ask ? L.px + eps < m + reach : L.px - eps > m - reach;
                if (!in) break;
                double lv = 0, nc = 0;
                for (std::uint32_t i = L.b; i < L.e; ++i)
                    if (O[i].t >= t - lt && O[i].rem >= qlow[sd]) {
                        lv += O[i].rem;
                        nc += 1;
                    }
                s[sd] += lv;
                // trace: t side(0 bid, 1 ask) level_px level_sum orders_counted orders_on_level edge
                ptrace_().row("zzlf", "lvl", tp.sid, {t, static_cast<double>(sd), L.px, lv, nc, static_cast<double>(L.e - L.b), edge});
            }
        }
        const double sum = s[hob::ask] + s[hob::bid], x = sum == 0 ? 0.0 : (s[hob::bid] - s[hob::ask]) / sum;
        // trace: t mid scale reach qlow_bid qlow_ask sum_bid sum_ask out local lvlId lt
        ptrace_().row("zzlf", "out", tp.sid, {t, m, sc, reach, qlow[hob::bid], qlow[hob::ask], s[hob::bid], s[hob::ask], x, tp.ev_lsod, static_cast<double>(lvl), lt});
        *o++ = std::isfinite(x) ? x : 0.0;
        return o;
    }
};

template <>
struct variant_name<zzlf> {
    static constexpr const char* v = "zzlf";
};

}  // namespace eng
