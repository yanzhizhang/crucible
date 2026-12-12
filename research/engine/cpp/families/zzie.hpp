// ZZIE (docs/specs/ZZIE.md) and ZZXC (docs/specs/ZZXC.md).
// ZZIE a / b / c: resting orders of the first lvlId levels bucketed by age against yesterday's ZZQI thresholds at the current
// minute (Lo = [0x118], Hi = [0x11c] = 'm'), (B - A) / (A + B) per bucket, A = bids (+0x10), B = asks; weight 1 per order, or
// the order's remaining qty when cfg <name>.ptb is 1 (zzie2..zzie5 have ptb). Lo = 's' (asm-confirmed). The age is on the
// LOCAL clock at both ends, in seconds of day: the row's local second less the order's local-receipt second (1203 / 1204:
// zzie.c exact .73 exchange - exchange, .89 local - exchange, .972 local - local; on the trading clock an order resting
// across lunch loses 90 minutes and pearson drops). The bucket edges < / <= make no difference. The thresholds are sought
// on the snapshot's EXCHANGE second (slot 7's first time), which takes the columns to 1.000.
// ZZXC a..f: per-interval trade counts / qty / amount by side since the previous output call, against yesterday's ZZXC q / n
// (F1 = q, F2 = n). The interval is computed and reset inside the output call, so it runs from scored row to scored row
// (1203 / 1204: zzxc.a / .b exact .9988 -> 1.0000). a = count difference, b = qty difference / q, c = amount imbalance,
// d = amount difference / n^2. Guessed (not model columns): e = (Ab - As) / F1, f = c.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"
#include "variants.hpp"

