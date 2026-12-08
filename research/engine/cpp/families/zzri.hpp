// ZZRI (docs/specs/ZZRI.md, closed add9243): weighted mean depth level of each side of the full-depth book.
// D(side) = floor(sum w_i i / sum w_i) over levels i = 1.. from the touch outward; w_i = log1p(level qty) (dir "s") or the
// level's order count (dir "ns"). Slot 7 (t <= 0 -> 0): A, B = D(ask), D(bid); a / b = (p[A-1] - ref) / ref, p[k] = the k-th level
// by count (read b1f0c8a); ref = the OTHER side's best (read 0x111cf8 / 0x111d74), computed only when both bests > 0
// and ask > bid (0 when
// A <= 0 or the level is missing); out = (a, b, A, B, 0, (B - A) / (A + B)). zzri = "s", zzri2 = "ns" (cfg <name>.ns overrides).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzri : family {
    struct term {
        std::string name;
        bool ns;
    };
    std::vector<term> terms;
    static std::vector<term> make() {
        std::vector<term> o;
        for (const auto& [nm, def] : {std::pair<const char*, bool>{"zzri", false}, {"zzri2", true}}) {
            const double v = rc((std::string(nm) + ".ns").c_str());
            o.push_back({nm, std::isnan(v) ? def : v != 0});
        }
        return o;
    }
    zzri() : terms(make()) {}
    // levels of one side from the touch, price-valid only: (price, qty, order count)
    static void side(const tape& tp, hob::side_t sd, std::vector<double>& px, std::vector<double>& q, std::vector<double>& c) {
        px.clear();
        q.clear();
        c.clear();
        tp.book.levels(sd, -1, [&](double p, double qty, int cnt, const hob::level&) {
            if (!(p > 1e-6 && p < 1e6)) return;
            px.push_back(p);
            q.push_back(qty);
            c.push_back(static_cast<double>(cnt));
        });
    }
    static int depth(const std::vector<double>& q, const std::vector<double>& c, bool ns) {  // 0x1441d0
        double sw = 0, swi = 0;
        for (std::size_t i = 0; i < q.size(); ++i) {
            const double w = ns ? c[i] : std::log1p(q[i]);
            sw += w;
            swi += w * static_cast<double>(i + 1);
        }
        return sw == 0 ? 0 : static_cast<int>(std::floor(swi / sw));
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& t : make())
            for (const char* c : {"a", "b", "c", "d", "e", "f"}) o.push_back(t.name + "." + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        std::vector<double> ap, aq, ac, bp, bq, bc;
        if (t > 0) {
            side(tp, hob::ask, ap, aq, ac);
            side(tp, hob::bid, bp, bq, bc);
        }
        for (const auto& x : terms) {
            if (!(t > 0)) {
                for (int i = 0; i < 6; ++i) *o++ = 0.0;
                continue;
            }
            const int A = depth(aq, ac, x.ns), B = depth(bq, bc, x.ns);
            // reference = the OTHER side's best (rings5 samples: PM's zzri2.a = (p_ask[A-1] - bid1) / bid1, e.g. (6.00 - 5.74) / 5.74)
            const bool ok = !ap.empty() && !bp.empty() && ap[0] > 0 && bp[0] > 0 && ap[0] > bp[0];  // 0x111b0f, else a = b = 0
            const double a = (ok && A > 0 && static_cast<std::size_t>(A) <= ap.size()) ? (ap[A - 1] - bp[0]) / bp[0] : 0.0;
            const double b = (ok && B > 0 && static_cast<std::size_t>(B) <= bp.size()) ? (bp[B - 1] - ap[0]) / ap[0] : 0.0;
            *o++ = a;
            *o++ = b;
            *o++ = A;
            *o++ = B;
            *o++ = 0.0;
            *o++ = (A + B) == 0 ? 0.0 : static_cast<double>(B - A) / static_cast<double>(A + B);
        }
        return o;
    }
};

}  // namespace eng
