// ZZWF (docs/specs/ZZWF.md, slot 3 + ctor exact, 9396d20): +-1 once per aggressive order whose filled qty crosses a size.
// Per trade (session windows): key = the bid order (s = +1) unless the ask order >= it (key = ask, s = -1); entry: int cum
// += qty (truncated), last = clk, flag -1. Once cum >= min(thrB, thrS) and flag < 0: a buy pushes when cum >= thrB, a sell
// when cum >= thrS; push = flag 0 + Ema.push(clk, s). Entries with clk - last >= 5 s are evicted. Thresholds = ZZCR
// samplerR (per stock) column q50 / q90 / q95 / q98 by lq of the BUY / SELL pair; no entry -> 0. Out = the decayed Ema sum
// clipped to [-5, 5], 0 before the open. cfg zzwf.hl / lq. Pair from the ZZCR loader's read order: BUY = ps.q*, SELL =
// as.q* (inferred; engine switch zzwf.pair 1 / 2 for the alternatives). Eviction after the update / push (read); mlc unused (read). Open: the pair stores, rec+0x20.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzwf : family {
    struct ent {
        std::int32_t cum = 0;
        double last = 0;
        int flag = -1;
    };
    bool on = false;
    pm_ema e;
    std::string colb, cols;
    mutable bool have = false;
    double thb = 0, ths = 0;
    std::unordered_map<std::int64_t, ent> m;
    zzwf() {
        const double h = rc("zzwf.hl"), l = rc("zzwf.lq");
        on = !std::isnan(h) && !std::isnan(l);
        if (!on) return;
        e.half = h;
        const int q = static_cast<int>(l);
        const std::string c = q == 50 ? "q50" : q == 90 ? "q90" : q == 95 ? "q95" : "q98";
        const double pv = rc("zzwf.pair");  // engine-only switch: absent = ps / as (ZZCR read order, 792a9ab), 1 = pb / ps, 2 = ab / as
        const int pr = std::isnan(pv) ? 0 : static_cast<int>(pv);
        colb = (pr == 1 ? "pb." : pr == 2 ? "ab." : "ps.") + c;
        cols = (pr == 1 ? "ps." : "as.") + c;
    }
    void thresholds(const tape& tp) {
        have = true;
        const day_table* tb = find_table("ZZCR");
        if (!tb) return;
        const double b = tb->at_row(tp.sid, tb->field(colb), 0), s = tb->at_row(tp.sid, tb->field(cols), 0);
        thb = std::isnan(b) ? 0.0 : b;
        ths = std::isnan(s) ? 0.0 : s;
    }
    void on_trade(const tape& tp, double t, double, double, double) {
        if (!on || !outs::in_window(tp.ev_lsod)) return;
        if (!have) thresholds(tp);
        const double bno = tp.tr_bno, ano = tp.tr_ano;
        const bool sell = ano >= bno;
        const std::int64_t key = static_cast<std::int64_t>(sell ? ano : bno);
        ent& x = m[key];
        x.cum = static_cast<std::int32_t>(static_cast<double>(x.cum) + tp.trade_vol);
        x.last = t;
        if (x.cum >= std::min(thb, ths) && x.flag < 0) {
            if (!sell && x.cum >= thb) {
                x.flag = 0;
                e.update(t, 1.0);
            } else if (sell && x.cum >= ths) {
                x.flag = 0;
                e.update(t, -1.0);
            }
        }
        for (auto it = m.begin(); it != m.end();) {  // the 5 s sweep runs AFTER the update and push (0x1235c8)
            if (t - it->second.last >= 5.0) it = m.erase(it);
            else ++it;
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzwf.hl")) && !std::isnan(rc("zzwf.lq"))) o.emplace_back("zzwf");
        return o;
    }
    double* outputs(double* o, double t) const {
        if (on) *o++ = t > 0 ? std::min(5.0, std::max(-5.0, ema_decayed_sum(e, t))) : 0.0;
        return o;
    }
};

}  // namespace eng