namespace eng {

struct zzie : family {
    // CRUCIBLE_ZZIE_AGE (or CRUCIBLE_BREAK_AGE; default local, neutral for zzie on 7 days): an order that arrived in the break is aged from its true local arrival /
    // exchange stamp, not 11:30:00 (hob.hpp ord_wall); otherwise lso(t) exactly as before (same rounding)
    static double ie_lso(const book_flat::ord& q) {
        static const int m = age_mode_of("CRUCIBLE_ZZIE_AGE");
        if (m && q.t >= 7200 && q.ls > 41400.0 && q.ls < 46800.0) return m == 1 ? q.ls : q.s;
        return q.t <= 7200 ? 34200 + q.t : 46800 + (q.t - 7200);
    }
    struct term {
        std::string name;
        int nlvl = -1;
        bool by_qty = false;
    };
    std::vector<term> ts;
    const day_table* tqi = nullptr;
    int f_lo = -1, f_hi = -1;
    // ZZXC
    bool xc_on = false;
    const day_table* txc = nullptr;
    int f_q = -1, f_n = -1;
    mutable double cb = 0, cs = 0, qb = 0, qs = 0, ab = 0, as = 0;  // per-interval
    mutable double xc_out[6] = {0, 0, 0, 0, 0, 0};
    // CRUCIBLE_ZZXC probe token "dseq": d divides by n twice instead of by n * n (the last digit)
    static bool xprobe(const char* tok) {
        static const std::string v = [] { const char* e = std::getenv("CRUCIBLE_ZZXC"); return std::string(e ? e : ""); }();
        return v.find(tok) != std::string::npos;
    }
    zzie() {
        if ((tqi = find_table("ZZQI"))) {
            f_lo = tqi->field("s");
            f_hi = tqi->field("m");
        }
        for (const auto& nm : outs::terms("zzie", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str()), w = rc((nm + ".ptb").c_str());
            ts.push_back({nm, std::isnan(l) || l <= 0 ? -1 : static_cast<int>(l), w == 1.0});
        }
        txc = find_table("ZZXC");
        xc_on = txc != nullptr && !std::isnan(rc("window.t_max"));
        if (txc) {
            f_q = txc->field("q");
            f_n = txc->field("n");
        }
    }
    // CRUCIBLE_ZZIE probe tokens: "swap" = side A is the bids (the loop below takes A = asks), "nogate" = no zeroing at t <= 0
    // (slot 7 has no open gate in the spec; PM is nonzero on the 09:30:00 row)
    static bool probe(const char* tok) {
        static const std::string v = [] { const char* e = std::getenv("CRUCIBLE_ZZIE"); return std::string(e ? e : ""); }();
        return v.find(tok) != std::string::npos;
    }
    static double imb(double a, double b) { return (a + b) == 0 ? 0.0 : (b - a) / (a + b); }
    void on_trade(const tape& tp, double, double, double amt, double side) {
        if (!xc_on || !(tp.trade_px > 0) || !std::isfinite(amt)) return;  // slot 3 has no time gate: the 09:25 auction match counts (relay, 0x128ef0)
        const double q = tp.trade_vol;  // rec+0x40 itself
        if (side > 0) {
            cb += 1;
            qb += q;
            ab += amt;
        } else if (side < 0) {
            cs += 1;
            qs += q;
            as += amt;
        }
    }
    // ZZXC's output call (scored rows only): compute against yesterday's q / n, then reset the interval
    void xc_call(const tape& tp, double t) const {
        if (!(t > 0)) {
            for (double& x : xc_out) x = 0.0;
            return;
        }
        const double sk = tab_seek("zzxc", tp.ev_lsod, tp.book.now_s), f1 = txc->at(tp.sid, f_q, sk), f2 = txc->at(tp.sid, f_n, sk);  // table seek on the exchange second (daytab.hpp tab_seek)
        auto dv = [](double a, double b) { return b == 0 ? 0.0 : a / b; };
        xc_out[0] = cb - cs;
        // b = the qty difference over F1 (exact). c = the AMOUNT imbalance (Ab - As) / (Ab + As): 1204 exact .47 -> .9999
        // against the qty imbalance, which is the same number to a float ulp while the interval trades at one price.
        xc_out[1] = dv(qb - qs, f1);
        xc_out[2] = dv(ab - as, ab + as);
        // d = the AMOUNT difference over n squared, n = F2 of the bar: PM's (Ab - As) / d is constant inside a table bar to
        // 2.5e-8 and equals n * n on every bar (three stocks, two days); the qty form's divisor moved 2-5 % from bar to bar.
        xc_out[3] = xprobe("dseq") ? dv(dv(ab - as, f2), f2) : dv(ab - as, f2 * f2);
        // trace: local row, the interval's counts / qty / amounts by side, F1 F2, outputs b c d
        ptrace_().row("zzxc", "out", tp.sid, {tp.ev_lsod, static_cast<double>(txc->row_at(tp.ev_lsod)), cb, cs, qb, qs, ab, as, f1, f2, xc_out[1], xc_out[2], xc_out[3]});
        xc_out[4] = dv(ab - as, f1);
        xc_out[5] = dv(ab - as, ab + as);
        cb = cs = qb = qs = ab = as = 0;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzie", "lvlId"))
            for (const char* x : {".a", ".b", ".c"}) o.push_back(nm + x);
        for (const char* x : {"zzxc.a", "zzxc.b", "zzxc.c", "zzxc.d", "zzxc.e", "zzxc.f"}) o.emplace_back(x);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (xc_on) xc_call(tp, t);
        // Slot 7's two times (as ZZAG): the FIRST, the snapshot's exchange second, goes straight into the ZZQI seeks (Lo, Hi);
        // the SECOND, the row's local receive second, is what the ages are measured to. Seeking the thresholds on the local
        // second read the next minute's row for a snapshot that arrives after a minute edge it was stamped before: zzie*.c
        // exact .972-.997 -> 1.000 on both days. Ages on the exchange second break them (.70).
        const double now = tp.ev_lsod, seek = tp.book.now_s;
        const double lo = tqi ? tqi->at(tp.sid, f_lo, seek) : qnan, hi = tqi ? tqi->at(tp.sid, f_hi, seek) : qnan;
        thread_local book_flat own;  // the row's flat book (hob.hpp), built here only when called outside mark_values
        if (!tp.flat.valid && !ts.empty()) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        // The terms differ only in levels and weight, so one walk per side fills per-level running sums of the three buckets,
        // by count and by qty; a term reads them at its last level. Each running sum is the same additions in the same order
        // a walk per term made, so the outputs are bit-identical. [side][6 * k + {young, mid, old} x {count, qty}]
        thread_local std::vector<double> cum[2];
        const bool open = (t > 0 || probe("nogate")) && !std::isnan(lo) && !std::isnan(hi);
        hob::side_t side_of[2];
        for (int sd = 0; sd < 2; ++sd) side_of[sd] = (sd == 0) != probe("swap") ? hob::ask : hob::bid;
        if (open && !ts.empty())
            for (int sd = 0; sd < 2; ++sd) {
                const auto& O = F.o[side_of[sd]];
                const auto& L = F.l[side_of[sd]];
                auto& c = cum[sd];
                c.assign(6 * L.size(), 0.0);
                double yn = 0, mn = 0, on = 0, yq = 0, mq = 0, oq = 0;
                for (std::size_t k = 0; k < L.size(); ++k) {
                    for (std::uint32_t i = L[k].b; i < L[k].e; ++i) {
                        const auto& q = O[i];
                        const double age = now - ie_lso(q);  // local second of day at both ends (lso; CRUCIBLE_ZZIE_AGE)
                        if (age < lo) yn += 1.0, yq += q.rem;
                        else if (age > hi) on += 1.0, oq += q.rem;
                        else mn += 1.0, mq += q.rem;
                    }
                    double* r = &c[6 * k];
                    r[0] = yn; r[1] = mn; r[2] = on; r[3] = yq; r[4] = mq; r[5] = oq;
                }
            }
        // CRUCIBLE_ZZIE_DUMP=1: per term, a / b / c = mean / median / sd of the resting orders' ages (s) in its first lvlId
        // levels, both sides, one per order (ZZQI candidates); 0 before the open
        // =2: a / b / c = p25 / p50 / p75 of the ages; =3: p10 / p90 / p95 (lower order statistic, no interpolation)
        static const int dump = [] { const char* e = std::getenv("CRUCIBLE_ZZIE_DUMP"); return e ? std::atoi(e) : 0; }();
        // =4 / 5 / 6: ZZQI's per-side fields: a / b / c = both sides / ASKS / BIDS (PM's table order, 97 scan 2026-12-12: mean3 of
        // these on zzie's levels gives ZZQI ab a b at ratio 1.0000, spearman .9998+) of the mean (4: ab a b), the sd (5: cd c d) or
        // a percentile (6: m = both sides' p90; CRUCIBLE_ZZIE_DUMP_Q = another percentile, for s) of the resting ages over the
        // term's first lvlId levels (local clock, as above)
        if (dump >= 4 && dump <= 6) {
            thread_local std::vector<double> ag[3];  // [0] both, [1] asks, [2] bids
            static const double q = [] { const char* e = std::getenv("CRUCIBLE_ZZIE_DUMP_Q"); return e && *e ? std::atof(e) / 100.0 : 0.9; }();
            // CRUCIBLE_ZZIE_DUMP_PIDX: the order statistic dump 6 takes, of n sorted ages: lower (default) = floor(q (n - 1)),
            // upper = ceil(q (n - 1)), rank = ceil(q n) - 1 (nearest rank), interp = linear between lower and upper,
            // floorn = floor(q n), round = round(q (n - 1))
            static const int pidx = [] {
                const char* e = std::getenv("CRUCIBLE_ZZIE_DUMP_PIDX");
                const std::string v(e ? e : "");
                return v == "upper" ? 1 : v == "rank" ? 2 : v == "interp" ? 3 : v == "floorn" ? 4 : v == "round" ? 5 : 0;
            }();
            for (const auto& z : ts) {
                for (auto& v : ag) v.clear();
                if (t > 0)
                    for (int k = 1; k <= 2; ++k) {
                        const hob::side_t sx = k == 1 ? hob::ask : hob::bid;
                        const auto& O = F.o[sx];
                        for (std::uint32_t i = 0, e = F.end(sx, z.nlvl); i < e; ++i) {
                            const double a = now - ie_lso(O[i]);
                            ag[k].push_back(a);
                            ag[0].push_back(a);
                        }
                    }
                for (auto& v : ag) {
                    const std::size_t n = v.size();
                    double r = 0;
                    if (n > 0 && dump == 6) {
                        std::sort(v.begin(), v.end());
                        const double h = q * static_cast<double>(n - 1);
                        const std::size_t lo = static_cast<std::size_t>(std::floor(h)), up = std::min(n - 1, static_cast<std::size_t>(std::ceil(h)));
                        if (pidx == 0) r = v[lo];
                        else if (pidx == 1) r = v[up];
                        else if (pidx == 2) r = v[std::min(n - 1, static_cast<std::size_t>(std::max(0.0, std::ceil(q * static_cast<double>(n)) - 1.0)))];
                        else if (pidx == 3) r = v[lo] + (h - static_cast<double>(lo)) * (v[up] - v[lo]);
                        else if (pidx == 4) r = v[std::min(n - 1, static_cast<std::size_t>(std::floor(q * static_cast<double>(n))))];
                        else r = v[std::min(n - 1, static_cast<std::size_t>(std::llround(h)))];
                    } else if (n > 0) {
                        double mu = 0, sq = 0;
                        for (double a : v) mu += a, sq += a * a;
                        mu /= static_cast<double>(n);
                        r = dump == 4 ? mu : std::sqrt(std::max(0.0, sq / static_cast<double>(n) - mu * mu));
                    }
                    *o++ = r;
                }
            }
            for (double x : xc_out) *o++ = xc_on ? x : 0.0;
            return o;
        }
        if (dump > 0) {
            thread_local std::vector<double> ages;
            for (const auto& z : ts) {
                ages.clear();
                if (t > 0)
                    for (int sd = 0; sd < 2; ++sd) {
                        const hob::side_t sx = sd == 0 ? hob::ask : hob::bid;
                        const auto& O = F.o[sx];
                        for (std::uint32_t i = 0, e = F.end(sx, z.nlvl); i < e; ++i) ages.push_back(now - ie_lso(O[i]));
                    }
                const std::size_t n = ages.size();
                if (dump >= 2) {
                    const double ps[2][3] = {{.25, .5, .75}, {.10, .90, .95}};
                    std::sort(ages.begin(), ages.end());
                    for (double p : ps[dump == 2 ? 0 : 1])
                        *o++ = n > 0 ? ages[static_cast<std::size_t>(p * static_cast<double>(n - 1))] : 0.0;
                    continue;
                }
                double mu = 0, sq = 0, md = 0;
                if (n > 0) {
                    for (double a : ages) mu += a, sq += a * a;
                    mu /= static_cast<double>(n);
                    std::nth_element(ages.begin(), ages.begin() + static_cast<std::ptrdiff_t>(n / 2), ages.end());
                    md = ages[n / 2];
                }
                *o++ = mu;
                *o++ = md;
                *o++ = n > 0 ? std::sqrt(std::max(0.0, sq / static_cast<double>(n) - mu * mu)) : 0.0;
            }
            for (double x : xc_out) *o++ = xc_on ? x : 0.0;
            return o;
        }
        for (const auto& z : ts) {
            if (!open) {
                for (int i = 0; i < 3; ++i) *o++ = 0.0;
                continue;
            }
            // PERF, changes the last bits when by_qty (docs/PERF.md "Left on the table"): orders of a level arrive in time
            // order, so the age buckets are two binary searches per level over prefix sums instead of a walk of every order.
            double y[2] = {0, 0}, m[2] = {0, 0}, od[2] = {0, 0};  // [0] A = bids, [1] B = asks
            for (int sd = 0; sd < 2; ++sd) {
                const std::size_t n = F.nlev(side_of[sd], z.nlvl);
                if (n == 0) continue;
                const double* r = &cum[sd][6 * (n - 1) + (z.by_qty ? 3 : 0)];
                y[sd] = r[0];
                m[sd] = r[1];
                od[sd] = r[2];
            }
            const bool a_empty = tp.book.bids.empty();  // an empty side-A vector: a = b = 0, c computed
            // the model column c is the YOUNG bucket (age < Lo), bid minus ask, and a the old one: PM's c follows the recent
            // order flow (1204: zzie.c pearson -.21 -> .998, zzie3.c .05 -> .999 against the old-bucket reading)
            *o++ = imb(od[0], od[1]);
            *o++ = a_empty ? 0.0 : imb(m[0], m[1]);
            *o++ = imb(y[0], y[1]);
        }
        for (double x : xc_out) *o++ = xc_on ? x : 0.0;
        return o;
    }
};

}  // namespace eng
