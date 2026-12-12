// ZZAL (docs/specs/ZZAL.md): full-depth book sizes / notionals per side vs the mid and vs yesterday's profile (ZZAL samplerS
// an / bn / da / db at the current time, ZZDS mb). Term key: zzal.hl. Slot 5 on each in-session snapshot, outputs a..h.
// side 1 = asks (lvlPlain +0x10, LEVELS.md), restored 2026-12-03: grade K with c4f0174 (bids) took a..h from .64-.76 (grade J)
// to 0; grade L tests asks again. The slot-5 session gate as ZZRO's; tables read at the stock's latest exchange second.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzal : family {
    bool on = false;
    pm_ema e1, e2;  // Ema150 (bid qty), Ema180 (ask qty)
    double pref = qnan, q1 = 0, q2 = 0, pq1 = 0, pq2 = 0, lr = 0, im = 0, elr = 0, eim = 0;
    const day_table *tal = nullptr, *tds = nullptr;
    int f_an = -1, f_bn = -1, f_da = -1, f_db = -1, f_mb = -1;
    bool imp_side = false;  // improvement zzal_one_side: a one-sided book uses the non-empty side's mean price alone
    zzal() {
        imp_side = improve("zzal_one_side");
        const double hl = rc("zzal.hl");
        on = !std::isnan(hl);
        e1.half = e2.half = hl;
        if ((tal = find_table("ZZAL"))) {
            f_an = tal->field("an");
            f_bn = tal->field("bn");
            f_da = tal->field("da");
            f_db = tal->field("db");
        }
        if ((tds = find_table("ZZDS"))) f_mb = tds->field("mb");
    }
    static double fin(double x) { return std::isfinite(x) ? x : 0.0; }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!on || !outs::in_window(lsod) || !(t > 0)) return;
        const bool a = tp.ask >= 1e-10, b = tp.bid >= 1e-10;
        const double np = (a && b) ? (tp.ask + tp.bid) * 0.5 : a ? tp.ask : b ? tp.bid : tp.last;
        if (!std::isnan(np) && np != 0) pref = np;  // kept when invalid
        q1 = q2 = pq1 = pq2 = 0;
        tp.book.levels(hob::ask, -1, [&](double px, double q, int, const hob::level&) {
            if (px != 1e-6) {
                q1 += q;
                pq1 += px * q;
            }
        });
        tp.book.levels(hob::bid, -1, [&](double px, double q, int, const hob::level&) {
            if (px != 1e6) {
                q2 += q;
                pq2 += px * q;
            }
        });
        e1.update(t, q1);
        e2.update(t, q2);
        lr = std::log(q2 / q1);
        im = (q2 - q1) / (q2 + q1);
        if (e1.w != 0 && e2.w != 0) {  // a zero weight keeps the previous value
            const double m1 = e1.s / e1.w, m2 = e2.s / e2.w;
            elr = std::log(m2 / m1);
            eim = (m2 - m1) / (m1 + m2);
        }
    }
    static std::vector<std::string> out_names() {
        if (std::isnan(rc("zzal.hl"))) return {};
        return {"zzal.a", "zzal.b", "zzal.c", "zzal.d", "zzal.e", "zzal.f", "zzal.g", "zzal.h"};
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
            for (int i = 0; i < 8; ++i) *o++ = 0.0;
            return o;
        }
        const double now = tab_seek("zzal", tp.ev_lsod, tp.book.now_s);  // table seek on the local second (rec+0x18; TABLES.md); CRUCIBLE_TABSEEK
        const double an = tal ? tal->at(tp.sid, f_an, now) : qnan, bn = tal ? tal->at(tp.sid, f_bn, now) : qnan;
        const double da = tal ? tal->at(tp.sid, f_da, now) : qnan, db = tal ? tal->at(tp.sid, f_db, now) : qnan;
        const double mb = tds ? tds->at(tp.sid, f_mb, now) : qnan;
        const double v1 = q1 != 0 ? pq1 / q1 : 0.0, v2 = q2 != 0 ? pq2 / q2 : 0.0;
        // the plain average, also when one side is empty: at limit-up (no asks) PM's b sits at ours - ln 2 exactly
        // (603893 1204 10:08:54: -.72223 vs -.02908)
        // PM quirk, kept for the reproduction (docs/specs/PM_QUIRKS.md #1): a one-sided book halves the average price. A
        // later improved version would use the non-empty side alone.
        const double vm = imp_side && (q1 == 0) != (q2 == 0) ? (q1 != 0 ? v1 : v2) : (v1 + v2) / 2;
        const double ra = an != 0 ? (pq1 - an) / an : 0.0;
        *o++ = fin(std::log(v1 / pref));
        *o++ = fin(std::log(vm / pref));
        *o++ = fin(pq2 - pq1);
        *o++ = fin(ra);
        *o++ = fin((bn != 0 ? (pq2 - bn) / bn : 0.0) - ra);
        *o++ = one_side_pm() && std::isinf(lr) ? lr - da : fin(lr - da);  // PM's f is inf on an empty side (quirk #28)
        *o++ = fin(im - db);
        *o++ = fin(mb != 0 ? (q2 - q1) / mb : 0.0);  // elr / eim ([0x118] / [0x120]) only feed the dump branch
        return o;
    }
};

}  // namespace eng
