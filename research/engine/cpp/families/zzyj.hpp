// ZZYJ (docs/specs/ZZYJ.md) and ZZLK (docs/specs/ZZLK.md): resting orders of the first lvlId book levels bucketed by ORDER SIZE
// (remaining shares) against yesterday's ZZUG order-size table (ZZUG/<D>/samplerSS.nc, cube ZZUGSS: hi = m, lo = s).
// Computed at output time (slot 7). ZZYJ buckets: below rem < lo, inside lo <= rem <= hi, above rem > hi, with (lo, hi) =
// (s, m) from ZZUG for hl = 0 terms, and the live band (m1 - m2, m1 + m2) of slot 2's Emas of today's order-size mean /
// ssqrt(var) for hl > 0 terms.
// ZZYJ: age sums per bucket (age = now - order record time, both on the local wall clock), imbalance ask - bid.
// ZZLK: counts of resting orders with remaining shares > ZZUG 'm' (a size threshold), bid - ask (docs/specs/ZZLK.md).
// A stock missing from the table keeps its outputs at 0 (PM: slot 7 returns without writing). Without the table: 0 (the
// EMA band of ZZYJ slot 2 is not built).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzyj : family {
    struct term {
        std::string name;
        int nlvl = -1;
        double hl = 0;
        pm_ema e1, e2;  // slot 2's Emas of the running mean / ssqrt(var) of today's order sizes (hl > 0 terms)
    };
    std::vector<term> yj, lk;
    double rn = 0, rs = 0, rq = 0;  // slot 2: running stats of today's order sizes
    // probes, CRUCIBLE_ZZYJ = any of: prior (the size statistics start from one pseudo-observation of ZZUGSS `ab`, as ZZXT's
    // do -- this class's ctor reads `ab` too) lunch (no order stamped after 11:30:00 local in the morning: PM drops the one
    // order of 601727 with exchange 11:29:59.850 / local 11:30:00.108)
    bool k_prior = false, k_lunch = false, primed = false;
    int f_ab = -1;
    void on_order(const tape& tp, double t, double, double, double vol, double) {
        if (yj.empty() || tp.order_del || !(t > 0) || !(vol > 0) || !outs::in_window(tp.ev_lsod)) return;
        if (k_lunch && tp.ev_lsod > 41400.0 && tp.ev_lsod < 46799.99999) return;
        if (!primed) {
            primed = true;
            const double ab = k_prior && tug && f_ab >= 0 ? tug->at(tp.sid, f_ab, 0) : std::nan("");
            if (ab == ab) rn = 1, rs = ab, rq = ab * ab;
        }
        rn += 1; rs += vol; rq += vol * vol;
        const double mean = rs / rn, var = rq / rn - mean * mean, sd = std::copysign(std::sqrt(std::fabs(var)), var);
        for (auto& z : yj)
            if (z.hl > 0) { z.e1.update(t, mean); z.e2.update(t, sd); }
    }
    const day_table* tug = nullptr;
    int f_m = -1, f_s = -1;
    zzyj() {
        if ((tug = find_table("ZZUGSS"))) {
            f_m = tug->field("m");
            f_s = tug->field("s");
            f_ab = tug->field("ab");
        }
        if (const char* e = std::getenv("CRUCIBLE_ZZYJ")) {
            const std::string kn(e);
            k_prior = kn.find("prior") != std::string::npos;
            k_lunch = kn.find("lunch") != std::string::npos;
        }
        for (const auto& nm : outs::terms("zzyj", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str());
            const double h = rc((nm + ".hl").c_str());
            term tt{nm, std::isnan(l) || l < 0 ? -1 : static_cast<int>(l), std::isnan(h) ? 0.0 : h, {}, {}};
            tt.e1.half = tt.e2.half = tt.hl;
            yj.push_back(tt);  // ZZYJ: < 0 = all levels
        }
        for (const auto& nm : outs::terms("zzlk", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str());
            lk.push_back({nm, std::isnan(l) || l <= 0 ? -1 : static_cast<int>(l), 0.0, {}, {}});  // ZZLK: 0 = all levels
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzyj", "lvlId"))
            for (const char* x : {".a", ".b", ".c", ".d"}) o.push_back(nm + x);
        for (const auto& nm : outs::terms("zzlk", "lvlId")) o.push_back(nm);
        return o;
    }
    static double imb(double x, double y) { return (x + y) == 0 ? 0.0 : (x - y) / (x + y); }
    double* outputs(double* o, const tape& tp, double t) const {
        const double hi = tug ? tug->at(tp.sid, f_m, 0) : qnan, lo = tug ? tug->at(tp.sid, f_s, 0) : qnan;
        const bool band = !std::isnan(hi) && !std::isnan(lo) && t > 0;
        // order age = now - the order's time, both on the local wall clock (lunch included), back from the lunch-free trading
        // clock: ZZAG grade J samples (same field o+0x10)
        // CRUCIBLE_ZZYJ_AGE (default local; clamp = old): an order that arrived in the break (trading clock clamped at 7200) is aged from its true
        // local arrival (local) or its exchange stamp (exch), not from 11:30:00.000 (hob.hpp ord_wall)
        static const int age_mode = age_mode_of("CRUCIBLE_ZZYJ_AGE");
        auto wall_o = [&](const book_flat::ord& od) { return ord_wall(od, age_mode); };
        // now = the row's own local second since 09:30 (lunch included, no clamp): the lunch-clamped wall(t) held rows just after
        // 11:30 at 7200 (P1, 7 days: every zzyj*.a / .c halves or better, nothing worse; the exchange second is far worse)
        const double now = tp.ev_lsod - 34200.0;
        thread_local book_flat own;  // the row's flat book (hob.hpp), built here only when called outside mark_values
        if (!tp.flat.valid && band && (!yj.empty() || !lk.empty())) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        // Terms on the shared band (ZZUG's m -+ s) differ only in levels, so one walk per side fills per-level running sums of
        // (all, below, in, above); such a term reads them at its last level. Same additions in the same order as a walk per
        // term, so bit-identical. A term with its own live band (hl > 0 with weight) still walks. [side][4 * k + bucket]
        thread_local std::vector<double> cum[2];
        bool shared_ready = false;
        auto fill_shared = [&] {
            for (int sd = 0; sd < 2; ++sd) {
                const hob::side_t side = sd == 0 ? hob::ask : hob::bid;
                const auto& O = F.o[side];
                const auto& L = F.l[side];
                auto& c = cum[sd];
                c.assign(4 * L.size(), 0.0);
                double al = 0, bl = 0, in_ = 0, ab = 0;
                for (std::size_t k = 0; k < L.size(); ++k) {
                    for (std::uint32_t i = L[k].b; i < L[k].e; ++i) {
                        const auto& od = O[i];
                        const double age = now - wall_o(od);
                        al += age;
                        if (od.rem > hi) ab += age;  // by remaining shares against ZZUG m / s, not by price
                        else if (od.rem < lo) bl += age;
                        else in_ += age;
                    }
                    double* r = &c[4 * k];
                    r[0] = al; r[1] = bl; r[2] = in_; r[3] = ab;
                }
            }
            shared_ready = true;
        };
        for (const auto& z : yj) {
            // A live-band term (hl > 0) whose band has no weight yet writes 0 for all four outputs, the band-free "all" too:
            // PM's 09:30:00 row is 0 for zzyj.d / zzyj2.a where the band 0 -+ 0 gave the ages' imbalance (1208 / 1202 / 1210 / 1211:
            // 22-34 cells per day, one per stock). CRUCIBLE_ZZYJ_EMPTY0=0 restores the band 0 -+ 0 outputs
            static const bool yj_empty_out0 = [] { const char* e = std::getenv("CRUCIBLE_ZZYJ_EMPTY0"); return !(e && *e == '0'); }();
            if (!band || (yj_empty_out0 && z.hl > 0 && z.e1.w == 0)) {
                for (int i = 0; i < 4; ++i) *o++ = 0.0;
                continue;
            }
            double all[2] = {0, 0}, below[2] = {0, 0}, in[2] = {0, 0}, above[2] = {0, 0};  // [0] asks, [1] bids
            double bhi = hi, blo = lo;
            // A live-band term with no weight yet uses the band 0 -+ 0 (every order above), not ZZUG's (7 days: zzyj.c / 2.c open cells
            // fixed, nothing worse). CRUCIBLE_ZZYJ_EMPTY (or CRUCIBLE_EMPTY_STATS) = zugss restores the ZZUG band
            static const bool yj_empty_zero = [] {
                const char* e = std::getenv("CRUCIBLE_ZZYJ_EMPTY");
                if (!e) e = std::getenv("CRUCIBLE_EMPTY_STATS");
                return !(e && (std::string(e) == "zugss" || std::string(e) == "nan"));
            }();
            const bool own_band = z.hl > 0 && (z.e1.w != 0 || yj_empty_zero);
            if (own_band) {  // hl > 0: the live band m1 -+ m2 replaces ZZUG (no weight yet: ZZUG, unverified)
                const double m1 = z.e1.w != 0 ? z.e1.s / z.e1.w : 0.0, m2 = z.e2.w != 0 ? z.e2.s / z.e2.w : 0.0;
                bhi = m1 + m2;
                blo = m1 - m2;
            }
            if (!own_band) {
                if (!shared_ready) fill_shared();
                for (int sd = 0; sd < 2; ++sd) {
                    const std::size_t n = F.nlev(sd == 0 ? hob::ask : hob::bid, z.nlvl);
                    if (n == 0) continue;
                    const double* r = &cum[sd][4 * (n - 1)];
                    all[sd] = r[0];
                    below[sd] = r[1];
                    in[sd] = r[2];
                    above[sd] = r[3];
                }
            } else {
            // PERF, changes the last bits (docs/PERF.md "Left on the table"): all = count x now - sum(wall(t)), kept as the
            // book moves, makes this O(1) per row; the three buckets need size-sorted prefix sums. Today: one add per order.
            for (int sd = 0; sd < 2; ++sd) {
                const hob::side_t side = sd == 0 ? hob::ask : hob::bid;
                const auto& O = F.o[side];
                const auto& L = F.l[side];
                for (std::size_t k = 0, nk = F.nlev(side, z.nlvl); k < nk; ++k) {
                    for (std::uint32_t i = L[k].b; i < L[k].e; ++i) {
                        const auto& od = O[i];
                        const double age = now - wall_o(od);
                        all[sd] += age;
                        if (od.rem > bhi) above[sd] += age;  // by remaining shares against ZZUG m / s, not by price
                        else if (od.rem < blo) below[sd] += age;
                        else in[sd] += age;
                    }
                }
            }
            }
            // grade F samples (2026-12-03): PM = -engine at equal magnitude with (ask - bid) -> the imbalance is bid - ask
            *o++ = imb(all[1], all[0]);
            *o++ = imb(below[1], below[0]);
            *o++ = imb(in[1], in[0]);
            *o++ = imb(above[1], above[0]);
        }
        for (const auto& z : lk) {
            if (!band) {
                *o++ = 0.0;
                continue;
            }
            // ZZLK: resting orders whose remaining shares exceed ZZUG's m (a size threshold, not a price bound), counted per
            // side over the first lvlId levels; s takes no part
            double c[2] = {0, 0};  // [0] bids (side A), [1] asks
            for (int sd = 0; sd < 2; ++sd) {  // the flat book: the same orders hob::levels + hob::queue walk
                const hob::side_t side = sd == 0 ? hob::bid : hob::ask;
                const book_flat::ord* p = F.o[side].data();
                for (const book_flat::ord* const pe = p + F.end(side, z.nlvl); p != pe; ++p)
                    if (p->rem > hi) c[sd] += 1;
            }
            *o++ = imb(c[0], c[1]);
        }
        return o;
    }
};

}  // namespace eng
