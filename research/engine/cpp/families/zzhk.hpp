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
    mutable double last_d = 0.0;  // CRUCIBLE_ONE_SIDE: the latest finite out[3]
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
        if (!std::isnan(rc("zzhk.hl")) && !std::isnan(rc("zzhk.lvlId")))  // out[0..5] = zzhk.a..f; the model reads zzhk.d
            for (const char* c : {"a", "b", "c", "d", "e", "f"}) o.push_back(std::string("zzhk.") + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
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
        const double x = (sb - sa) / (sb + sa);  // out[0]: bid minus ask, qty sums (0xed07a..0xed0a7)
        *o++ = (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) ? 0.0 : x;
        *o++ = std::nan("");  // out[1], out[2]: not read (unused by the model)
        *o++ = std::nan("");
        double best_ask = std::nan("");  // 0x89970: levels priced exactly 1e-6 or with qty 0 skipped
        tp.book.levels(hob::ask, -1, [&](double px, double q, int, const hob::level&) {
            if (std::isnan(best_ask) && px != 1e-6 && q != 0) best_ask = px;
        });
        double pb = std::nan(""), qmax = -1;  // j_b = argmax of the walked bid levels' qty, first max wins
        tp.book.levels(hob::bid, -1, [&](double px, double q, int, const hob::level&) {
            if (q > qmax) {
                qmax = q;
                pb = px;
            }
        });
        const double d = std::log(pb / best_ask);  // out[3] = the model's zzhk.d (0xed152..0xed193)
        if (std::isfinite(d)) last_d = d;
        *o++ = std::isfinite(d) ? d : (one_side_pm() ? last_d : 0.0);  // candidate: PM keeps the previous value (zzro.hpp)
        *o++ = std::nan("");  // out[4], out[5]: not read (unused by the model)
        *o++ = std::nan("");
        return o;
    }
};

}  // namespace eng
