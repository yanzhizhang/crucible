// ZZHK (docs/specs/ZZHK.md, confirm reads): per output call the WHOLE ask and bid sides are walked (0x89dc0, no band):
// level counts (clipped to [0x168] when > 0); if [0x100] > 0, Emas of the counts and n = round(Ema mean), else n = the
// counts; S = qty of the first n levels per side; zzhk = (S_bid - S_ask) / (S_bid + S_ask), NaN -> 0. HELD: the ctor
// bindings of [0x100] / [0x168] (coded as hl / lvlId) are unread.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzhk : family {
    bool on = false;
    double d100 = 0;  // double [0x100] (> 0 -> the EMA path)
    int clip = 0;     // DWORD [0x168] (> 0 -> counts clipped)
    mutable pm_ema eb, ea;
    zzhk() {
        const double h = rc("zzhk.hl"), l = rc("zzhk.lvlId");
        on = !std::isnan(h) && !std::isnan(l);
        if (!on) return;
        eb.half = ea.half = h;
        d100 = h;                     // UNREAD binding: [0x100] <- hl
        clip = static_cast<int>(l);   // UNREAD binding: [0x168] <- lvlId
    }
    static void walk(const tape& tp, hob::side_t sd, double& cnt, std::vector<double>& q) {  // 0x89dc0: the whole side
        cnt = 0;
        q.clear();
        tp.book.levels(sd, -1, [&](double, double qty, int, const hob::level&) {
            cnt += 1;
            q.push_back(qty);
        });
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzhk.hl")) && !std::isnan(rc("zzhk.lvlId"))) o.emplace_back("zzhk");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
            *o++ = 0.0;
            return o;
        }
        double ca, cb;
        std::vector<double> qa, qb;
        walk(tp, hob::ask, ca, qa);  // walk 1 = side 0xff (asks), walk 2 = side 1 (bids)
        walk(tp, hob::bid, cb, qb);
        if (clip > 0) {
            ca = std::min(ca, static_cast<double>(clip));
            cb = std::min(cb, static_cast<double>(clip));
        }
        long na, nb;
        if (d100 > 0) {
            ea.update(t, ca);
            eb.update(t, cb);
            na = ea.w != 0 ? std::lround(ea.s / ea.w) : 0;
            nb = eb.w != 0 ? std::lround(eb.s / eb.w) : 0;
        } else {
            na = static_cast<long>(ca);
            nb = static_cast<long>(cb);
        }
        double sa = 0, sb = 0;
        for (long i = 0; i < na && i < static_cast<long>(qa.size()); ++i) sa += qa[static_cast<std::size_t>(i)];
        for (long i = 0; i < nb && i < static_cast<long>(qb.size()); ++i) sb += qb[static_cast<std::size_t>(i)];
        const double x = (sb - sa) / (sb + sa);  // bid minus ask, qty sums (0xed07a..0xed0a7)
        *o++ = (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) ? 0.0 : x;
        return o;
    }
};

}  // namespace eng
