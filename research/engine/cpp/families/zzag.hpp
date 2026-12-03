// ZZAG (docs/specs/ZZAG.md) and ZZAA (docs/specs/ZZAA.md): order-age statistics of the order-level book (tape::book).
// ZZAG slot 7 read 2026-12-03 (0xc3c70, lambdas 0xc2a40 / 0xc2c00): lvlId 0 -> (mean, sd) of order age over both sides /
// bids / asks; else band counts (old, mid, young) as (ask - bid) / (ask + bid). Age on the local clock (as ZZYJ).
// Guessed: ZZAA's outputs are the all-day sums with buy as the "other" side.
#pragma once

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzag_term {
    std::string name;
    int lvl = -1;  // DWORD [0x190]: 0 -> the moments path; < 0 -> all levels (cmovs INT_MAX); > 0 -> the first lvl levels
    // one stat block (slot-7 lambdas 0xc2a40 / 0xc2c00, read 2026-12-03): no weight; mean' = (1 - 1/n) mean + x / n,
    // S2 += x^2, var = S2 / n - mean^2 (population)
    struct mom {
        double n = 0, mean = 0, s2 = 0, var = 0;
        void add(double x) {
            n += 1.0;
            const double r = 1.0 / n;
            mean = (1.0 - r) * mean + x * r;
            s2 += x * x;
            var = s2 / n - mean * mean;
        }
    };
    static double imb(double a, double b) { return (a == 0 && b == 0) ? 0.0 : (a - b) / (a + b); }
    // sign-preserving sqrt (0xc4326: andpd abs, sqrtsd, xorpd sign)
    static double ssq(double v) { return v < 0 ? -std::sqrt(-v) : std::sqrt(v); }
    void out(double*& o, const hob& b, double t) const {
        if (!(t > 0)) {  // slot 7: 0x132aa0(first arg) <= 0 -> memset 0 (unless BYTE [0x194])
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
            return;
        }
        // age clock: local on both ends (graded for ZZYJ 2026-12-03; same book and order-time field o+0x10)
        auto age = [&](const hob::order& od) { return t - od.t; };
        // book+0x10 = BIDS (walked first), book+0x28 = ASKS: block 0x100 = both sides, 0x130 = bids, 0x160 = asks
        mom all, bd, ak;
        b.levels(hob::bid, -1, [&](double, double, int, const hob::level& l) {
            b.queue(l, [&](const hob::order& od) { const double x = age(od); all.add(x); bd.add(x); });
        });
        b.levels(hob::ask, -1, [&](double, double, int, const hob::level& l) {
            b.queue(l, [&](const hob::order& od) { const double x = age(od); all.add(x); ak.add(x); });
        });
        if (lvl == 0) {  // 0xc41c9: (mean, sd) of all / bids / asks
            *o++ = all.mean; *o++ = ssq(all.var);
            *o++ = bd.mean;  *o++ = ssq(bd.var);
            *o++ = ak.mean;  *o++ = ssq(ak.var);
            return;
        }
        // band on the both-sides moments; count the first lvl levels of each side (old: age > hi, young: age < lo)
        const double sd = ssq(all.var), lo = all.mean - sd, hi = all.mean + sd;
        double yb = 0, mb = 0, ob = 0, ya = 0, ma = 0, oa = 0;
        auto count = [&](hob::side_t s_, double& y, double& m, double& old) {
            b.levels(s_, lvl < 0 ? -1 : lvl, [&](double, double, int, const hob::level& l) {
                b.queue(l, [&](const hob::order& od) {
                    const double x = age(od);
                    if (x > hi) old += 1.0;
                    else if (x < lo) y += 1.0;
                    else m += 1.0;
                });
            });
        };
        count(hob::bid, yb, mb, ob);
        count(hob::ask, ya, ma, oa);
        // 0xc40be..: out = (B - A) / (A + B) with A = book+0x10 (bids), B = book+0x28 (asks); old, mid, young order
        *o++ = imb(oa, ob);
        *o++ = imb(ma, mb);
        *o++ = imb(ya, yb);
        *o++ = 0.0;  // d..f are not written on this path (keep their initial 0)
        *o++ = 0.0;
        *o++ = 0.0;
    }
};

struct zzag : family {
    std::vector<zzag_term> ts;
    zzag() {
        for (const auto& nm : outs::terms("zzag", "lvlId")) {
            zzag_term z;
            z.name = nm;
            const double l = rc((nm + ".lvlId").c_str());
            z.lvl = std::isnan(l) ? -1 : (l < 0 ? -1 : static_cast<int>(l));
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
