// zzbd: log-price (100 s) and log-return (200 s) averages on the snapshot clock and on the trade clock, plus drSumS / drSumT.
#pragma once

#include "base.hpp"
#include "decoded.hpp"

namespace eng {

// drSum (slots 3 / 5 @ cad70 / cab80): sum of |r - mean r| with r = log p - the previous log p, mean read after the 200 s average took r.
struct dr_sum {
    double prev, sum = 0;
    pm_ema re;
    explicit dr_sum(double prev0) : prev(prev0) { re.half = 200; }
    void add(double t, double p) {
        if (!(p > 0)) return;
        double lp = std::log(p);
        if (!std::isnan(prev)) {
            double r = lp - prev;
            re.update(t, r);
            sum += std::fabs(re.w != 0 ? r - re.s / re.w : r);
        }
        prev = lp;
    }
};

struct zzbd : family {
    static constexpr const char* stem = "zzbd";
    static constexpr status st = status::pinned;
    static void rules(std::vector<rule>& o) {
        o.push_back(family_rule("zzbd.pEmaS", "snap", 100, "logp"));
        o.push_back(family_rule("zzbd.rEmaS", "snap", 200, "logret"));
        o.push_back(family_rule("zzbd.pEmaT", "trade", 100, "logp"));
        o.push_back(family_rule("zzbd.rEmaT", "trade", 200, "logret"));
    }
    // the previous log price starts unknown (first price only sets it) or at 0 (|p0 probe: the member's zero init)
    dr_sum ds{std::nan("")}, dt{std::nan("")}, ds0{0.0}, dt0{0.0};
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!(t > 0) || !((34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150))) return;
        ds.add(t, tp.snap_px);
        ds0.add(t, tp.snap_px);
    }
    void on_trade(const tape& tp, double t, double, double, double) {
        if (!(t > 0) || !(t <= 14550)) return;  // the trade hook has no local time: 15:02:30 on the trading clock
        dt.add(t, tp.trade_px);
        dt0.add(t, tp.trade_px);
    }
    void dump(std::string& o, const tape&) {
        put(o, "zzbd.drSumS", ds.sum);
        put(o, "zzbd.drSumT", dt.sum);
        put(o, "zzbd.drSumS|p0", ds0.sum);
        put(o, "zzbd.drSumT|p0", dt0.sum);
    }
};

}  // namespace eng
