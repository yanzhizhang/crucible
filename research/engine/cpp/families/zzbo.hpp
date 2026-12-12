// ZZBO (docs/specs/ZZBO.md, closed ead11c2 + 8064ea3): order flow per side over the visible depth, once per bin.
// Sums (t > 0): new order side 1 -> S_b += qty, side -1 -> S_s += qty; trade side 1 -> S_s -= qty, side -1 -> S_b -= qty;
// cancel (SZ kind 3, SH delete) side +-1 -> S_b -= qty (both sides hit S_b: PM's quirk, reproduced).
// Snapshot: binned sampler (blen); on a new bin D_ask / D_bid = qty of the first nlvl book levels, x1 = cbrt(S_s / D_ask),
// x2 = cbrt(S_b / D_bid) (0 when D <= 0; nlvl == 0: raw sums), Ema1 / Ema2 push, S_s = S_b = 0.
// Out: a = Ema1 mean, b = Ema2 mean, c = b - a (sign from the 1203 grade); 0 before the open. cfg zzbo.hl / lvlId / blen.
// Push time = PM's double clock (below). 1203 grade: zzbo.a pearson .9807 -> .9999, exact .002 -> .255; zzbo.c .9832 -> 1.0000,
// exact .002 -> .201; no other column moved.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "zzzl.hpp"

namespace eng {

struct zzbo : family {
    bool on = false;
    int nlvl = 0;
    zzzl_bins bin;
    long kl = -1;
    double sb = 0, ss = 0;
    pm_ema e1, e2;
    // PM's tod -> trading clock 0x132aa0 (fmod 86400 on UTC seconds; < 12600 -> x - 5400, > 18000 -> x - 10800, else
    // 7200). Slot 5 (0xcc180) calls it on the record's epoch time (clk, correct), saves clk at [rsp] and, on a new bin,
    // calls it AGAIN on clk (cc28b) and pushes both Emas at that time: t' = clk - 5400 while clk < 12600, then 7200.
    // The Ema push 0x1329d0 keeps t = max(t', last t), so with the stored t starting at 0 every bin before 11:00 (t' < 0)
    // is pushed at t = 0 without decay (a running mean), and from 14:30 the time is frozen at 7200.
    // Pushing at clk instead grades zzbo.a pearson .981 (vs .9999).
    static double clock2(double clk) {
        const double x = std::fmod(clk, 86400.0);
        return x < 12600.0 ? x - 5400.0 : (x > 18000.0 ? x - 10800.0 : 7200.0);
    }
    zzbo() {
        const double h = rc("zzbo.hl"), l = rc("zzbo.lvlId"), b = rc("zzbo.blen");
        on = !std::isnan(h) && !std::isnan(l) && !std::isnan(b) && b > 0;
        if (on) {
            e1.half = e2.half = h;
            nlvl = static_cast<int>(l);
            bin.init(b);
            e1.t = e2.t = 0.0;  // PM's Ema starts with a stored time of 0 (the morning pushes clamp to it)
            e1.has_t = e2.has_t = true;
        }
    }
    void cancel(double q, double side) {
        if (side > 0 || side < 0) sb -= q;
    }
    void on_order(const tape& tp, double t, double, double, double vol, double side) {
        if (!on || !(t > 0)) return;
        if (tp.order_del) {
            cancel(vol, side);
            return;
        }
        if (side > 0) sb += vol;
        else if (side < 0) ss += vol;
    }
    void on_cancel(const tape&, double t, double, double vol, double side) {
        if (on && t > 0) cancel(vol, side);
    }
    void on_trade(const tape& tp, double t, double, double, double side) {
        if (!on || !(t > 0)) return;
        if (side > 0) ss -= tp.trade_vol;
        else if (side < 0) sb -= tp.trade_vol;
    }
    // probe CRUCIBLE_ZZBO_NEG for a negative ratio (300394 1209 bin 7: S_b < 0, the first miss): unset = signed cbrt;
    // pow = pow(x, 1/3) -> NaN, so the Ema push is skipped; zero = 0; abs = cbrt(|x|)
    static double croot(double x) {
        static const int m = [] {
            const char* e = std::getenv("CRUCIBLE_ZZBO_NEG");
            const std::string v(e ? e : "");
            return v == "pow" ? 1 : v == "zero" ? 2 : v == "abs" ? 3 : 0;
        }();
        if (x >= 0 || m == 0) return std::cbrt(x);
        return m == 1 ? std::nan("") : m == 2 ? 0.0 : std::cbrt(-x);
    }
    static double depth(const tape& tp, hob::side_t sd, int n) {
        double d = 0;
        tp.book.levels(sd, n, [&](double, double q, int, const hob::level&) { d += q; });
        return d;
    }
    void on_snap(const tape& tp, double t, double, double, double) {
        if (!on || !(t > 0)) return;
        bin.push(t, 0.0);
        if (bin.last <= kl) return;
        kl = bin.last;
        double x1, x2;
        if (nlvl == 0) {
            x1 = ss;
            x2 = sb;
        } else {
            const double da = depth(tp, hob::ask, nlvl), db = depth(tp, hob::bid, nlvl);
            x1 = da <= 0 ? 0.0 : croot(ss / da);
            x2 = db <= 0 ? 0.0 : croot(sb / db);
        }
        const double te = clock2(t);
        e1.update(te, x1);
        e2.update(te, x2);
        // trace: t local bin S_s S_b D_ask D_bid x1 x2 e2.sum e2.wgt (after this push; D = -1 when nlvl == 0). PM's pushed x2 at
        // this bin = PM's zzbo.b x e2.wgt - (e2.sum - x2) (research/pm_daily/zzbo_backout.py)
        {
            const double da = nlvl == 0 ? -1.0 : depth(tp, hob::ask, nlvl), db = nlvl == 0 ? -1.0 : depth(tp, hob::bid, nlvl);
            ptrace_().row("zzbo", "bin", tp.sid, {t, tp.ev_lsod, static_cast<double>(kl), ss, sb, da, db, x1, x2, e2.s, e2.w});
        }
        ss = sb = 0;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        const double b = rc("zzbo.blen");
        if (!std::isnan(rc("zzbo.hl")) && !std::isnan(rc("zzbo.lvlId")) && !std::isnan(b) && b > 0)
            for (const char* c : {"a", "b", "c"}) o.push_back(std::string("zzbo.") + c);
        return o;
    }
    double* outputs(double* o, double t) const {
        if (!on) return o;
        const bool ok = t > 0;
        const double a = (ok && e1.w != 0) ? e1.s / e1.w : 0.0, b = (ok && e2.w != 0) ? e2.s / e2.w : 0.0;
        *o++ = a;
        *o++ = b;
        *o++ = ok ? b - a : 0.0;  // c = b - a (a - b grades pearson -.98)
        return o;
    }
};

}  // namespace eng
