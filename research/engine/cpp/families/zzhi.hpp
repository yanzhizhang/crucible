// ZZHI (docs/specs/ZZHI.md) and ZZPP (docs/specs/ZZPP.md): resting order sizes / counts in the first lvlId book levels
// against yesterday's same-bin profile (ZZVC / ZZQI samplerS, daytab.hpp). Both are computed at output time (slot 7 only).
// ZZHI's order size = remaining qty in shares (grade F samples: lots gave PM / 100). ZZPP read 2026-12-03: per-level int = lvlPlain
// level+0x10 order count, side A = asks (lvlPlain +0x10), F0..F5 = ZZQI ab, a, b, cd, c, d (ctor 0x1034ec..0x1036b5), a..c = cbrt.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

// An int histogram (size -> weight): weighted mean, and the weighted median in int arithmetic (two middles averaged).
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
        return static_cast<double>((v1 + v2) / 2);
    }
};

struct zzhi_term {
    std::string name;
    int nlvl = -1;
    void out(double*& o, const tape& tp, double t, const day_table* tv, const double* agg) const {
        if (!(t > 0)) {
            for (int i = 0; i < 12; ++i) *o++ = 0.0;
            return;
        }
        int_hist s1, s2, s3;  // asks, bids, both
        auto walk = [&](hob::side_t sd, int_hist& own) {
            tp.book.levels(sd, nlvl, [&](double, double, int, const hob::level& l) {
                std::map<std::int32_t, std::int32_t> lv;  // this level's (size in shares, number of orders)
                // order size in shares, not lots (grade F samples: lots gave engine = PM / 100)
                tp.book.queue(l, [&](const hob::order& od) { ++lv[static_cast<std::int32_t>(od.rem)]; });
                for (const auto& [x, w] : lv) {
                    own.add(x, w);
                    s3.add(x, w);
                }
            });
        };
        walk(hob::ask, s1);
        walk(hob::bid, s2);
        const double now = tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
        auto f = [&](const char* nm) { return tv ? tv->at(tp.sid, tv->field(nm), now) : qnan; };
        const double ab = f("ab"), a = f("a"), b = f("b"), ef = f("ef"), e = f("e"), ff = f("f");
        const double mb = s3.mean(), ma = s1.mean(), mbid = s2.mean();
        const double db = s3.median(), da = s1.median(), dbid = s2.median();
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
        // probe CRUCIBLE_ZZPP_W = cnt (default, decoded: lvlPlain level+0x10) | lots (level qty / 100) | shares (level qty)
        static const int wm = [] {
            const char* e = std::getenv("CRUCIBLE_ZZPP_W");
            const std::string s = e ? e : "cnt";
            return s == "lots" ? 1 : (s == "shares" ? 2 : 0);
        }();
        auto w = [](double qty, int cnt) { return wm == 1 ? qty / 100.0 : (wm == 2 ? qty : static_cast<double>(cnt)); };
        double da = 0, db = 0, qa = 0, qb = 0;
        tp.book.levels(hob::ask, nlvl, [&](double, double qty, int cnt, const hob::level&) { da += w(qty, cnt); qa += qty / 100.0; });
        tp.book.levels(hob::bid, nlvl, [&](double, double qty, int cnt, const hob::level&) { db += w(qty, cnt); qb += qty / 100.0; });
        const double now = tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
        double F[6];
        const char* nm[6] = {"ab", "a", "b", "cd", "c", "d"};
        for (int i = 0; i < 6; ++i) F[i] = tq ? tq->at(tp.sid, tq->field(nm[i]), now) : qnan;
        if (tp.book.bids.empty() && tp.book.asks.empty()) {  // empty book (0xfffb0): cbrt of each raw field
            for (double x : F) *o++ = std::cbrt(x);
            return;
        }
        const double tt = da + db;
        auto q = [](double num, double den) { return den == 0 ? 0.0 : num / den; };
        // debug: CRUCIBLE_ZZPP_DBG=<sid> prints the parts per mark to stderr (counts and table fields; no cfg values)
        static const long dbg = [] { const char* e = std::getenv("CRUCIBLE_ZZPP_DBG"); return e ? std::atol(e) : -1L; }();
        if (dbg == tp.sid) {
            int nl[2] = {0, 0}, na[2] = {0, 0};
            tp.book.levels(hob::ask, nlvl, [&](double, double, int, const hob::level&) { ++nl[0]; });
            tp.book.levels(hob::bid, nlvl, [&](double, double, int, const hob::level&) { ++nl[1]; });
            tp.book.levels(hob::ask, -1, [&](double, double, int, const hob::level&) { ++na[0]; });
            tp.book.levels(hob::bid, -1, [&](double, double, int, const hob::level&) { ++na[1]; });
            std::fprintf(stderr, "ZZPPDBG %s t=%.3f lsod=%.3f capA=%d capB=%d DA=%.0f DB=%.0f QA=%.0f QB=%.0f F=%g,%g,%g,%g,%g,%g\n", name.c_str(), t,
                         now, nl[0] < na[0], nl[1] < na[1],
                         da, db, qa, qb, F[0], F[1], F[2], F[3], F[4], F[5]);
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
        for (const auto& nm : outs::terms("zzpp", "lvlId")) pp.push_back({nm, lvl(nm)});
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
    double* outputs(double* o, const tape& tp, double t) const {
        const double agg[3] = {day_mean(tvc, tp.sid, "cd"), day_mean(tvc, tp.sid, "c"), day_mean(tvc, tp.sid, "d")};
        for (const auto& h : hi) h.out(o, tp, t, tvc, agg);
        for (const auto& p : pp) p.out(o, tp, t, tqi);
        return o;
    }
};

}  // namespace eng
