// ZZFQ (docs/specs/ZZFQ.md): per-price-bucket EMAs of buy / sell traded qty against yesterday's ZZGW profile.
// Slot 3: side 1 -> bucket(price).buy += qty, side -1 -> .sell += qty. Slot 5 (session windows): each bucket's Ema A / B
// (hl) pushes its raw sum, then the sums reset. Slot 7: over buckets in price order (x = bucket price), a / b = Ema means,
// V = (sum a + b, sum a, sum b, sum (a + b) x, sum a x, sum b x); out_i = clip((V_i - F_i) / s, -10, 10), F = ZZGW qab qa qb
// nab na nb at t, s = day mean of ZZGW qab (i < 3) / nab (i >= 3). No open gate (PM: -F / s at 09:30:00).
// Confirmed (relay): bucket key = the EXACT trade price (0xded50, no tick); blen = the bin width gating the slot-5 pushes.
#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "zzzl.hpp"

namespace eng {

struct zzfq : family {
    struct bucket {
        double buy = 0, sell = 0;
        pm_ema a, b;
    };
    bool on = false;
    double hl = 0;
    zzzl_bins bin;
    long kl = -1;
    std::map<double, bucket> bk;
    const day_table* tg = nullptr;
    int f[6] = {-1, -1, -1, -1, -1, -1};
    mutable double s0 = std::nan(""), s1 = std::nan("");
    mutable bool have_s = false;
    zzfq() {
        const double h = rc("zzfq.hl"), b = rc("zzfq.blen");
        tg = find_table("ZZGW");
        on = !std::isnan(h) && !std::isnan(b) && b > 0 && tg;
        if (!on) return;
        hl = h;
        bin.init(b);
        const char* nm[6] = {"qab", "qa", "qb", "nab", "na", "nb"};
        for (int i = 0; i < 6; ++i) f[i] = tg->field(nm[i]);
    }
    void on_trade(const tape& tp, double t, double, double, double side) {
        if (!on || !(t > 0) || !(tp.trade_px > 0)) return;
        if (!(side > 0) && !(side < 0)) return;
        auto it = bk.find(tp.trade_px);
        if (it == bk.end()) {
            it = bk.emplace(tp.trade_px, bucket{}).first;
            it->second.a.half = it->second.b.half = hl;
        }
        (side > 0 ? it->second.buy : it->second.sell) += tp.trade_vol;
    }
    void on_snap(const tape&, double t, double, double lsod, double) {
        if (!on || !outs::in_window(lsod) || !(t > 0)) return;
        bin.push(t, 0.0);
        if (bin.last <= kl) return;
        kl = bin.last;
        for (auto& [x, e] : bk) {
            e.a.update(t, e.buy);
            e.b.update(t, e.sell);
            e.buy = e.sell = 0;
        }
    }
    void divisors(const tape& tp) const {  // [0x140] / [0x148]: the day means of ZZGW qab / nab (relay, 1202: exact)
        have_s = true;
        const std::size_t nr = tg->lab.size();
        double q = 0, n = 0;
        for (std::size_t r = 0; r < nr; ++r) {
            q += tg->at_row(tp.sid, f[0], static_cast<long>(r));
            n += tg->at_row(tp.sid, f[3], static_cast<long>(r));
        }
        s0 = nr ? q / static_cast<double>(nr) : std::nan("");
        s1 = nr ? n / static_cast<double>(nr) : std::nan("");
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        const double b = rc("zzfq.blen");
        if (!std::isnan(rc("zzfq.hl")) && !std::isnan(b) && b > 0 && find_table("ZZGW"))
            for (const char* c : {"a", "b", "c", "d", "e", "f"}) o.push_back(std::string("zzfq.") + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double) const {
        if (!on) return o;
        if (!have_s) divisors(tp);
        double V[6] = {0, 0, 0, 0, 0, 0};
        for (const auto& [x, e] : bk) {
            const double a = e.a.w != 0 ? e.a.s / e.a.w : 0.0, b = e.b.w != 0 ? e.b.s / e.b.w : 0.0;
            V[0] += a + b;
            V[1] += a;
            V[2] += b;
            V[3] += (a + b) * x;
            V[4] += a * x;
            V[5] += b * x;
        }
        const long r = static_cast<long>(tg->row_at(tp.book.now_s));
        for (int i = 0; i < 6; ++i) {
            const double F = tg->at_row(tp.sid, f[i], r), v = (V[i] - F) / (i < 3 ? s0 : s1);
            *o++ = std::isnan(v) ? v : std::min(10.0, std::max(-10.0, v));
        }
        return o;
    }
};

}  // namespace eng
