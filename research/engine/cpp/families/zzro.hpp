// ZZRO (docs/specs/ZZRO.md): a depth micro-price D over the order book's first lvlId levels against the best-level mid P.
// Terms come from the private constants: <name>.hl and <name>.lvlId (negative = all levels); a term without .hl is skipped.
// Guessed: the level field order (f0 = qty, f1 = price: the reading that makes D a size-weighted micro-price; spec open 1).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

// CRUCIBLE_ONE_SIDE (variants.hpp one_side_mode): what the term does on a one-sided book.
struct zzro_term {
    std::string name;
    int nlvl = -1;
    pm_ema ep, ed, er;  // Ema@0x110 (P), @0x140 (D), @0x170 (log-change of D)
    double p = qnan, prev_d = 0;
    double n = 0, mean = 0, ssq = 0;  // running stats S@0x1b8 of the log-changes (population variance)
    mutable double held[6] = {0, 0, 0, 0, 0, 0};  // CRUCIBLE_ONE_SIDE=2: the outputs of the last two-sided row

    // D = (SA * MB + SB * MA) / (SA + SB): each side's size-weighted price, weighted by the other side's size.
    double depth(const hob& b) const {
        double s[2] = {0, 0}, pq[2] = {0, 0};
        for (int sd = 0; sd < 2; ++sd)
            b.levels(static_cast<hob::side_t>(sd), nlvl, [&](double px, double qty, int, const hob::level&) {
                if (qty > 0) {
                    s[sd] += qty;
                    pq[sd] += px * qty;
                }
            });
        if (s[0] + s[1] == 0) return 0.0;
        // one side empty (a stock at its limit): no depth price. PM's c holds its value through such a minute while the engine's
        // Ema of D collapsed (zzro2.c went to -6.5 on one stock, the whole of its pearson .09)
        if (!(s[0] > 0) || !(s[1] > 0)) return qnan;
        const double m0 = s[0] > 0 ? pq[0] / s[0] : 0.0, m1 = s[1] > 0 ? pq[1] / s[1] : 0.0;
        return (s[1] * m0 + s[0] * m1) / (s[0] + s[1]);
    }
    void snap(const tape& tp, double t) {
        const double d = depth(tp.book);
        // one side empty: no push at all, P's Ema included, and P itself stays the last two-sided mid (603893 1208: with P
        // moved to the bid alone, a and c sat log(mid / bid) = -.00218 below PM's frozen values)
        if (one_side_mode() == 1 && std::isnan(d)) return;
        double np = outs::mid_of(tp);
        if (!std::isnan(np)) p = np;  // kept when invalid
        ptrace_().row(name.c_str(), "snap", tp.sid, {t, tp.ev_lsod, p, d, prev_d});  // trace: t local P D previous-D, per snapshot
        ep.update(t, p);
        ed.update(t, d);
        if (std::isnan(d)) return;  // nothing is pushed and the previous D is kept
        if (prev_d != 0) {
            const double r = std::log(d / prev_d);
            er.update(t, r);
            n += 1;
            mean += (r - mean) / n;
            ssq += r * r;
        }
        prev_d = d;
    }
    static double fin(double x) { return std::isfinite(x) ? x : 0.0; }
    static double lg(double a, double b) { return (b == 0 || a == 0 || std::isnan(a) || std::isnan(b)) ? 0.0 : fin(std::log(a / b)); }
    void out(double*& o, const tape& tp, double t) const {
        if (!(t > 0)) {
            for (int i = 0; i < 6; ++i) *o++ = 0.0;
            return;
        }
        double d = depth(tp.book);
        if (one_side_mode() == 2 && std::isnan(d)) {
            for (double x : held) *o++ = x;
            return;
        }
        double* const o0 = o;
        const bool two_sided = !std::isnan(d);
        if (one_side_mode() == 1 && std::isnan(d) && prev_d != 0) d = prev_d;  // the depth price of the last two-sided snapshot
        const double ea = ep.w != 0 ? ep.s / ep.w : 0.0, eb = ed.w != 0 ? ed.s / ed.w : 0.0;
        *o++ = lg(d, p);
        *o++ = lg(d, ea);
        *o++ = lg(eb, p);
        *o++ = lg(eb, ea);
        *o++ = er.w != 0 ? fin(er.s / er.w) : 0.0;
        const double var = n > 0 ? ssq / n - mean * mean : 0.0;
        *o++ = fin(std::copysign(std::sqrt(std::fabs(var)), var));
        if (two_sided)
            for (int i = 0; i < 6; ++i) held[i] = o0[i];
    }
};

struct zzro : family {
    std::vector<zzro_term> ts;
    zzro() {
        for (const auto& nm : outs::terms("zzro", "hl")) {
            zzro_term z;
            z.name = nm;
            z.ep.half = z.ed.half = z.er.half = rc((nm + ".hl").c_str());
            const double l = rc((nm + ".lvlId").c_str());
            z.nlvl = std::isnan(l) || l < 0 ? -1 : static_cast<int>(l);
            ts.push_back(z);
        }
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!outs::in_window(lsod) || !(t > 0)) return;
        for (auto& z : ts) z.snap(tp, t);
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzro", "hl"))
            for (const char* x : {".a", ".b", ".c", ".d", ".e", ".f"}) o.push_back(nm + x);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        for (const auto& z : ts) z.out(o, tp, t);
        return o;
    }
};

}  // namespace eng
