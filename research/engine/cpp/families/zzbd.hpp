// zzbd: log-price (cfg zzbd.hl, 100 s) and log-return (cfg zzbd.hlL, 200 s) averages on the snapshot clock and on the trade clock, plus drSumS / drSumT.
#pragma once

#include <string>
#include <vector>

#include "base.hpp"
#include "decoded.hpp"

namespace eng {

// One return stream (slots 3 / 5 @ cad70 / cab80): r = log p - the previous log p; the 200 s average takes r; drSum += |r - its mean|
// (mean read after the push). PM quirk (PM_QUIRKS.md #8): the previous log p is a member that starts at 0 every day, so the first push of the day is
// log p1 itself (1204 cut dumps: sum(09:30:03) - sum(seed) = log(first price) on every stock; later pushes are plain returns).
// The average and drSum are loaded from the seed (zzbd.rEma{S,T}.sum / wgt / t, zzbd.drSum{S,T}).
// cfg zzbd.hl / zzbd.hlL; 100 / 200 when absent (97 cfg 20261203 carries exactly these)
inline double zzbd_hl(const char* k, double dflt) {
    const double v = rc(k);
    return std::isnan(v) ? dflt : v;
}

struct dr_sum {
    double prev = 0, sum = 0;
    pm_ema re;
    dr_sum() { re.half = zzbd_hl("zzbd.hlL", 200); }
    void seed(const std::vector<double>* row, const std::string& ema, const std::string& dr) {
        const double s = seed_of(row, ema + ".sum"), w = seed_of(row, ema + ".wgt"), t = seed_of(row, ema + ".t");
        if (!std::isnan(s) && !std::isnan(w) && !std::isnan(t)) {
            re.s = s;
            re.w = w;
            carry_time(re, t);
            re.has_t = true;
        }
        const double d = seed_of(row, dr);
        if (!std::isnan(d)) sum = d;
    }
    void add(double t, double p) {
        if (!(p > 0)) return;
        const double lp = std::log(p), r = lp - prev;
        re.update(t, r);
        sum += std::fabs(re.w != 0 ? r - re.s / re.w : r);
        prev = lp;
    }
};

struct zzbd : family {
    static constexpr const char* stem = "zzbd";
    static constexpr status st = status::pinned;
    static void rules(std::vector<rule>& o) {
        const double hp = zzbd_hl("zzbd.hl", 100), hr = zzbd_hl("zzbd.hlL", 200);
        o.push_back(family_rule("zzbd.pEmaS", "snap", hp, "logp"));
        o.push_back(family_rule("zzbd.rEmaS", "snap", hr, "logret"));
        o.push_back(family_rule("zzbd.pEmaT", "trade", hp, "logp"));
        o.push_back(family_rule("zzbd.rEmaT", "trade", hr, "logret"));
    }
    dr_sum ds, dt;
    void seed(const std::vector<double>* row) {
        ds.seed(row, "zzbd.rEmaS", "zzbd.drSumS");
        dt.seed(row, "zzbd.rEmaT", "zzbd.drSumT");
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!(t > 0) || !((34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150))) return;
        ds.add(t, tp.snap_px);
    }
    void on_trade(const tape& tp, double t, double, double, double) {
        if (!(t > 0) || !(t <= 14550)) return;  // the trade hook has no local time: 15:02:30 on the trading clock
        dt.add(t, tp.trade_px);
    }
    void dump(std::string& o, const tape&) {  // the family's own return averages replace the rule Emas of the same name (main.cpp dump)
        put_ema(o, "zzbd.rEmaS", ds.re);
        put_ema(o, "zzbd.rEmaT", dt.re);
        put(o, "zzbd.drSumS", ds.sum);
        put(o, "zzbd.drSumT", dt.sum);
    }
};

}  // namespace eng
