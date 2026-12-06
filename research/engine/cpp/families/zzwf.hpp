// ZZWF (docs/specs/ZZWF.md): +-1 once per taker order whose filled qty crosses a size, from its second trade on.
// Thresholds = ZZCR samplerR (one row per stock), column by lq, groups ab (buy) / as (sell). Out = the decayed Ema sum
// clipped to [-5, 5], 0 before the open. cfg zzwf.hl / lq; mlc is read and unused.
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
        double cum = 0;  // an int in PM (truncated add)
        double last = 0;
        int flag = -1;
    };
    bool on = false;
    bool imp_first = false;  // improvement zzwf_first_trade: the size test also runs on an order's first trade
    pm_ema e;
    std::string colb, cols;
    mutable bool have = false;
    double thb = 0, ths = 0;
    std::unordered_map<std::int64_t, ent> m;
    zzwf() {
        imp_first = improve("zzwf_first_trade");
        const double h = rc("zzwf.hl"), l = rc("zzwf.lq");
        on = !std::isnan(h) && !std::isnan(l);
        if (!on) return;
        e.half = h;
        const int q = static_cast<int>(l);
        const std::string c = q == 50 ? "q50" : q == 90 ? "q90" : q == 95 ? "q95" : "q98";
        // the BUY / SELL threshold groups of the ZZCR row: ab / as, the best pair by grade; CRUCIBLE_ZZWF_B / _S = pb | ps | ab |
        // as probe the others
        const char* kb = knob("CRUCIBLE_ZZWF_B");
        const char* ks = knob("CRUCIBLE_ZZWF_S");
        colb = std::string(kb ? kb : "ab") + "." + c;
        cols = std::string(ks ? ks : "as") + "." + c;
    }
    void thresholds(const tape& tp) {
        have = true;
        const day_table* tb = find_table("ZZCR");
        if (!tb) return;
        const double b = tb->at_row(tp.sid, tb->field(colb), 0), s = tb->at_row(tp.sid, tb->field(cols), 0);
        thb = std::isnan(b) ? 0.0 : b;
        ths = std::isnan(s) ? 0.0 : s;
    }
    // PM's runtime trace (1204, two stocks: every one of PM's 3262 pushes reproduced, none extra): per trade with a side, key =
    // the taker's order number (buy -> rec+0x30, sell -> rec+0x28); cum[key] += qty; the order pushes once, +1 buy / -1 sell,
    // at the clock of the EXCHANGE stamp, when cum >= its side's threshold -- tested only from the order's SECOND trade on, so
    // an order filled by a single trade never pushes whatever its size. Entries idle for 5 s are erased after the update.
    void on_trade(const tape& tp, double t_loc, double s_ex, double, double side) {
        if (!on || !outs::in_window(tp.ev_lsod)) return;
        if (!have) thresholds(tp);
        if (!(side > 0) && !(side < 0)) return;
        const double t = outs::rec20_clk(t_loc, s_ex);
        const bool sell = side < 0;
        const std::int64_t key = static_cast<std::int64_t>(sell ? tp.tr_ano : tp.tr_bno);
        const auto [it, fresh] = m.try_emplace(key);
        ent& x = it->second;
        x.cum = static_cast<double>(static_cast<std::int32_t>(x.cum + tp.trade_vol));
        x.last = t;
        if ((!fresh || imp_first) && x.flag < 0 && x.cum >= (sell ? ths : thb)) {  // PM quirk (PM_QUIRKS.md #19): not on the first trade
            x.flag = 0;
            e.update(t, sell ? -1.0 : 1.0);
            ptrace_()("zzwf", sell ? "sell" : "buy", tp.sid, t, sell ? -1.0 : 1.0);
        }
        for (auto i = m.begin(); i != m.end();) {  // the 5 s sweep runs AFTER the update and push (0x1235c8)
            if (t - i->second.last >= 5.0) i = m.erase(i);
            else ++i;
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

template <>
struct variant_name<zzwf> {
    static constexpr const char* v = "zzwf";
};

}  // namespace eng
