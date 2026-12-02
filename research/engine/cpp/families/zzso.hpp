// ZZSO (docs/specs/ZZSO.md, slot 2 exact; tables b06f6a9): EMA of +-1 for LARGE new orders near the mid.
// Per new order in the local session windows, with vr = ZZDS 'vr' > 0: m = the book mid, delta = N vr / 10, lo / up =
// m (1 -+ delta); grid cursor on the ZZAC samplerR bins (advance while clk > grid[cur + 1], never back); q = the side's
// quantile at the cursor (lsq 50 / 90 / 95 / other -> q50 / q90 / q95 / q98; buy -> bs.*, sell -> as.*); require q > 0 and
// qty > q; buy: N >= 0 -> price >= lo, push +1; sell: N >= 0 -> price <= up, push -1. Out = the Ema sum decayed to now.
// cfg zzso.lsq / lvlId / hl. Table mapping read (0x7fbb0); mid read (0x1337e0). Open: rec+0x20's stamp (CRUCIBLE_REC20).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzso : family {
    bool on = false;
    int n = 0;
    const day_table* tb = nullptr;
    int fb = -1, fs = -1;
    long cur = 0;
    pm_ema e;
    int k_vr = -1;
    zzso() {
        const double h = rc("zzso.hl"), l = rc("zzso.lsq"), nv = rc("zzso.lvlId");
        tb = find_table("ZZAC");
        on = !std::isnan(h) && !std::isnan(l) && !std::isnan(nv) && tb;
        if (!on) return;
        e.half = h;
        n = static_cast<int>(nv);
        const int q = static_cast<int>(l);
        const std::string col = q == 50 ? "q50" : q == 90 ? "q90" : q == 95 ? "q95" : "q98";
        fb = tb->field("bs." + col);
        fs = tb->field("as." + col);
        k_vr = sod_index("zzso.vr");
    }
    static double book_mid(const tape& tp) {  // 0x1337e0 (read): best of each map, levels priced exactly 1e-6 skipped
        double b = std::nan(""), a = std::nan("");
        tp.book.levels(hob::bid, -1, [&](double px, double, int, const hob::level&) { if (std::isnan(b) && px != 1e-6) b = px; });
        tp.book.levels(hob::ask, -1, [&](double px, double, int, const hob::level&) { if (std::isnan(a) && px != 1e-6) a = px; });
        if (!std::isnan(a) && !std::isnan(b)) return (a < b || !(b > 0.0)) ? std::nan("") : 0.5 * (a + b);
        if (!std::isnan(a)) return a > 0 ? a : std::nan("");
        if (!std::isnan(b)) return b > 0 ? b : std::nan("");
        return std::nan("");
    }
    void on_order(const tape& tp, double t_loc, double s_ex, double price, double vol, double side) {
        const double t = outs::rec20_clk(t_loc, s_ex);  // clk = trading clock of rec+0x20
        if (!on || tp.order_del || !outs::in_window(tp.ev_lsod)) return;
        const double vr = tp.sod_at(k_vr);
        if (!(vr > 0)) return;
        const double m = book_mid(tp), delta = n * vr / 10.0, up = m * (1.0 + delta), lo = m * (1.0 - delta);
        const auto& g = tb->lab;
        while (cur + 1 < static_cast<long>(g.size()) && t > g[static_cast<std::size_t>(cur + 1)]) ++cur;
        int f;
        if (side > 0) f = fb;
        else if (side < 0) f = fs;
        else return;
        const double q = tb->at_row(tp.sid, f, cur);
        if (!(q > 0) || !(vol > q)) return;
        if (side > 0) {
            if (n >= 0 && !(price >= lo)) return;
            e.update(t, 1.0);
        } else {
            if (n >= 0 && !(price <= up)) return;
            e.update(t, -1.0);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzso.hl")) && !std::isnan(rc("zzso.lsq")) && !std::isnan(rc("zzso.lvlId")) && find_table("ZZAC"))
            o.emplace_back("zzso");
        return o;
    }
    double* outputs(double* o, double t) const {
        if (on) *o++ = t > 0 ? ema_decayed_sum(e, t) : 0.0;
        return o;
    }
};

}  // namespace eng
