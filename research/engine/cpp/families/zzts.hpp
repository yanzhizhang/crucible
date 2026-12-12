// ZZTS (docs/specs/ZZTS.md, slot 3 exact cedd207): in-session buy / sell trade notional against yesterday's profile.
// Slot 3: a = price * qty (skip NaN / 0); TOT += a always; inside the local session windows side 1 -> BUY += a, side -1 ->
// SELL += a. Slot 7 (t <= 0 -> 0): dump mode (cfg zzts.dump != 0) -> (BUY - SELL, BUY, SELL, TOT) then zeroed; normal ->
// (BUY - q) / q with q = ZZTS samplerS "q" at the current row (0 when q is 0 / NaN), then zeroed as well: BUY is the buy
// notional since the previous output (PM's column has no memory, acf lag 1 = .22; its first scored row equals the running
// sum's, then it sits near -1; it moves on buy trades only). On when the table is loaded.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzts : family {
    const day_table* tb = nullptr;
    int fq = -1;
    bool dmode = false;  // BYTE [0x118] (cfg zzts.dump)
    mutable double buy = 0, sell = 0, tot = 0;
    zzts() {
        tb = find_table("ZZTS");
        if (tb) fq = tb->field("q");
        const double d = rc("zzts.dump");
        dmode = !std::isnan(d) && d != 0;
    }
    void on_trade(const tape& tp, double, double, double amt, double side) {
        if (!tb || std::isnan(amt) || amt == 0) return;
        tot += amt;
        if (!outs::in_window(tp.ev_lsod)) return;
        if (side > 0) buy += amt;
        else if (side < 0) sell += amt;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!find_table("ZZTS")) return o;
        const double d = rc("zzts.dump");
        if (!std::isnan(d) && d != 0)
            for (const char* c : {"a", "b", "c", "d"}) o.push_back(std::string("zzts.") + c);
        else
            o.emplace_back("zzts");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!tb) return o;
        if (dmode) {
            const bool on = t > 0;
            *o++ = on ? buy - sell : 0.0;
            *o++ = on ? buy : 0.0;
            *o++ = on ? sell : 0.0;
            *o++ = on ? tot : 0.0;
            buy = sell = tot = 0;
            return o;
        }
        if (!(t > 0)) {
            *o++ = 0.0;
            return o;
        }
        const long r = static_cast<long>(tb->row_at(tab_seek("zzts", tp.ev_lsod, tp.book.now_s)));  // the exchange second (daytab.hpp tab_seek)
        const double q = tb->at_row(tp.sid, fq, r);  // one seek, "q" read twice (0x117768..0x1177dd): F1 = F2
        *o++ = (q == 0 || std::isnan(q)) ? 0.0 : (buy - q) / q;
        buy = sell = tot = 0;  // the accumulators restart at every output: BUY is the buy notional since the previous scored row (PM quirk, PM_QUIRKS.md #9)
        return o;
    }
};

}  // namespace eng
