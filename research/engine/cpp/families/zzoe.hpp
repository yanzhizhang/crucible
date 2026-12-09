// ZZOE (docs/specs/ZZOE.md, slot 2 exact ad95df8): ZZSO's large-order +-1 EMA without the price band.
// Per new order in the local session windows: grid cursor on the ZZAC bins, q = the side's quantile (lsq 50 / 90 / 95 / other
// -> q50 / q90 / q95 / q98; buy -> bs.*, sell -> as.*); require q > 0 and qty > q; gate: proceed if N >= c or N < 0; push +1
// (buy) / -1 (sell). Out = the decayed Ema sum clipped to [-5, 5], 0 before the open. cfg zzoe.lsq / lvlId / hl.
// c = the level index of the order's price on that side (0x88230, read for the +0xf8 map); UNREAD: the +0x100 twin
// (= the other side?), whether the book already holds the order, rec+0x20's stamp. Table mapping confirmed (0x7fbb0).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "zzso.hpp"

namespace eng {

struct zzoe : family {
    bool on = false;
    int n = 0;
    const day_table* tb = nullptr;
    int fb = -1, fs = -1;
    mutable ac_grid grid;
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
        if (!(side > 0) && !(side < 0)) return;
        if (!grid.built) grid.build(tb, tp.sid, fb, fs);
        const double q = grid.q(tp.ev_lsod, side > 0);
        int c = -1, k = 0;  // 0x88230: the 0-based level index of the order's price on its side, -1 when not in the book
        // c is the index of the level the order came to REST on, -1 when it rested nothing (probe, 300059 1204: every writer
        // of PM's c): a best-own order rests at its side's best (0) whatever its price field says, a market order nowhere
        // (-1). Graded 2026-12-10: zzoe .997-.998 -> .99995+ on six days, nothing down. CRUCIBLE_ZZOE_REST=0 = search the
        // record's price field (the old reading).
        static const bool rest = [] { const char* e = std::getenv("CRUCIBLE_ZZOE_REST"); return !(e && *e == '0'); }();
        const bool have = !rest || !tp.book.aff.empty();
        const double at = rest && have ? tp.book.aff.back().px : price;
        if (have)
            tp.book.levels(side > 0 ? hob::bid : hob::ask, -1, [&](double px, double, int, const hob::level&) {
                if (c < 0 && std::fabs(px - at) < 1e-9) c = k;
                ++k;
            });
        {   // trace, one row per slot-2 call: t tod side px qty bin q c_post c_pre pass_post pass_pre
            const bool big = q > 0 && vol > q;
            const int cp = tp.book.pre_lvl;
            ptrace_().row("zzoe", "ord", tp.sid, {t, tp.ev_lsod, side, price, vol, static_cast<double>(grid.cur), q, static_cast<double>(c),
                                                  static_cast<double>(cp), big && (n < 0 || n >= c) ? 1.0 : 0.0, big && (n < 0 || n >= cp) ? 1.0 : 0.0});
        }
        if (!(q > 0) || !(vol > q)) return;
        if (!(n < 0 || n >= c)) return;
        e.update(t, side > 0 ? 1.0 : -1.0);
        ptrace_()("zzoe", side > 0 ? "buy" : "sell", tp.sid, t, side > 0 ? 1.0 : -1.0);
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
