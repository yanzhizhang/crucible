// ZZHI (docs/specs/ZZHI.md) and ZZPP (docs/specs/ZZPP.md): resting order sizes / counts in the first lvlId book levels
// against yesterday's same-bin profile (ZZVC / ZZQI samplerS, daytab.hpp). Both are computed at output time (slot 7 only).
// ZZHI's order size = remaining qty in shares (grade F samples: lots gave PM / 100). ZZPP read 2026-12-03: per-level int = lvlPlain
// level+0x10 order count (= hob level +0x20, copied at 0x8431c; live: 5 decrement sites), side A = asks (lvlPlain +0x10), F0..F5 =
// ZZQI ab, a, b, cd, c, d (ctor 0x1034ec..0x1036b5), a..c = cbrt; lvlId == 0 -> cbrt(F) only (0xffa75).
#pragma once

#include <algorithm>
#include <initializer_list>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

// An int histogram (size -> weight): weighted mean, and the weighted median (the two middles averaged as doubles).
struct int_hist {
    std::map<std::int32_t, std::int32_t> h;
    void add(std::int32_t x, std::int32_t w) { h[x] += w; }
    std::int64_t total() const {
        std::int64_t w = 0;
        for (const auto& [x, n] : h) w += n;
        return w;
    }
    double mean() const {
        double s = 0, w = 0;
        for (const auto& [x, n] : h) {
            s += static_cast<double>(x) * n;
            w += n;
        }
        return w > 0 ? s / w : 0.0;
    }
    double median() const {
        const std::int64_t w = total();
        if (w <= 0) return 0.0;
        const std::int64_t k1 = (w - 1) / 2, k2 = w / 2;  // 0-based positions of the middle one or two
        std::int32_t v1 = 0, v2 = 0;
        std::int64_t c = 0;
        bool got1 = false;
        for (const auto& [x, n] : h) {
            c += n;
            if (!got1 && c > k1) {
                v1 = x;
                got1 = true;
            }
            if (c > k2) {
                v2 = x;
                break;
            }
        }
        return (static_cast<double>(v1) + static_cast<double>(v2)) / 2.0;
    }
};

// The mean and the weighted median of a set of int sizes, as int_hist gives them, without sorting. Mean: int_hist adds
// value x count per distinct value in doubles; every product and partial sum is an integer below 2^53, so the sum is the
// exact integer total in any order -- an int64 sum converted once is the same double. Median: the two middle values of the
// sorted order, found by selection (nth_element, linear) instead of a full sort; it reorders v.
struct sorted_hist {
    std::vector<std::int32_t> v;
    double mean() const {
        std::int64_t s = 0;
        for (const std::int32_t x : v) s += x;
        return v.empty() ? 0.0 : static_cast<double>(s) / static_cast<double>(v.size());
    }
    double median() {
        const std::size_t w = v.size();
        if (w == 0) return 0.0;
        // the two middle sizes are averaged as doubles: an odd sum gives .5 (688183 1204: PM's median 257.5, an int division
        // 257). Only sizes that are not multiples of 2 show it, i.e. the STAR board's single-share orders.
        const std::size_t k2 = w / 2;  // the upper middle; the lower one is k2 itself (odd w) or the largest below it (even w)
        std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k2), v.end());
        const std::int32_t v2 = v[k2];
        const std::int32_t v1 = (w & 1) ? v2 : *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k2));
        return (static_cast<double>(v1) + static_cast<double>(v2)) / 2.0;
    }
};

// CRUCIBLE_ZZHI_DUMP: 1 = g..i whole-side sd (ZZVC cd c d) / j..l IQR, 2 = g..l lvlId-level sd / n, 3 = a..l wider-set sds; 0 = off
inline int zzhi_dump_mode() {
    static const int v = [] { const char* e = std::getenv("CRUCIBLE_ZZHI_DUMP"); return e && *e >= '1' && *e <= '3' ? *e - '0' : 0; }();
    return v;
}
inline bool zzhi_dump() { return zzhi_dump_mode() != 0; }

