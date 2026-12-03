// ZZAG (docs/specs/ZZAG.md) and ZZAA (docs/specs/ZZAA.md): order-age statistics of the order-level book (tape::book).
// Ages are exchange seconds: now = the stock's latest event, order time = its record's time (spec: raw times).
// Guessed (spec open items): side A = asks (lvlPlain +0x10, read); a / b / c = young / mid / old; the weighted set = qty-weighted (West) moments
// of age over side A; ZZAA's outputs are the all-day sums with buy as the "other" side.
#pragma once

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzag_term {
    std::string name;
    int nlvl = -1;
    // running moments (Welford; weighted = West's algorithm), population variance
    struct mom {
        double n = 0, mean = 0, m2 = 0, wsum = 0;
        void add(double x, double w = 1.0) {
            if (!(w > 0)) return;
            n += 1;
            wsum += w;
            const double d = x - mean;
            mean += d * w / wsum;
            m2 += w * d * (x - mean);
        }
        double var() const { return wsum > 0 ? m2 / wsum : 0.0; }
    };
    static double imb(double a, double b) { return (a + b) == 0 ? 0.0 : (a - b) / (a + b); }
    static double sq(double v) { return v > 0 ? std::sqrt(v) : 0.0; }
    void out(double*& o, const hob& b, double t) const {
        if (!(t > 0)) {
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
            return;
        }
        const double now = b.now_s;
        mom a1, a1w, b2;
        b.levels(hob::ask, -1, [&](double, double, int, const hob::level& l) {
            b.queue(l, [&](const hob::order& od) {
                a1.add(now - od.s);
                a1w.add(now - od.s, od.rem);
            });
        });
        b.levels(hob::bid, -1, [&](double, double, int, const hob::level& l) {
            b.queue(l, [&](const hob::order& od) { b2.add(now - od.s); });
        });
        if (a1.n == 0) {  // degenerate band: a = mean age, the rest the standard deviations
            *o++ = 0.0;
            *o++ = sq(a1.var());
            *o++ = sq(a1w.var());
            *o++ = sq(b2.var());
            *o++ = sq(a1w.var());
            *o++ = sq(b2.var());
            return;
        }
        const double sd = sq(a1.var()), lo = a1.mean - sd, hi = a1.mean + sd;
        double ya = 0, ma = 0, oa = 0, yb = 0, mb = 0, ob = 0;
        auto count = [&](hob::side_t sd_, double& y, double& m, double& old) {
            b.levels(sd_, nlvl, [&](double, double, int, const hob::level& l) {
                b.queue(l, [&](const hob::order& od) {
                    const double age = now - od.s;
                    if (age < lo) y += 1;
                    else if (age > hi) old += 1;
                    else m += 1;
                });
            });
        };
        count(hob::ask, ya, ma, oa);
        count(hob::bid, yb, mb, ob);
        *o++ = imb(ya, yb);
        *o++ = imb(ma, mb);
        *o++ = imb(oa, ob);
        *o++ = sd;
        *o++ = sq(a1w.var());
        *o++ = sq(b2.var());
    }
};

struct zzag : family {
    std::vector<zzag_term> ts;
    zzag() {
        for (const auto& nm : outs::terms("zzag", "lvlId")) {
            zzag_term z;
            z.name = nm;
            const double l = rc((nm + ".lvlId").c_str());
            z.nlvl = std::isnan(l) || l <= 0 ? -1 : static_cast<int>(l);
            ts.push_back(z);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzag", "lvlId"))
            for (const char* x : {".a", ".b", ".c", ".d", ".e", ".f"}) o.push_back(nm + x);
        o.emplace_back("zzaa.a");  // ZZAA: a = resting-time sum of cancels, buy minus sell; b = cancel count, buy minus sell
        o.emplace_back("zzaa.b");
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        for (const auto& z : ts) z.out(o, tp.book, t);
        const bool on = t > 0;
        *o++ = on ? tp.book.cx_age[0] - tp.book.cx_age[1] : 0.0;
        *o++ = on ? tp.book.cx_cnt[0] - tp.book.cx_cnt[1] : 0.0;
        return o;
    }
};

}  // namespace eng
