// ZZOE (docs/specs/ZZOE.md, slot 2 exact ad95df8): ZZSO's large-order +-1 EMA without the price band.
// Per new order in the local session windows: grid cursor on the ZZAC bins, q = the side's quantile (lsq 50 / 90 / 95 / other
// -> q50 / q90 / q95 / q98; buy -> bs.*, sell -> as.*); require q > 0 and qty > q; gate: proceed if N >= c or N < 0; push +1
// (buy) / -1 (sell). Out = the decayed Ema sum clipped to [-5, 5], 0 before the open. cfg zzoe.lsq / lvlId / hl.
// GUESSED: c = [[[ob+0x30]+0xf0]+4] read as the book's total price-level count (open); table mapping as ZZSO.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzoe : family {
    bool on = false;
    int n = 0;
    const day_table* tb = nullptr;
    int fb = -1, fs = -1;
    long cur = 0;
    pm_ema e;
    zzoe() {
        const double h = rc("zzoe.hl"), l = rc("zzoe.lsq"), nv = rc("zzoe.lvlId");
        tb = find_table("ZZAC");
        on = !std::isnan(h) && !std::isnan(l) && !std::isnan(nv) && tb;
        if (!on) return;
        e.half = h;
        n = static_cast<int>(nv);
        const int q = static_cast<int>(l);
        const std::string col = q == 50 ? "q50" : q == 90 ? "q90" : q == 95 ? "q95" : "q98";
        fb = tb->field("bs." + col);
        fs = tb->field("as." + col);
    }
    void on_order(const tape& tp, double t_loc, double s_ex, double, double vol, double side) {
        const double t = outs::rec20_clk(t_loc, s_ex);  // clk = trading clock of rec+0x20
        if (!on || tp.order_del || !outs::in_window(tp.ev_lsod)) return;
        const auto& g = tb->lab;
        while (cur + 1 < static_cast<long>(g.size()) && t > g[static_cast<std::size_t>(cur + 1)]) ++cur;
        int f;
        if (side > 0) f = fb;
        else if (side < 0) f = fs;
        else return;
        const double q = tb->at_row(tp.sid, f, cur);
        if (!(q > 0) || !(vol > q)) return;
        const int c = static_cast<int>(tp.book.bids.size() + tp.book.asks.size());
        if (!(n >= c || n < 0)) return;
        e.update(t, side > 0 ? 1.0 : -1.0);
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzoe.hl")) && !std::isnan(rc("zzoe.lsq")) && !std::isnan(rc("zzoe.lvlId")) && find_table("ZZAC"))
            o.emplace_back("zzoe");
        return o;
    }
    double* outputs(double* o, double t) const {
        if (on) *o++ = t > 0 ? std::min(5.0, std::max(-5.0, ema_decayed_sum(e, t))) : 0.0;
        return o;
    }
};

}  // namespace eng
