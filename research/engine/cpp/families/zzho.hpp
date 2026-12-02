// ZZHO (docs/specs/ZZHO.md: slots 2 / 4 / 7 read). Per side object R (buy [0x120], sell [0x108]): Emas at +0x30 (new
// orders), +0x60 (cancels), +0x90 (trades, 1.0 each; not read by slot 7), hl = cfg zzho.hl.
// Slots 2 / 4: x = 1.0; buy -> walk the ASK side from the best while ask_px < p (stop when the flag is set): x -= 0.1, x <
// 0.1 -> flag; sell -> the BID side while bid_px > p; R.push(rec+0x18, x). Slot 7 (session windows): S_side = dec(orders)
// + dec(cancels) at clk = the trading clock (cached while clk is unchanged); out = (S_buy - S_sell) / (S_buy + S_sell).
// HELD: whether flag [0x168] resets per call (coded: yes) and the push time's form (rec+0x18 local; decay at the trading
// clock -> coded literally with the local second) are unread.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzho : family {
    bool on = false;
    pm_ema bo, bc, so, sc;  // buy orders / cancels, sell orders / cancels
    mutable double cclk = std::nan(""), cout_ = 0;
    zzho() {
        const double h = rc("zzho.hl");
        on = !std::isnan(h);
        bo.half = bc.half = so.half = sc.half = h;
    }
    static double walk(const tape& tp, double p, bool buy) {
        double x = 1.0;
        bool flag = false;  // [0x168]: reset per call (UNREAD)
        tp.book.levels(buy ? hob::ask : hob::bid, -1, [&](double px, double, int, const hob::level&) {
            if (flag) return;
            if (buy ? !(px < p) : !(p < px)) {
                flag = true;  // the walk's exit (no x change)
                return;
            }
            x -= 0.1;
            if (x < 0.1) flag = true;
        });
        return x;
    }
    void push(const tape& tp, double p, double side, bool cancel) {
        if (!(side > 0) && !(side < 0)) return;
        const bool buy = side > 0;
        const double x = walk(tp, p, buy);
        pm_ema& e = buy ? (cancel ? bc : bo) : (cancel ? sc : so);
        e.update(tp.ev_lsod, x);  // rec+0x18 (local)
    }
    void on_order(const tape& tp, double, double, double price, double, double side) {
        if (!on) return;
        push(tp, price, side, tp.order_del);
    }
    void on_cancel(const tape& tp, double, double, double, double side) {
        if (on) push(tp, 0.0, side, true);  // an SZ cancel record carries no price (0)
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzho.hl"))) o.emplace_back("zzho");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!outs::in_window(tp.ev_lsod)) {
            *o++ = 0.0;
            return o;
        }
        if (t != cclk) {
            cclk = t;
            const double sb = ema_decayed_sum(bo, t) + ema_decayed_sum(bc, t), ss = ema_decayed_sum(so, t) + ema_decayed_sum(sc, t);
            const double x = (sb - ss) / (sb + ss);
            cout_ = std::isfinite(x) ? x : 0.0;
        }
        *o++ = cout_;
        return o;
    }
};

}  // namespace eng