struct zzhi_term {
    std::string name;
    int nlvl = -1;
    void out(double*& o, const tape& tp, double t, const day_table* tv, const double* agg, const int* fi) const {
        if (!(t > 0)) {
            for (int i = 0; i < 12; ++i) *o++ = 0.0;
            return;
        }
        thread_local book_flat own;  // the row's flat book (hob.hpp), built here only when called outside mark_values
        if (!tp.flat.valid) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        thread_local sorted_hist s1, s2, s3;  // asks, bids, both; reused per thread
        // order size in shares, not lots (grade F samples: lots gave engine = PM / 100)
        auto take = [&](hob::side_t sd, sorted_hist& h) {
            h.v.clear();
            const auto& O = F.o[sd];
            for (std::uint32_t i = 0, e = F.end(sd, nlvl); i < e; ++i) h.v.push_back(static_cast<std::int32_t>(O[i].rem));
        };
        take(hob::ask, s1);
        take(hob::bid, s2);
        s3.v.assign(s1.v.begin(), s1.v.end());
        s3.v.insert(s3.v.end(), s2.v.begin(), s2.v.end());
        const double now = tab_seek("zzhi", tp.ev_lsod, tp.book.now_s);  // table seek on the local second (rec+0x18; exch breaks zzhi2 / zzpp2; daytab.hpp tab_seek)
        int k = 0;  // fi: the six field indices, looked up once per stock (zzhi::fields)
        auto f = [&](const char*) { const int fx = fi[k++]; return tv ? tv->at(tp.sid, fx, now) : qnan; };
        const double ab = f("ab"), a = f("a"), b = f("b"), ef = f("ef"), e = f("e"), ff = f("f");
        const double mb = s3.mean(), ma = s1.mean(), mbid = s2.mean();
        const double db = s3.median(), da = s1.median(), dbid = s2.median();
        if (zzhi_dump_mode() == 3) {  // ZZVC cd c d population probe, each both / asks / bids: a..c sd (ddof 0) over ALL resting
            // orders of the side, d..f sd over the first 2 x lvlId levels, g..i qty-weighted sd over the first lvlId levels, j..l n of a..c
            struct acc { double n = 0, s1 = 0, s2 = 0, s3 = 0; };
            auto add = [&](acc& a, hob::side_t sd, int nl) {
                const auto& O = F.o[sd];
                for (std::uint32_t i = 0, e = F.end(sd, nl); i < e; ++i) {
                    const double x = static_cast<double>(static_cast<std::int32_t>(O[i].rem));
                    a.n += 1, a.s1 += x, a.s2 += x * x, a.s3 += x * x * x;
                }
            };
            auto sd0 = [](const acc& a) { return a.n > 0 ? std::sqrt(std::max(0.0, a.s2 / a.n - (a.s1 / a.n) * (a.s1 / a.n))) : 0.0; };
            auto sdw = [](const acc& a) {  // weights = size: mean_w = s2 / s1, var_w = s3 / s1 - mean_w^2
                if (!(a.s1 > 0)) return 0.0;
                const double m = a.s2 / a.s1;
                return std::sqrt(std::max(0.0, a.s3 / a.s1 - m * m));
            };
            auto three = [&](int nl, auto fn, bool count) {
                acc as, bs;
                add(as, hob::ask, nl);
                add(bs, hob::bid, nl);
                const acc both{as.n + bs.n, as.s1 + bs.s1, as.s2 + bs.s2, as.s3 + bs.s3};
                for (const acc* a : std::initializer_list<const acc*>{&both, &as, &bs}) *o++ = count ? a->n : fn(*a);
            };
            const int deep = nlvl < 0 ? -1 : 2 * nlvl;
            three(-1, sd0, false);
            three(deep, sd0, false);
            three(nlvl, sdw, false);
            three(-1, sd0, true);
            return;
        }
        if (zzhi_dump()) {  // CRUCIBLE_ZZHI_DUMP: the raw mean / median sizes (ZZVC ab a b / ef e f), then sd and IQR (cd c d candidates)
            for (double x : {mb, ma, mbid, db, da, dbid}) *o++ = x;
            // columns g..l: sd of the sizes, then p75 - p25 (lower order statistics), each both / asks / bids
            auto sd = [](const sorted_hist& h) {
                const std::size_t n = h.v.size();
                if (n == 0) return 0.0;
                double m = 0, q = 0;
                for (auto x : h.v) m += x, q += static_cast<double>(x) * x;
                m /= static_cast<double>(n);
                return std::sqrt(std::max(0.0, q / static_cast<double>(n) - m * m));
            };
            auto iqr = [](const sorted_hist& h) {
                std::vector<std::int32_t> v(h.v.begin(), h.v.end());
                if (v.empty()) return 0.0;
                std::sort(v.begin(), v.end());
                const double n1 = static_cast<double>(v.size() - 1);
                return static_cast<double>(v[static_cast<std::size_t>(0.75 * n1)] - v[static_cast<std::size_t>(0.25 * n1)]);
            };
            if (zzhi_dump_mode() == 1) {  // g..i = ZZVC cd c d: sd (ddof 0) over ALL resting orders of the side (0930 grade r50 1.00 / .98 / 1.03)
                double n[2] = {0, 0}, m[2] = {0, 0}, q[2] = {0, 0};
                for (int sd2 = 0; sd2 < 2; ++sd2) {
                    const auto& O = F.o[sd2];
                    for (std::uint32_t i = 0, e = F.end(static_cast<hob::side_t>(sd2), -1); i < e; ++i) {
                        const double x = static_cast<double>(static_cast<std::int32_t>(O[i].rem));
                        n[sd2] += 1, m[sd2] += x, q[sd2] += x * x;
                    }
                }
                auto sdv = [](double nn, double mm, double qq) { return nn > 0 ? std::sqrt(std::max(0.0, qq / nn - (mm / nn) * (mm / nn))) : 0.0; };
                const int A = hob::ask, B = hob::bid;
                *o++ = sdv(n[A] + n[B], m[A] + m[B], q[A] + q[B]);
                *o++ = sdv(n[A], m[A], q[A]);
                *o++ = sdv(n[B], m[B], q[B]);
            } else {
                for (const sorted_hist* h : {&s3, &s1, &s2}) *o++ = sd(*h);
            }
            if (zzhi_dump_mode() == 2) {  // n per side, so ddof 1 = sd * sqrt(n / (n - 1)) can be derived
                for (const sorted_hist* h : {&s3, &s1, &s2}) *o++ = static_cast<double>(h->v.size());
                return;
            }
            for (const sorted_hist* h : {&s3, &s1, &s2}) *o++ = iqr(*h);
            return;
        }
        auto r = [](double num, double den) {
            if (den == 0 || std::isnan(den)) return 0.0;
            const double v = num / den;
            return std::isnan(v) ? v : std::clamp(v, -10.0, 10.0);
        };
        *o++ = r(mb, ab);
        *o++ = r(ma, a);
        *o++ = r(mbid, b);
        *o++ = r(db, ef);
        *o++ = r(da, e);
        *o++ = r(dbid, ff);
        *o++ = r(mb - ab, agg[0]);
        *o++ = r(ma - a, agg[1]);
        *o++ = r(mbid - b, agg[2]);
        *o++ = r(db - ef, agg[0]);
        *o++ = r(da - e, agg[1]);
        *o++ = r(dbid - ff, agg[2]);
    }
};

