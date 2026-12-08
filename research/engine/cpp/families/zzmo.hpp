// ZZMO (docs/specs/ZZMO.md, slot 7 0xf8490): bid-minus-ask imbalance of the size placed within the last lt seconds and still
// resting in the first lvlId levels of the order-level book. Per level, the sum of the sizes of orders with
// c(time) >= c(t) - lt (c = the session clock, lunch held); out = (S_bid - S_ask) / (S_bid + S_ask), 0 on a zero sum,
// outside the session or lvlId <= 0. Order size = the resting remainder; arrival = the local trading clock (book_flat).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzmo : family {
    struct term {
        std::string name;
        int lvl = 1;  // cfg lvlId (default 1)
        double lt = 0;
    };
    std::vector<term> ts;
    zzmo() {
        for (const auto& nm : outs::terms("zzmo", "lt")) {
            term z;
            z.name = nm;
            const double l = rc((nm + ".lvlId").c_str());
            z.lvl = std::isnan(l) ? 1 : static_cast<int>(l);
            z.lt = rc((nm + ".lt").c_str());
            ts.push_back(z);
        }
    }
    static std::vector<std::string> out_names() { return outs::terms("zzmo", "lt"); }
    double* outputs(double* o, const tape& tp, double t) const {
        thread_local book_flat own;
        if (!ts.empty() && !tp.flat.valid) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        for (const auto& z : ts) {
            if (!(t > 0) || z.lvl <= 0) {
                *o++ = 0.0;
                continue;
            }
            double s[2] = {0, 0};
            for (int sd = 0; sd < 2; ++sd) {
                const auto& O = F.o[sd];
                const auto& L = F.l[sd];
                for (std::size_t k = 0, n = F.nlev(static_cast<hob::side_t>(sd), z.lvl); k < n; ++k) {
                    double lv = 0;  // one level's sum first, then added to the side (slot 7 step 4)
                    for (std::uint32_t i = L[k].b; i < L[k].e; ++i)
                        if (O[i].t >= t - z.lt) lv += O[i].rem;
                    s[sd] += lv;
                }
            }
            const double sum = s[hob::ask] + s[hob::bid];
            *o++ = sum == 0 ? 0.0 : (s[hob::bid] - s[hob::ask]) / sum;
        }
        return o;
    }
};

}  // namespace eng
