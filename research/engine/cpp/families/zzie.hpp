// ZZIE (docs/specs/ZZIE.md) and ZZXC (docs/specs/ZZXC.md).
// ZZIE a / b / c: resting orders of the first lvlId levels bucketed by age against yesterday's ZZQI thresholds at the current
// minute (Lo = [0x118], Hi = [0x11c] = 'm'), (B - A) / (A + B) per bucket, A = bids (+0x10), B = asks; weight 1 per order, or
// the order's remaining qty when cfg <name>.ptb is 1 (zzie2..zzie5 have ptb). Lo = 's' (asm-confirmed). Guessed: ages in exchange seconds.
// ZZXC a..f: per-interval trade counts / qty / amount by side since the previous output call, against yesterday's ZZXC q / n
// (F1 = q, F2 = n). PM resets the interval inside its output call; here the call happens on every snapshot of the scored-row
// window (as ZZJX) and the outputs are cached. Guessed: e = (Ab - As) / F1.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzie : family {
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
    // CRUCIBLE_ZZXC probe tokens: "out" = the interval is computed and reset in the output call itself, so only on SCORED rows
    // (a snapshot that is not scored leaves the interval open); "gate0" = computed from clock 0 (the first row carries the
    // interval since the start, the auction match included); "exch" = the table is sought on the exchange second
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
    // ZZXC's output call on a scored-window snapshot: compute against yesterday's q / n, cache, reset the interval
    void on_snap(const tape& tp, double t, double s, double, double) {
        if (!xc_on || xprobe("out") || !(s >= 34200 && s < 53820 && !(s > 41400 && s < 46800))) return;
        xc_call(tp, t);
    }
    void xc_call(const tape& tp, double t) const {
        if (!(xprobe("gate0") ? t >= 0 : t > 0)) {
            for (double& x : xc_out) x = 0.0;
            return;
        }
        const double sk = xprobe("exch") ? tp.book.now_s : tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
        const double f1 = txc->at(tp.sid, f_q, sk), f2 = txc->at(tp.sid, f_n, sk);
        auto dv = [](double a, double b) { return b == 0 ? 0.0 : a / b; };
        xc_out[0] = cb - cs;
        // output order from the fingerprint of PM's columns (1204): PM's b has the quantiles, memory and event response of
        // (qb - qs) / F1 to four digits; PM's c is a bounded qty ratio (not small counts); PM's d = b / F2 up to one
        // universal constant: (PM d / PM b) x F2 has a cross-stock sd of log of .05 and a within-day cv of .02
        xc_out[1] = dv(qb - qs, f1);
        xc_out[2] = dv(qb - qs, qb + qs);
        xc_out[3] = dv(dv(qb - qs, f1), f2);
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
        if (xc_on && xprobe("out")) xc_call(tp, t);
        // CRUCIBLE_ZZIE probe tokens for the age buckets: "local" = ages on the local clock; "le" = age <= Lo is young; "ge" =
        // age >= Hi is old; "whole" = ages in whole seconds (floor)
        const double now = probe("local") ? tp.ev_lsod : tp.book.now_s, seek = tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
        const double lo = tqi ? tqi->at(tp.sid, f_lo, seek) : qnan, hi = tqi ? tqi->at(tp.sid, f_hi, seek) : qnan;
        thread_local book_flat own;  // the row's flat book (hob.hpp), built here only when called outside mark_values
        if (!tp.flat.valid && !ts.empty()) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        for (const auto& z : ts) {
            if ((!(t > 0) && !probe("nogate")) || std::isnan(lo) || std::isnan(hi)) {
                for (int i = 0; i < 3; ++i) *o++ = 0.0;
                continue;
            }
            double y[2] = {0, 0}, m[2] = {0, 0}, od[2] = {0, 0};  // [0] A = bids, [1] B = asks
            for (int sd = 0; sd < 2; ++sd) {
                const hob::side_t side = (sd == 0) != probe("swap") ? hob::ask : hob::bid;
                const auto& O = F.o[side];
                for (std::uint32_t i = 0, e = F.end(side, z.nlvl); i < e; ++i) {
                    const auto& q = O[i];
                    const double age = probe("whole") ? std::floor(now - q.s) : now - q.s, wgt = z.by_qty ? q.rem : 1.0;
                    if (probe("le") ? age <= lo : age < lo) y[sd] += wgt;
                    else if (probe("ge") ? age >= hi : age > hi) od[sd] += wgt;
                    else m[sd] += wgt;
                }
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
