// ZZIE (docs/specs/ZZIE.md) and ZZXC (docs/specs/ZZXC.md).
// ZZIE a / b / c: resting orders of the first lvlId levels bucketed by age against yesterday's ZZQI thresholds at the current
// minute (Lo = [0x118], Hi = [0x11c] = 'm'), (B - A) / (A + B) per bucket, A = bids (+0x10), B = asks; weight 1 per order, or
// the order's remaining qty when cfg <name>.ptb is 1 (zzie2..zzie5 have ptb). Lo = 's' (asm-confirmed). The age is the row's
// LOCAL second of day less the order's exchange second (1203 / 1204: zzie.c exact .73 -> .89 against exchange - exchange;
// the bucket edges < / <= make no difference). Open: the order's own time (CRUCIBLE_ZZIE token "tt").
// ZZXC a..f: per-interval trade counts / qty / amount by side since the previous output call, against yesterday's ZZXC q / n
// (F1 = q, F2 = n). The interval is computed and reset inside the output call, so it runs from scored row to scored row
// (1203 / 1204: zzxc.a / .b exact .9988 -> 1.0000). Guessed: e = (Ab - As) / F1.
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
    // CRUCIBLE_ZZXC probe tokens. c is PM's value to within one float ulp on most rows (a single-precision step somewhere):
    // "camt" = c from the amounts; "camtf" = from amounts summed as floats; "cf1" = float(qb / tot) - float(qs / tot);
    // "cf2" = 2 float(qb / tot) - 1; "cf3" = 1 - 2 float(qs / tot). d differs per row by about 2 %: "dprev" / "dnext" = F2
    // from the row before / after the seek's; "d1prev" / "d1next" = the same for F1 inside d; "dday" = F2's day mean
    static bool xprobe(const char* tok) {
        static const std::string v = [] { const char* e = std::getenv("CRUCIBLE_ZZXC"); return std::string(e ? e : ""); }();
        return v.find(tok) != std::string::npos;
    }
    mutable float fab = 0, fas = 0;  // the interval's buy / sell amount summed in single precision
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
        (side > 0 ? fab : fas) += static_cast<float>(amt);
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
        const double f1 = txc->at(tp.sid, f_q, tp.ev_lsod), f2 = txc->at(tp.sid, f_n, tp.ev_lsod);  // table seek on the local second (rec+0x18; TABLES.md)
        auto dv = [](double a, double b) { return b == 0 ? 0.0 : a / b; };
        xc_out[0] = cb - cs;
        // output order from the fingerprint of PM's columns (1204): PM's b has the quantiles, memory and event response of
        // (qb - qs) / F1 to four digits; PM's c is a bounded qty ratio (not small counts); PM's d = b / F2 up to one
        // universal constant: (PM d / PM b) x F2 has a cross-stock sd of log of .05 and a within-day cv of .02
        xc_out[1] = dv(qb - qs, f1);
        const double tot = qb + qs;
        const float fb = tot != 0 ? static_cast<float>(qb / tot) : 0.0f, fs = tot != 0 ? static_cast<float>(qs / tot) : 0.0f;
        xc_out[2] = xprobe("camtf") ? static_cast<double>((fab + fas) != 0 ? (fab - fas) / (fab + fas) : 0.0f)
                    : xprobe("camt") ? dv(ab - as, ab + as)
                    : xprobe("cf1") ? static_cast<double>(fb - fs)
                    : xprobe("cf2") ? (tot != 0 ? static_cast<double>(2.0f * fb - 1.0f) : 0.0)
                    : xprobe("cf3") ? (tot != 0 ? static_cast<double>(1.0f - 2.0f * fs) : 0.0)
                                    : dv(qb - qs, tot);
        const long rr = static_cast<long>(txc->row_at(tp.ev_lsod)), nr = static_cast<long>(txc->lab.size());
        auto rowv = [&](int fld, long r) { return txc->at_row(tp.sid, fld, std::min(std::max(r, 0L), nr - 1)); };
        double g1 = f1, g2 = f2;
        if (xprobe("dprev")) g2 = rowv(f_n, rr - 1);
        if (xprobe("dnext")) g2 = rowv(f_n, rr + 1);
        if (xprobe("d1prev")) g1 = rowv(f_q, rr - 1);
        if (xprobe("d1next")) g1 = rowv(f_q, rr + 1);
        if (xprobe("dday")) {
            double sm = 0;
            for (long r = 0; r < nr; ++r) sm += txc->at_row(tp.sid, f_n, r);
            g2 = nr ? sm / static_cast<double>(nr) : qnan;
        }
        xc_out[3] = dv(dv(qb - qs, g1), g2);
        xc_out[4] = dv(ab - as, f1);
        xc_out[5] = dv(ab - as, ab + as);
        cb = cs = qb = qs = ab = as = 0;
        fab = fas = 0;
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
        // CRUCIBLE_ZZIE probe tokens for the age (rows still off thin out through the morning: orders resting since before the
        // open). "tt" = row trading clock - the order's local-receipt trading clock (exact up, pearson down: right for some
        // orders only); "tt0" = the same with a pre-open order's clock taken as 0; "tx" = row trading clock - the trading clock
        // of the order's exchange second; "tx0" = the same, pre-open as 0; "pre0" = the base age with a pre-open order's
        // exchange second taken as 09:30:00
        auto tcx = [](double s) { return s <= 41400 ? s - 34200 : (s < 46800 ? 7200.0 : s - 46800 + 7200); };
        const double now = tp.ev_lsod, seek = tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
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
                    const double age = probe("tt0") ? t - std::max(q.t, 0.0)
                                       : probe("tx0") ? t - std::max(tcx(q.s), 0.0)
                                       : probe("tx") ? t - tcx(q.s)
                                       : probe("tt") ? t - q.t
                                       : probe("pre0") ? now - std::max(q.s, 34200.0)
                                                       : now - q.s;
                    const double wgt = z.by_qty ? q.rem : 1.0;
                    if (age < lo) y[sd] += wgt;
                    else if (age > hi) od[sd] += wgt;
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