struct zzpp_term {
    std::string name;
    int nlvl = -1;
    void out(double*& o, const tape& tp, double t, const day_table* tq) const {
        if (!(t > 0)) {
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
            return;
        }
        double da = 0, db = 0;
        const int nl = (nlvl == 0 && zzhi_dump()) ? -1 : nlvl;  // the dump reads lvlId 0 as all levels
        tp.book.levels(hob::ask, nl, [&](double, double, int cnt, const hob::level&) { da += cnt; });
        tp.book.levels(hob::bid, nl, [&](double, double, int cnt, const hob::level&) { db += cnt; });
        const double now = tab_seek("zzhi", tp.ev_lsod, tp.book.now_s);  // table seek on the local second (rec+0x18; exch breaks zzhi2 / zzpp2; daytab.hpp tab_seek)
        double F[6];
        const char* nm[6] = {"ab", "a", "b", "cd", "c", "d"};
        for (int i = 0; i < 6; ++i) F[i] = tq ? tq->at(tp.sid, tq->field(nm[i]), now) : qnan;
        // 0xffa75 tests DWORD [0x110] (lvlId), je 0xfffb0: lvlId == 0 writes cbrt of each raw field and reads no book (grade N,
        // 603392 13:30:57: PM zzpp a / b / e = 20.885 / 21.096 / 17.986 ~ cbrt(ab / a / c)); it is not an empty-book test
        if (nlvl == 0 && !zzhi_dump()) {
            for (double x : F) *o++ = std::cbrt(x);
            return;
        }
        const double tt = da + db;
        auto q = [](double num, double den) { return den == 0 ? 0.0 : num / den; };
        if (zzhi_dump()) {  // CRUCIBLE_ZZHI_DUMP: the raw level order counts (ZZQI ab a b candidates), rest 0
            for (double x : {tt, da, db, 0.0, 0.0, 0.0}) *o++ = x;
            return;
        }
        // debug: CRUCIBLE_ZZPP_DBG=<sid> prints the parts per mark to stderr (counts and table fields; no cfg values)
        static const long dbg = [] { const char* e = std::getenv("CRUCIBLE_ZZPP_DBG"); return e ? std::atol(e) : -1L; }();
        if (dbg == tp.sid) {
            int nl[2] = {0, 0}, na[2] = {0, 0};
            tp.book.levels(hob::ask, nlvl, [&](double, double, int, const hob::level&) { ++nl[0]; });
            tp.book.levels(hob::bid, nlvl, [&](double, double, int, const hob::level&) { ++nl[1]; });
            tp.book.levels(hob::ask, -1, [&](double, double, int, const hob::level&) { ++na[0]; });
            tp.book.levels(hob::bid, -1, [&](double, double, int, const hob::level&) { ++na[1]; });
            std::fprintf(stderr, "ZZPPDBG %s t=%.3f lsod=%.3f capA=%d capB=%d DA=%.0f DB=%.0f F=%g,%g,%g,%g,%g,%g\n", name.c_str(), t, now,
                         nl[0] < na[0], nl[1] < na[1],
                         da, db, F[0], F[1], F[2], F[3], F[4], F[5]);
        }
        *o++ = std::cbrt(tt - F[0]);  // 0xffdb9 / 0xffddb / 0xffdf8: cbrt of the difference
        *o++ = std::cbrt(da - F[1]);
        *o++ = std::cbrt(db - F[2]);
        *o++ = q(tt - F[0], F[3]);
        *o++ = q(da - F[1], F[4]);
        *o++ = q(db - F[2], F[5]);
    }
};

