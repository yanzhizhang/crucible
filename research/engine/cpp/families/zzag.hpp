// ZZAG (docs/specs/ZZAG.md) and ZZAA (docs/specs/ZZAA.md): order-age statistics of the order-level book (tape::book).
// ZZAG slot 7 read 2026-12-03 (0xc3c70, lambdas 0xc2a40 / 0xc2c00): lvlId 0 -> (mean, sd) of order age over both sides /
// asks / bids; else band counts (old, mid, young) as (bid - ask) / (ask + bid). Age = local WALL seconds (lunch included).
// Grade J samples (2026-12-03): PM c = engine e and PM e = engine c (sid 301165: 2555.33 / 2663.41) -> book+0x10 = ASKS here
// (lvlPlain convention, ZZOW.md); afternoon PM ages exceed the lunch-free ones by up to 5400 s (600066 14:21:55: 12189 vs 8395).
// Guessed: ZZAA's outputs are the all-day sums with buy as the "other" side.
#pragma once

#include <cstdlib>
#include <string>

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
    // CRUCIBLE_ZZAG probe tokens: "lsod" = now is the row's own local second (the lunch-free clock holds 11:30:00 for a row
    // stamped a little after it: ages 0.2 s short on that row); "exch" = ages on the exchange clock at both ends; "mix" =
    // local now less the order's exchange second; "xgate" = the zero gate on the row's EXCHANGE clock (PM is 0 on the
    // 09:30:00 row, which the local clock puts after the open)
    static bool probe(const char* tok) {
        static const std::string v = [] { const char* e = std::getenv("CRUCIBLE_ZZAG"); return std::string(e ? e : ""); }();
        return v.find(tok) != std::string::npos;
    }
    void out(double*& o, const hob& b, const book_flat& fl, double t, double lsod) const {
        if (!(t > 0) || (probe("xgate") && !(b.now_s > 34200.0))) {  // slot 7: 0x132aa0(first arg) <= 0 -> memset 0 (unless BYTE [0x194])
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
            return;
        }
        // the row's flat copy of the book (same orders, same order as levels + queue); built here when called outside a row
        thread_local book_flat own;
        if (!fl.valid) own.build(b);
        const book_flat& F = fl.valid ? fl : own;
        // age = now - arrival on the local wall clock: the slot's raw time minus the order's raw time (o+0x10); 0x132aa0 only
        // gates. Both ends come back from the lunch-free clock (exact except arrivals inside the lunch break: none sent)
        auto wall = [](double x) { return x <= 7200 ? x : x + 5400; };
        const double now = probe("lsod") || probe("mix") ? lsod - 34200.0 : wall(t);
        const bool ex = probe("exch"), mix = probe("mix");
        auto age = [&](const book_flat::ord& od) { return ex ? b.now_s - od.s : mix ? lsod - od.s : now - wall(od.t); };
        // book+0x10 = ASKS (walked first), book+0x28 = BIDS: block 0x100 = both sides, 0x130 = asks, 0x160 = bids
        mom all, ak, bd;
        for (const auto& od : F.o[hob::ask]) {
            const double x = age(od);
            all.add(x);
            ak.add(x);
        }
        for (const auto& od : F.o[hob::bid]) {
            const double x = age(od);
            all.add(x);
            bd.add(x);
        }
        if (lvl == 0) {  // 0xc41c9: (mean, sd) of all / asks / bids
            *o++ = all.mean; *o++ = ssq(all.var);
            *o++ = ak.mean;  *o++ = ssq(ak.var);
            *o++ = bd.mean;  *o++ = ssq(bd.var);
            return;
        }
        // band on the both-sides moments; count the first lvl levels of each side (old: age > hi, young: age < lo)
        const double sd = ssq(all.var), lo = all.mean - sd, hi = all.mean + sd;
        double yb = 0, mb = 0, ob = 0, ya = 0, ma = 0, oa = 0;
        auto count = [&](hob::side_t s_, double& y, double& m, double& old) {
            const auto& O = F.o[s_];
            for (std::uint32_t i = 0, e = F.end(s_, lvl < 0 ? -1 : lvl); i < e; ++i) {
                const double x = age(O[i]);
                if (x > hi) old += 1.0;
                else if (x < lo) y += 1.0;
                else m += 1.0;
            }
        };
        count(hob::ask, ya, ma, oa);
        count(hob::bid, yb, mb, ob);
        // 0xc40be..: out = (B - A) / (A + B) with A = book+0x10 (asks), B = book+0x28 (bids); old, mid, young order
        *o++ = imb(ob, oa);
        *o++ = imb(mb, ma);
        *o++ = imb(yb, ya);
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
        for (const auto& z : ts) z.out(o, tp.book, tp.flat, t, tp.ev_lsod);
        const bool on = t > 0;
        *o++ = on ? tp.book.cx_age[0] - tp.book.cx_age[1] : 0.0;
        *o++ = on ? tp.book.cx_cnt[0] - tp.book.cx_cnt[1] : 0.0;
        return o;
    }
};

}  // namespace eng
