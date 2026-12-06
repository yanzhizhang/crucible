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
#include "variants.hpp"

namespace eng {

struct zzwf : family {
    struct ent {
        double cum = 0;  // an int in PM (truncated add); kept as a double here so the dbl probe can skip the truncation
        double last = 0;
        int flag = -1;
    };
    bool on = false;
    pm_ema e;
    std::string colb, cols;
    mutable bool have = false;
    double thb = 0, ths = 0;
    std::unordered_map<std::int64_t, ent> m;
    int k_u = 0;
    bool k_omean = false, k_once = false;  // CRUCIBLE_ZZWF flags: omean (output = the Ema mean, not the decayed sum) once (an order pushes on its first trade only if that trade alone reaches the size)
    double k_tm = 1.0;  // CRUCIBLE_ZZWF_TM: threshold multiplier (probe)
    bool k_byno = false;
    bool k_tloc = false, k_nowin = false;  // nowin (probe): no session-window gate on the trade
    bool k_rowt = false, k_both = false;  // both (probe): the passive order of the trade is tracked too, pushing its own side's sign
    bool k_sw = false, k_nomin = false, k_noev = false, k_evf = false, k_gt = false, k_dbl = false;
    void sweep(double t) {
        for (auto it = m.begin(); it != m.end();) {
            if (t - it->second.last >= 5.0) it = m.erase(it);
            else ++it;
        }
    }
    zzwf() {
        const double h = rc("zzwf.hl"), l = rc("zzwf.lq");
        on = !std::isnan(h) && !std::isnan(l);
        if (!on) return;
        e.half = h;
        const int q = static_cast<int>(l);
        std::string c = q == 50 ? "q50" : q == 90 ? "q90" : q == 95 ? "q95" : "q98";
        if (const char* e = knob("CRUCIBLE_ZZWF_Q")) c = e;  // probe: the threshold table's quantile column
        const double pv = rc("zzwf.pair");  // engine-only switch: absent = ps / as (ZZCR read order, 792a9ab), 1 = pb / ps, 2 = ab / as
        int pr = std::isnan(pv) ? 2 : static_cast<int>(pv);  // ab / as: the best pair on 1204 (.832; ps / as .790, pb / ps .787); pair0 probes the old one
        // probes, CRUCIBLE_ZZWF = any of: pair1 / pair2 (the threshold columns) pairsw (buy / sell thresholds exchanged) nomin
        // (no min(thrB, thrS) pre-test) noevict (entries never evicted) evfirst (the 5 s sweep before the update) gt (ano > bno
        // picks the sell key) dbl (cum kept as a double)
        if (const char* e = knob("CRUCIBLE_ZZWF_TM")) k_tm = std::atof(e);
        const char* km = knob("CRUCIBLE_ZZWF");
        const std::string kn(km ? km : "");
        auto has = [&](const char* f) { return kn.find(f) != std::string::npos; };
        if (has("pair0")) pr = 0;
        if (has("pair1")) pr = 1;
        if (has("pair2")) pr = 2;
        k_sw = has("pairsw"), k_nomin = has("nomin"), k_noev = has("noevict"), k_evf = has("evfirst"), k_gt = has("gt"), k_dbl = has("dbl");
        colb = (pr == 1 ? "pb." : pr == 2 ? "ab." : "ps.") + c;
        cols = (pr == 1 ? "ps." : "as.") + c;
        if (k_sw) std::swap(colb, cols);
        // probes: CRUCIBLE_ZZWF_B / _S = pb | ps | ab | as pick the buy / sell threshold's column prefix outright;
        // CRUCIBLE_ZZWF=rowt reads the thresholds at the trade's time instead of the table's first row
        if (const char* e = knob("CRUCIBLE_ZZWF_B")) colb = std::string(e) + "." + c;
        if (const char* e = knob("CRUCIBLE_ZZWF_S")) cols = std::string(e) + "." + c;
        k_rowt = has("rowt"), k_both = has("both"), k_omean = has("omean"), k_once = has("once");
        k_tloc = has("tloc"), k_nowin = has("nowin"), k_byno = has("byno");
        if (const char* e = knob("CRUCIBLE_ZZWF_U")) k_u = std::string(e) == "amt" ? 1 : std::string(e) == "lots" ? 2 : std::string(e) == "cnt" ? 3 : 0;
    }
    void thresholds(const tape& tp) {
        have = true;
        const day_table* tb = find_table("ZZCR");
        if (!tb) return;
        const double b = tb->at_row(tp.sid, tb->field(colb), 0), s = tb->at_row(tp.sid, tb->field(cols), 0);
        thb = std::isnan(b) ? 0.0 : b;
        ths = std::isnan(s) ? 0.0 : s;
    }
    void on_trade(const tape& tp, double t_loc, double s_ex, double, double side) {
        if (!on || (!k_nowin && !outs::in_window(tp.ev_lsod))) return;
        // the clock of the pushes and of the 5 s sweep: PM's push times sit on the exchange stamp's 10 ms grid from 0.00 on
        // (runtime trace, 1204), so the exchange clock is the default; CRUCIBLE_ZZWF=tloc probes the local one
        const double t = k_tloc ? t_loc : outs::rec20_clk(t_loc, s_ex);
        if (!have) thresholds(tp);
        if (k_rowt)
            if (const day_table* tb = find_table("ZZCR")) {
                const double b = tb->at(tp.sid, tb->field(colb), tp.ev_lsod), s = tb->at(tp.sid, tb->field(cols), tp.ev_lsod);
                thb = std::isnan(b) ? 0.0 : b;
                ths = std::isnan(s) ? 0.0 : s;
            }
        const double bno = tp.tr_bno, ano = tp.tr_ano;
        if (k_evf && !k_noev) sweep(t);
        // the sign is the trade record's own side byte (PM's runtime: side 1 pushes +1, side -1 pushes -1 on every push); a
        // record with no side pushes nothing. CRUCIBLE_ZZWF=byno probes the old reading (the larger order number is the taker)
        if (!k_byno && !(side > 0) && !(side < 0)) return;
        const bool sell = k_byno ? (k_gt ? ano > bno : ano >= bno) : side < 0;
        const std::int64_t key = static_cast<std::int64_t>(sell ? ano : bno);
        const bool fresh = m.find(key) == m.end();
        ent& x = m[key];
        if (k_once && !fresh) {
            x.last = t;
            if (!k_evf && !k_noev) sweep(t);
            return;
        }
        // CRUCIBLE_ZZWF_U (probe): what one trade adds to the order's running total -- amt (price x qty), lots (qty / 100), cnt (1)
        const double add = k_u == 1 ? tp.trade_px * tp.trade_vol : k_u == 2 ? tp.trade_vol / 100.0 : k_u == 3 ? 1.0 : tp.trade_vol;
        x.cum = k_dbl ? x.cum + add : static_cast<double>(static_cast<std::int32_t>(x.cum + add));
        x.last = t;
        if ((k_nomin || x.cum >= std::min(thb, ths) * k_tm) && x.flag < 0) {
            if (!sell && x.cum >= thb * k_tm) {
                x.flag = 0;
                e.update(t, 1.0);
                ptrace_()("zzwf", "buy", tp.sid, t, 1.0);
            } else if (sell && x.cum >= ths * k_tm) {
                x.flag = 0;
                e.update(t, -1.0);
                ptrace_()("zzwf", "sell", tp.sid, t, -1.0);
            }
        }
        if (k_both) {  // the other order of the trade, with its own side
            const bool psell = !sell;
            ent& y = m[static_cast<std::int64_t>(psell ? ano : bno)];
            y.cum = static_cast<double>(static_cast<std::int32_t>(y.cum + tp.trade_vol));
            y.last = t;
            if (y.flag < 0 && y.cum >= (psell ? ths : thb)) {
                y.flag = 0;
                e.update(t, psell ? -1.0 : 1.0);
            }
        }
        if (!k_evf && !k_noev) sweep(t);  // the 5 s sweep runs AFTER the update and push (0x1235c8)
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzwf.hl")) && !std::isnan(rc("zzwf.lq"))) o.emplace_back("zzwf");
        return o;
    }
    double* outputs(double* o, double t) const {
        if (on) *o++ = !(t > 0) ? 0.0 : k_omean ? (e.w != 0 ? e.s / e.w : 0.0) : std::min(5.0, std::max(-5.0, ema_decayed_sum(e, t)));
        return o;
    }
};

template <>
struct variant_name<zzwf> {
    static constexpr const char* v = "zzwf";
};

}  // namespace eng
