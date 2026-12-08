// ZZXT (docs/specs/ZZXT.md + 723ec27: mode = lvlId): six terms zzxt, zzxt2..zzxt6, one output each.
// Slot 2 (new orders, size > 0, local session windows, t > 0): running mean / var of today's order SIZES (n, sum, ssq;
// var = ssq / n - mean^2, as ZZOR); Ema1.push(mean), Ema2.push(ssqrt(var)) (hl). m / s = the Ema means (raw stats when a
// weight is 0). Slot 7 (t <= 0 -> 0): lvlId != 0 -> CA / CB = resting orders of the first |lvlId| bid / ask levels
// (lvlId < 0 = all) with remaining shares > m + s, out = (CA - CB) / (CA + CB) (0 when both are 0); lvlId == 0 -> out =
// (mean - m) / cd with cd = ZZUG samplerSS 'cd' (0 when cd <= 0 / NaN): the best match so far, not exact (docs/specs/ZZXT.md).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"
#include "variants.hpp"

namespace eng {

struct zzxt : family {
    struct term {
        std::string name;
        int lvl = 0;
        pm_ema e1, e2;
    };
    std::vector<term> terms;
    double n = 0, sum = 0, ssq = 0, mean = std::nan(""), sd = std::nan("");
    const day_table* tug = nullptr;
    int fcd = -1, fab = -1;  // ZZUGSS cd and ab, row 0: the ctor reads both (PM's start-up trace)
    bool k_pre = false;
    bool k_prior = true, primed = false;
    int k0 = 0;
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzxt", "zzxt2", "zzxt3", "zzxt4", "zzxt5", "zzxt6"}) {
            const std::string s(nm);
            if (!std::isnan(rc((s + ".hl").c_str())) && !std::isnan(rc((s + ".lvlId").c_str()))) o.push_back(s);
        }
        return o;
    }
    zzxt() {
        if (const char* m = knob("CRUCIBLE_ZZXT")) k_pre = std::string(m) == "pre";
        if (const char* m = knob("CRUCIBLE_ZZXT_PRIOR")) k_prior = *m != '0';
        if (const char* m = knob("CRUCIBLE_ZZXT0")) k0 = std::string(m) == "sd" ? 1 : std::string(m) == "n1" ? 2 : std::string(m) == "half" ? 3 : std::string(m) == "ab" ? 4 : std::string(m) == "mab" ? 5 : std::string(m) == "dab" ? 6 : 0;
        for (const auto& s : names()) {
            term t;
            t.name = s;
            t.lvl = static_cast<int>(rc((s + ".lvlId").c_str()));
            t.e1.half = t.e2.half = rc((s + ".hl").c_str());
            terms.push_back(std::move(t));
        }
        if ((tug = find_table("ZZUGSS"))) fcd = tug->field("cd"), fab = tug->field("ab");
    }
    static double ssqrt(double v) { return std::copysign(std::sqrt(std::fabs(v)), v); }
    // The size statistics start from ONE pseudo-observation of the stock's ZZUGSS `ab` (yesterday's mean order size): n0 = 1,
    // sum0 = ab, ssq0 = ab^2. 002074 1204, PM's first call: n 10 = our 9 orders + 1, sum = 14300 + ab and ssq = 36730000 +
    // ab^2 to the last bit. CRUCIBLE_ZZXT_PRIOR=0 starts from nothing (the old form).
    void prime(const tape& tp) {
        if (primed) return;
        primed = true;
        if (!k_prior) return;
        const double ab = tug && fab >= 0 ? tug->at(tp.sid, fab, 0) : std::nan("");
        if (!(ab == ab)) return;
        n = 1;
        sum = ab;
        ssq = ab * ab;
        mean = sum / n;
        sd = ssqrt(ssq / n - mean * mean);
        // The two Emas start with the prior as ONE push of weight 1 at session time 0: the prior mean (ab) into the mean's
        // Ema, the prior sd (ZZUGSS cd) into the sd's -- not the 0 the one-point statistics give (probe, 000001 1204: PM's
        // weight and weighted sums reproduced to 1e-8 over the first 40 calls; without the push m is off by 1.5 % at the
        // first call and converges only by about 09:47, which was zzxt3's whole miss block). CRUCIBLE_ZZXT_EMA0=0: no push.
        static const bool ema0 = [] { const char* e = std::getenv("CRUCIBLE_ZZXT_EMA0"); return !(e && *e == '0'); }();
        if (ema0) {
            const double cd = fcd >= 0 ? tug->at(tp.sid, fcd, 0) : std::nan("");
            for (auto& x : terms) {
                x.e1.update(0.0, ab);
                if (cd == cd) x.e2.update(0.0, cd);
            }
        }
    }
    void on_order(const tape& tp, double t, double, double, double vol, double) {
        if (terms.empty() || tp.order_del || !(vol > 0)) return;
        prime(tp);
        const bool in = t >= 0 && outs::in_window(tp.ev_lsod);
        if (!in && !k_pre) return;
        n += 1;
        sum += vol;
        ssq += vol * vol;
        // PM keeps no sum: its running mean is m = m * (1 - a) + x * a with a = 1 / n, in doubles, in this order (probe, 000001
        // 1204: bit-equal on 167,102 of 167,102 updates; sum / n, m + (x - m) / n and five other forms miss by update 4). The
        // last-ulp drift against sum / n was 8 % of zzxt3's rows on every stock.
        const double a = 1.0 / n;
        mean = mean * (1.0 - a) + vol * a;
        const double var = ssq / n - mean * mean;
        sd = ssqrt(var);
        ptrace_().row("zzxt", "ord", tp.sid, {t, vol, n, sum, ssq, mean, sd});  // trace: t qty n sum ssq mean sd
        if (!in) return;  // CRUCIBLE_ZZXT=pre (probe): pre-open orders count in the running stats, the Emas still start at the open
        for (auto& x : terms) {
            x.e1.update(t, mean);
            x.e2.update(t, sd);
        }
    }
    static std::vector<std::string> out_names() { return names(); }
    double* outputs(double* o, const tape& tp, double t) const {
        for (const auto& x : terms) {
            if (!(t >= 0)) {
                *o++ = 0.0;
                continue;
            }
            const double m = x.e1.w != 0 ? x.e1.s / x.e1.w : mean, s = x.e2.w != 0 ? x.e2.s / x.e2.w : sd;
            if (x.lvl != 0) {
                const int nl = x.lvl < 0 ? -1 : x.lvl;
                const double hi = m + s;
                double c[2] = {0, 0};
                // the row's flat book (hob.hpp book_flat): the same orders hob::levels + hob::queue walk, without a hash lookup each
                thread_local book_flat own;
                if (!tp.flat.valid) own.build(tp.book);  // called outside mark_values: build it here (once per term, as before)
                const book_flat& F = tp.flat.valid ? tp.flat : own;
                for (int sd2 = 0; sd2 < 2; ++sd2) {
                    const hob::side_t sd3 = sd2 == 0 ? hob::bid : hob::ask;
                    const book_flat::ord* p = F.o[sd3].data();
                    for (const book_flat::ord* const pe = p + F.end(sd3, nl); p != pe; ++p)
                        if (p->rem > hi) c[sd2] += 1;
                }
                ptrace_().row(x.name.c_str(), "outl", tp.sid, {t, tp.ev_lsod, mean, sd, m, s, hi, c[0], c[1], n});  // trace: t local mean sd ema_mean ema_sd bound count_bid count_ask n_orders
                *o++ = (c[0] + c[1]) == 0 ? 0.0 : (c[0] - c[1]) / (c[0] + c[1]);
            } else {
                const double cd = tug ? tug->at(tp.sid, fcd, 0) : std::nan("");
                // probes, CRUCIBLE_ZZXT0: sd = over the sd Ema instead of cd; n1 = the running mean as sum / (n + 1); half = half
                // of the difference
                const double mu = k0 == 2 ? sum / (n + 1.0) : mean;
                const double ab = tug && fab >= 0 ? tug->at(tp.sid, fab, 0) : std::nan("");
                // more CRUCIBLE_ZZXT0 probes, from the ctor reading `ab` next to `cd`: ab = (mean - ab) / cd (today's running mean
                // order size against yesterday's); mab = (ema(mean) - ab) / cd; abm = (mean - ab) / cd less the ema's own offset
                const double v = k0 == 1 ? (mu - m) / s
                                 : k0 == 4 ? (mu - ab) / cd
                                 : k0 == 5 ? (m - ab) / cd
                                 : k0 == 6 ? (mu - m) / ab
                                           : (k0 == 3 ? 0.5 : 1.0) * (mu - m) / cd;
                ptrace_().row(x.name.c_str(), "out0", tp.sid, {t, mean, m, s, cd, v});  // trace: t mean ema_mean ema_sd cd out
                *o++ = (cd > 0 && std::isfinite(v)) ? v : 0.0;
            }
        }
        return o;
    }
};

template <>
struct variant_name<zzxt> {
    static constexpr const char* v = "zzxt";
};

}  // namespace eng