struct zzhi : family {
    std::vector<zzhi_term> hi;
    std::vector<zzpp_term> pp;
    const day_table *tvc = nullptr, *tqi = nullptr;
    static int lvl(const std::string& nm) {
        const double l = rc((nm + ".lvlId").c_str());
        return std::isnan(l) || l <= 0 ? -1 : static_cast<int>(l);
    }
    zzhi() {
        tvc = find_table("ZZVC");
        tqi = find_table("ZZQI");
        for (const auto& nm : outs::terms("zzhi", "lvlId")) hi.push_back({nm, lvl(nm)});
        for (const auto& nm : outs::terms("zzpp", "lvlId")) {  // ZZPP keeps lvlId 0 (its cbrt(F) path); < 0 -> all levels
            const double l = rc((nm + ".lvlId").c_str());
            pp.push_back({nm, std::isnan(l) || l < 0 ? -1 : static_cast<int>(l)});
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzhi", "lvlId"))
            for (char c = 'a'; c <= 'l'; ++c) o.push_back(nm + "." + c);
        for (const auto& nm : outs::terms("zzpp", "lvlId"))
            for (char c = 'a'; c <= 'f'; ++c) o.push_back(nm + "." + c);
        return o;
    }
    // the whole-day mean of a ZZVC field over every row of yesterday's file (PM 0x1367b0); NaN for an absent stock
    static double day_mean(const day_table* t, std::int32_t sid, const char* nm) {
        if (!t) return qnan;
        const int f = t->field(nm);
        const auto it = t->v.find(sid);
        if (f < 0 || it == t->v.end()) return qnan;
        const std::size_t nf = t->fields.size(), nr = t->lab.size();
        double s = 0;
        for (std::size_t r = 0; r < nr; ++r) s += it->second[r * nf + static_cast<std::size_t>(f)];
        return nr ? s / static_cast<double>(nr) : qnan;
    }
    // per stock, computed on the first output call (the table and the sid never change after it): same values, once
    mutable bool cache_ok = false;
    mutable double agg_c[3] = {0, 0, 0};
    mutable int fidx[6] = {-1, -1, -1, -1, -1, -1};
    double* outputs(double* o, const tape& tp, double t) const {
        if (!cache_ok) {
            agg_c[0] = day_mean(tvc, tp.sid, "cd");
            agg_c[1] = day_mean(tvc, tp.sid, "c");
            agg_c[2] = day_mean(tvc, tp.sid, "d");
            const char* nm[6] = {"ab", "a", "b", "ef", "e", "f"};  // zzhi_term::out's f() calls, in its order
            for (int i = 0; i < 6; ++i) fidx[i] = tvc ? tvc->field(nm[i]) : -1;
            cache_ok = true;
        }
        const double* agg = agg_c;
        for (const auto& h : hi) h.out(o, tp, t, tvc, agg, fidx);
        for (const auto& p : pp) p.out(o, tp, t, tqi);
        return o;
    }
};

}  // namespace eng
