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

#include "variants.hpp"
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
    // Slot 7 takes TWO times: the second, captured by the two moment lambdas, is the row's local receive time; the first,
    // which goes to the clock gate and to the band loop's ages, is the snapshot's own EXCHANGE time. So on the band path
    // (lvlId != 0) the zero gate is on the exchange clock (0 on the 09:30:00 row) and the ages counted against the band are
    // exchange-now less the order's local arrival: shorter than the moments' ages by the snapshot's receive lag, against a
    // band built from the longer ones. zzag.a / .c exact .91 / .79 -> 1.000 on both days. PM quirk (PM_QUIRKS.md #23).
    // CRUCIBLE_ZZAG=one puts both on the local time (the earlier reading).
    static bool t1() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_ZZAG"); return !(e && std::string(e) == "one"); }();
        return v;
    }
    void out(double*& o, const hob& b, const book_flat& fl, double t, double lsod, std::int32_t sid) const {
        if (!(t > 0) || (t1() && lvl != 0 && !(b.now_s > 34200.0))) {  // slot 7: 0x132aa0(first arg) <= 0 -> memset 0 (unless BYTE [0x194])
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
        // now = the row's own local second: the lunch-free clock is held at 11:30:00 for a row stamped a little after it, and
        // every age came out that much short (zzag2's misses sat on that row). Ages on the exchange clock, at either end,
        // put every zzag2 column at 0 exact; a zero gate on the row's exchange time moved nothing.
        const double now = lsod - 34200.0;
        auto age = [&](const book_flat::ord& od) { return now - wall(od.t); };
        // book+0x10 = ASKS (walked first), book+0x28 = BIDS: block 0x100 = both sides, 0x130 = asks, 0x160 = bids
        // PERF, changes the last bits (docs/PERF.md "Left on the table"): the age moments follow from count, sum(t) and
        // sum(t^2) kept as the book moves -- O(1) per row instead of one pass over every resting order.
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
            const double now1 = b.now_s - 34200.0;  // the first time: the snapshot's exchange second
            for (std::uint32_t i = 0, e = F.end(s_, lvl < 0 ? -1 : lvl); i < e; ++i) {
                const double x = t1() ? now1 - wall(O[i].t) : age(O[i]);
                if (x > hi) old += 1.0;
                else if (x < lo) y += 1.0;
                else m += 1.0;
            }
        };
        count(hob::ask, ya, ma, oa);
        count(hob::bid, yb, mb, ob);
        // 0xc40be..: out = (B - A) / (A + B) with A = book+0x10 (asks), B = book+0x28 (bids); old, mid, young order
        // trace: t local lvl lo hi | asks old mid young | bids old mid young | n mean sd of the both-sides block
        ptrace_().row("zzag", "band", sid, {t, lsod, static_cast<double>(lvl), lo, hi, oa, ma, ya, ob, mb, yb, all.n, all.mean, sd});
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
        for (const auto& z : ts) z.out(o, tp.book, tp.row_flat(), t, tp.ev_lsod, tp.sid);
        const bool on = t > 0;
        *o++ = on ? tp.book.cx_age[0] - tp.book.cx_age[1] : 0.0;
        *o++ = on ? tp.book.cx_cnt[0] - tp.book.cx_cnt[1] : 0.0;
        return o;
    }
};

}  // namespace eng
