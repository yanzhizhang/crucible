// ZZOE (docs/specs/ZZOE.md, slot 2 exact ad95df8): ZZSO's large-order +-1 EMA without the price band.
// Per new order in the local session windows: grid cursor on the ZZAC bins, q = the side's quantile (lsq 50 / 90 / 95 / other
// -> q50 / q90 / q95 / q98; buy -> bs.*, sell -> as.*); require q > 0 and qty > q; gate: proceed if N >= c or N < 0; push +1
// (buy) / -1 (sell). Out = the decayed Ema sum clipped to [-5, 5], 0 before the open. cfg zzoe.lsq / lvlId / hl.
// c = the level index of the order's price on that side (0x88230, read for the +0xf8 map); UNREAD: the +0x100 twin
// (= the other side?), whether the book already holds the order, rec+0x20's stamp. Table mapping confirmed (0x7fbb0).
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
    void on_order(const tape& tp, double t_loc, double s_ex, double price, double vol, double side) {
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
        int c = -1, k = 0;  // 0x88230: the 0-based level index of the order's price on its side, -1 when not in the book
        tp.book.levels(side > 0 ? hob::bid : hob::ask, -1, [&](double px, double, int, const hob::level&) {
            if (c < 0 && std::fabs(px - price) < 1e-9) c = k;
            ++k;
        });
        if (!(n < 0 || n >= c)) return;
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
