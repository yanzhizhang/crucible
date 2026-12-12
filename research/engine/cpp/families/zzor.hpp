// ZZOR (docs/specs/ZZOR.md): running mean / sd of today's order SIZES (slot 2, per order record in session, size > 0;
// 0x135ec0: mean += (x - mean) / n, population var = sum x^2 / n - mean^2), then per book side the resting orders of the
// first lvlId levels counted by remaining shares (x < lo strict, lo <= x <= hi, x > hi; lo / hi = mean -+ sd); outputs
// (bids - asks) / (bids + asks): a = above hi, b = inside, c = below. Zero before the open.
// sd = sign(var) sqrt|var| (relay asm 2026-12-02): var < 0 inverts the band; var NaN (no order yet: 0 / 0) makes every order
// INSIDE, because x86's unordered compares make "p < lo" false and "p <= hi" true -- coded as !(p > hi).
// SH deletes are kept out of slot 2 (the relay's reading of the dispatcher: deletes go to slot 4; to confirm by the capture).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzor : family {
    struct term {
        std::string name;
        int nlvl = -1;
    };
    std::vector<term> ts;
    double n = 0, mean = 0, ssq = 0;
    zzor() {
        for (const auto& nm : outs::terms("zzor", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str());
            ts.push_back({nm, std::isnan(l) || l < 0 ? -1 : static_cast<int>(l)});
        }
    }
    // probe CRUCIBLE_ZZOR_GATE=<exch second of day>: the gate's start on the record's EXCHANGE second instead of the trading
    // clock (the end stays t <= t_max). At the 09:30:00 row PM's zzor.a / zzor2.a are nonzero where ours are 0 (no order counted
    // yet: NaN band), SH only (1204: 27 stocks; relay 2026-12-12).
    void on_order(const tape& tp, double t, double s, double, double vol, double) {
        static const double t_max = rc("window.t_max");
        static const double g0 = [] { const char* e = std::getenv("CRUCIBLE_ZZOR_GATE"); return e && *e ? std::atof(e) : -1.0; }();
        const bool start_ok = g0 >= 0 ? s >= g0 : t >= 0;
        if (ts.empty() || tp.order_del || !start_ok || !(t <= t_max) || !(vol > 0)) return;  // session gate, adds only
        n += 1;
        mean += (vol - mean) / n;
        ssq += vol * vol;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzor", "lvlId"))
            for (const char* x : {".a", ".b", ".c"}) o.push_back(nm + x);
        return o;
    }
    static double imb(double a, double b) { return (a + b) == 0 ? 0.0 : (b - a) / (a + b); }
    double* outputs(double* o, const tape& tp, double t) const {
        // With no order counted PM's stats are mean 0, var 0, so every resting order is "above" (7 days: every 09:30:00 cell of zzor.a /
        // zzor2.a fixed, nothing worse; this overrules the 2026-12-02 asm reading of a NaN band). CRUCIBLE_ZZOR_EMPTY=nan = the old 0 / 0
        static const bool empty_zero = [] {
            const char* e = std::getenv("CRUCIBLE_ZZOR_EMPTY");
            if (!e) e = std::getenv("CRUCIBLE_EMPTY_STATS");
            return !(e && std::string(e) == "nan");  // default zero: PM's 601788 1204 09:30:00 = float32(-20/37), the count imbalance
        }();
        const double var = (empty_zero && n == 0) ? 0.0 : ssq / n - mean * mean;
        const double sd = std::copysign(std::sqrt(std::fabs(var)), var);
        const double lo = mean - sd, hi = mean + sd;
        // the row's flat book (hob.hpp book_flat): the same orders hob::levels + hob::queue walk, without a hash lookup each
        thread_local book_flat own;
        if (!tp.flat.valid && !ts.empty() && t >= 0) own.build(tp.book);  // called outside mark_values
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        for (const auto& z : ts) {
            if (!(t >= 0)) {
                for (int i = 0; i < 3; ++i) *o++ = 0.0;
                continue;
            }
            double above[2] = {0, 0}, in[2] = {0, 0}, below[2] = {0, 0};  // [0] A = bids, [1] B = asks
            for (int sd2 = 0; sd2 < 2; ++sd2) {
                const hob::side_t sd3 = sd2 == 0 ? hob::bid : hob::ask;
                const book_flat::ord* p = F.o[sd3].data();
                for (const book_flat::ord* const pe = p + F.end(sd3, z.nlvl); p != pe; ++p) {
                    if (p->rem < lo) below[sd2] += 1;           // false when unordered (NaN band)
                    else if (!(p->rem > hi)) in[sd2] += 1;      // "x <= hi" with x86's unordered -> true
                    else above[sd2] += 1;
                }
            }
            *o++ = imb(above[1], above[0]);  // (bids - asks) / (bids + asks)
            *o++ = imb(in[1], in[0]);
            *o++ = imb(below[1], below[0]);
        }
        return o;
    }
};

}  // namespace eng
