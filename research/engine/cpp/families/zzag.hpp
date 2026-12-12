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
    // What every term of a row shares, computed once per row: the moments over every resting order (asks then bids, the
    // order each term used to walk them), and per level the cumulative (old, mid, young) counts against their band. Counts
    // are sums of 1.0, exact in any order, and the moments keep the walk order, so the outputs are bit-identical to a walk
    // per term.
    struct shared {
        bool done = false, banded = false;
        mom all, ak, bd;
        double lo = 0, hi = 0;
        // [side][3 * k + {0 old, 1 mid, 2 young}] = counts over levels 0..k; per-thread buffers, no allocation per row
        std::vector<double>* cum = buf();
        static std::vector<double>* buf() {
            thread_local std::vector<double> b[2];
            return b;
        }
        // CRUCIBLE_ZZAG_AGE (default local; clamp = old): break-time arrivals aged from their true local arrival / exchange stamp (hob.hpp ord_wall)
        static int age_mode() {
            static const int m = age_mode_of("CRUCIBLE_ZZAG_AGE");
            return m;
        }
        void moments(const book_flat& F, double now) {
            for (const auto& od : F.o[hob::ask]) {
                const double x = now - ord_wall(od, age_mode());
                all.add(x);
                ak.add(x);
            }
            for (const auto& od : F.o[hob::bid]) {
                const double x = now - ord_wall(od, age_mode());
                all.add(x);
                bd.add(x);
            }
            done = true;
        }
        void bands(const book_flat& F, double now1) {
            const double sd = ssq(all.var);
            lo = all.mean - sd;
            hi = all.mean + sd;
            for (int s_ = 0; s_ < 2; ++s_) {
                auto& c = cum[s_];
                const auto& O = F.o[s_];
                const auto& L = F.l[s_];
                c.assign(3 * L.size(), 0.0);
                double old = 0, mid = 0, y = 0;
                for (std::size_t k = 0; k < L.size(); ++k) {
                    for (std::uint32_t i = L[k].b; i < L[k].e; ++i) {
                        const double x = now1 - ord_wall(O[i], age_mode());
                        if (x > hi) old += 1.0;
                        else if (x < lo) y += 1.0;
                        else mid += 1.0;
                    }
                    c[3 * k] = old;
                    c[3 * k + 1] = mid;
                    c[3 * k + 2] = y;
                }
            }
            banded = true;
        }
        // counts over the first nlev levels of a side (0 levels = nothing)
        void counts(int s_, std::size_t nlev, double& old, double& mid, double& y) const {
            if (nlev == 0) { old = mid = y = 0; return; }
            const auto& c = cum[s_];
            old = c[3 * (nlev - 1)];
            mid = c[3 * (nlev - 1) + 1];
            y = c[3 * (nlev - 1) + 2];
        }
    };
    void out(double*& o, const hob& b, const book_flat& F, shared& sh, double t, double lsod, std::int32_t sid) const {
        // the band terms score from the 09:30:00-stamped row on (>=; 7 days: zzag.c misses 163-192 -> 0-4 per day, nothing else moved)
        if (!(t > 0) || (lvl != 0 && !(b.now_s >= 34200.0))) {  // slot 7: 0x132aa0(first arg) <= 0 -> memset 0 (unless BYTE [0x194])
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
            return;
        }
        // age = now - arrival on the local wall clock: the slot's raw time minus the order's raw time (o+0x10); 0x132aa0 only
        // gates. Both ends come back from the lunch-free clock (exact except arrivals inside the lunch break: none sent)
        // now = the row's own local second: the lunch-free clock is held at 11:30:00 for a row stamped a little after it, and
        // every age came out that much short (zzag2's misses sat on that row). Ages on the exchange clock, at either end,
        // put every zzag2 column at 0 exact; a zero gate on the row's exchange time moved nothing.
        // book+0x10 = ASKS (walked first), book+0x28 = BIDS: block 0x100 = both sides, 0x130 = asks, 0x160 = bids
        // PERF, changes the last bits (docs/PERF.md "Left on the table"): the age moments follow from count, sum(t) and
        // sum(t^2) kept as the book moves -- O(1) per row instead of one pass over every resting order.
        if (!sh.done) sh.moments(F, lsod - 34200.0);
        if (lvl == 0) {  // 0xc41c9: (mean, sd) of all / asks / bids
            *o++ = sh.all.mean; *o++ = ssq(sh.all.var);
            *o++ = sh.ak.mean;  *o++ = ssq(sh.ak.var);
            *o++ = sh.bd.mean;  *o++ = ssq(sh.bd.var);
            return;
        }
        // band on the both-sides moments; count the first lvl levels of each side (old: age > hi, young: age < lo); the
        // first time (the snapshot's exchange second) is what the band ages are measured to
        if (!sh.banded) sh.bands(F, b.now_s - 34200.0);
        double yb = 0, mb = 0, ob = 0, ya = 0, ma = 0, oa = 0;
        sh.counts(hob::ask, F.nlev(hob::ask, lvl < 0 ? -1 : lvl), oa, ma, ya);
        sh.counts(hob::bid, F.nlev(hob::bid, lvl < 0 ? -1 : lvl), ob, mb, yb);
        // 0xc40be..: out = (B - A) / (A + B) with A = book+0x10 (asks), B = book+0x28 (bids); old, mid, young order
        // trace: t local lvl lo hi | asks old mid young | bids old mid young | n mean sd of the both-sides block
        ptrace_().row("zzag", "band", sid, {t, lsod, static_cast<double>(lvl), sh.lo, sh.hi, oa, ma, ya, ob, mb, yb, sh.all.n, sh.all.mean, ssq(sh.all.var)});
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
        // the row's flat copy of the book (same orders, same order as levels + queue); built here when called outside a row
        thread_local book_flat own;
        if (!tp.flat.valid && !ts.empty()) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        zzag_term::shared sh;  // what the terms share, filled by the first term that needs it
        for (const auto& z : ts) z.out(o, tp.book, F, sh, t, tp.ev_lsod, tp.sid);
        const bool on = t > 0;
        *o++ = on ? tp.book.cx_age[0] - tp.book.cx_age[1] : 0.0;
        *o++ = on ? tp.book.cx_cnt[0] - tp.book.cx_cnt[1] : 0.0;
        return o;
    }
};

}  // namespace eng
