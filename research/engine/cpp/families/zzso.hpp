// ZZSO (docs/specs/ZZSO.md, slot 2 exact; tables b06f6a9): EMA of +-1 for LARGE new orders near the mid.
// Per new order in the local session windows, with vr = ZZDS 'vr' > 0: m = the book mid, delta = N vr / 10, lo / up =
// m (1 -+ delta); grid cursor on the ZZAC samplerR bins (advance while clk > grid[cur + 1], never back); q = the side's
// quantile at the cursor (lsq 50 / 90 / 95 / other -> q50 / q90 / q95 / q98; buy -> bs.*, sell -> as.*); require q > 0 and
// qty > q; buy: N >= 0 -> price >= lo, push +1; sell: N >= 0 -> price <= up, push -1. Out = the Ema sum decayed to now.
// cfg zzso.lsq / lvlId / hl. Table mapping read (0x7fbb0); mid read (0x1337e0). rec+0x20 = the exchange stamp (outs::rec20_tod).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>

#include "variants.hpp"
#include "outs.hpp"

namespace eng {

// ZZSO / ZZOE quantile grid (ZZSO.md GRID TIME / GRID LOOP / ROW PLACEMENT, read): tod steps from 09:35:00 (300 s bins) /
// 09:31:00 (60 s) up to 15:00:00 exclusive, lunch steps included; ZZAC rows placed by their HH:MM:SS (unmatched steps stay 0);
// cursor from 0, advanced while the record's local tod (rec+0x18) > grid[cur + 1]; the value read is the row of grid[cur + 1].
// The bin width is the ZZAC row spacing.
struct ac_grid {
    std::vector<double> g;         // step tods
    std::vector<double> qb, qs;    // the side's quantile per step (0 = no row)
    long cur = 0;
    bool built = false;
    void build(const day_table* tb, std::int32_t sid, int fb, int fs) {
        built = true;
        const double w = tb->lab.size() >= 2 ? tb->lab[1] - tb->lab[0] : 300.0;
        const double start = w == 60.0 ? 34260.0 : 34500.0;
        for (double t = start; t <= 54000.0; t += w) g.push_back(t);  // the 15:00:00 label included: it is the last bin's row
        qb.assign(g.size(), 0.0);
        qs.assign(g.size(), 0.0);
        for (std::size_t r = 0; r < tb->lab.size(); ++r)
            for (std::size_t k = 0; k < g.size(); ++k)
                if (static_cast<long>(g[k]) == static_cast<long>(tb->lab[r])) {
                    const double b = tb->at_row(sid, fb, static_cast<long>(r)), s = tb->at_row(sid, fs, static_cast<long>(r));
                    qb[k] = std::isnan(b) ? 0.0 : b;
                    qs[k] = std::isnan(s) ? 0.0 : s;
                }
    }
    double q(double tod, bool buy) {
        while (cur + 1 < static_cast<long>(g.size()) && tod > g[static_cast<std::size_t>(cur + 1)]) ++cur;
        if (g.empty()) return 0.0;
        // The rows are labelled by the END of their 5-minute bin and the cursor sits on the last label the record is strictly
        // after, so the bound of the CURRENT bin is the row of the next label, grid[cur + 1] (PM's runtime, 1204: the size test
        // agrees on .9995 / .99997 of ~90 000 orders with that row, .988 with grid[cur]). Before 09:40 that is the 09:40 row;
        // after 13:00 it is the 13:05 row, the first of the afternoon. Past the last label the last row stays. A label with no
        // row gives 0 = no bound = nothing passes: from 11:30:00 on the next label is a lunch step, so an order stamped
        // 11:30:00.07 is inside the slot's window (which runs to 11:32:30, as the snapshot window: literals 34200 - 1e-5,
        // 41550, 46800 - 1e-5, 54150 in the slot's own gate) but meets a bound of 0.
        const std::vector<double>& v = buy ? qb : qs;
        return v[std::min(static_cast<std::size_t>(cur + 1), v.size() - 1)];
    }
};

struct zzso : family {
    bool on = false;
    int n = 0;
    const day_table* tb = nullptr;
    int fb = -1, fs = -1;
    mutable ac_grid grid;
    pm_ema e;
    int k_vr = -1;
    bool k_tloc = false, k_ge = false, k_mid = false, k_nob = false, k_qo = false, k_nw = false, k_amt = false;  // probe knobs
    zzso() {
        const double h = rc("zzso.hl"), l = rc("zzso.lsq"), nv = rc("zzso.lvlId");
        tb = find_table("ZZAC");
        const char* km = knob("CRUCIBLE_ZZSO");
        const std::string kn(km ? km : "");
        auto has = [&](const char* f) { return kn.find(f) != std::string::npos; };
        k_tloc = has("tloc"), k_ge = has("ge"), k_mid = has("mid"), k_nob = has("noband"), k_qo = has("qother"), k_nw = has("nowin"), k_amt = has("amt");
        on = !std::isnan(h) && !std::isnan(l) && !std::isnan(nv) && tb;
        if (!on) return;
        e.half = h;
        n = static_cast<int>(nv);
        const int q = static_cast<int>(l);
        std::string col = q == 50 ? "q50" : q == 90 ? "q90" : q == 95 ? "q95" : "q98";
        if (const char* e = knob("CRUCIBLE_ZZSO_Q")) col = e;  // probe: the size table's quantile column (q5 .. q98)
        fb = tb->field("bs." + col);
        fs = tb->field("as." + col);
        k_vr = sod_index("zzso.vr");
    }
    static double book_mid(const tape& tp) {  // 0x1337e0 (read): best of each map; px != 1e-6 never excludes a level: ticks / 1e4
        double b = std::nan(""), a = std::nan("");
        tp.book.levels(hob::bid, 1, [&](double px, double, int, const hob::level&) { if (std::isnan(b) && px != 1e-6) b = px; });
        tp.book.levels(hob::ask, 1, [&](double px, double, int, const hob::level&) { if (std::isnan(a) && px != 1e-6) a = px; });
        if (!std::isnan(a) && !std::isnan(b)) return (a < b || !(b > 0.0)) ? std::nan("") : 0.5 * (a + b);
        if (!std::isnan(a)) return a > 0 ? a : std::nan("");
        if (!std::isnan(b)) return b > 0 ? b : std::nan("");
        return std::nan("");
    }
    void on_order(const tape& tp, double t_loc, double s_ex, double price, double vol, double side) {
        // probes, CRUCIBLE_ZZSO = any of: tloc (local clock) ge (vol >= q) mid (snapshot mid) noband (no price band)
        // qother (the other side's size bound) nowin (no session gate) amt (push the notional sign-weighted by vol / q)
        const double t = k_tloc ? t_loc : outs::rec20_clk(t_loc, s_ex);  // clk = trading clock of rec+0x20
        if (!on || tp.order_del || (!k_nw && !outs::in_window(tp.ev_lsod))) return;
        // [0x198] = sqrt(v / 240), v = the stock's ZZDS 30-minute sampler 'vr' at its first row (ctor: divsd 240.0, sqrtsd)
        const double vraw = tp.sod_at(k_vr);
        if (!(vraw > 0)) return;
        const double vr = std::sqrt(vraw / 240.0);
        const double m = k_mid ? outs::mid_of(tp) : book_mid(tp), delta = n * vr / 10.0, up = m * (1.0 + delta), lo = m * (1.0 - delta);
        if (!(side > 0) && !(side < 0)) return;
        if (!grid.built) grid.build(tb, tp.sid, fb, fs);
        const double q = grid.q(tp.ev_lsod, k_qo ? !(side > 0) : side > 0);
        {   // trace, one row per slot-2 call: t tod side px qty bin q mid_post mid_pre lo_post up_post lo_pre up_pre pass_post pass_pre
            const double pb = tp.book.pre_bid, pa = tp.book.pre_ask;
            const double mp = (pb > 0 && pa > 0) ? (pa < pb ? std::nan("") : 0.5 * (pa + pb)) : pa > 0 ? pa : pb > 0 ? pb : std::nan("");
            const bool big = q > 0 && vol > q;
            const bool p1 = big && (n < 0 || (side > 0 ? price >= lo : price <= up));
            const bool p2 = big && (n < 0 || (side > 0 ? price >= mp * (1.0 - delta) : price <= mp * (1.0 + delta)));
            ptrace_().row("zzso", "ord", tp.sid, {t, tp.ev_lsod, side, price, vol, static_cast<double>(grid.cur), q, m, mp, lo, up,
                                                  mp * (1.0 - delta), mp * (1.0 + delta), p1 ? 1.0 : 0.0, p2 ? 1.0 : 0.0});
        }
        if (!(q > 0) || !(k_ge ? vol >= q : vol > q)) return;
        const double x = k_amt ? vol / q : 1.0;
        if (side > 0) {
            if (!k_nob && n >= 0 && !(price >= lo)) return;
            e.update(t, x);
            ptrace_()("zzso", "buy", tp.sid, t, x);
        } else {
            if (!k_nob && n >= 0 && !(price <= up)) return;
            e.update(t, -x);
            ptrace_()("zzso", "sell", tp.sid, t, -x);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzso.hl")) && !std::isnan(rc("zzso.lsq")) && !std::isnan(rc("zzso.lvlId")) && find_table("ZZAC"))
            o.emplace_back("zzso");
        return o;
    }
    double* outputs(double* o, double t) const {
        // clipped to [-5, 5] like ZZOE / ZZWF: PM's column sits at +-5 on 9 % of rows and agrees with the unclipped value inside
        if (on) *o++ = t > 0 ? std::min(5.0, std::max(-5.0, ema_decayed_sum(e, t))) : 0.0;
        return o;
    }
};

template <>
struct variant_name<zzso> {
    static constexpr const char* v = "zzso";
};

}  // namespace eng
