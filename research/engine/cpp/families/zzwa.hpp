// ZZWA (docs/specs/ZZWA.md; ctor bindings 91cf21b): full-depth book sizes vs free float, yesterday's ZZWA / ZZMS profiles.
// Slot 3: trade sums A_t / Q_t. Slot 5: P (mid, one side, last, rec+0x58), snapshot cumulative amount / qty.
// Slot 7 (useOb): ask / bid totals of the order-level book; Q = the larger-amount pair; a..k, every x / 0 = 0;
// R_W = 0x142780: evict t_k + W <= t, push, return the oldest kept. Open: its call cadence (rings5 / 6 disagree). Open: the tables' label -> time conversion.
#pragma once

#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzwa : family {
    struct lag {  // 0x142780
        double w;
        std::deque<std::pair<double, double>> q;  // (t, x)
        // by_count: W counts pushes, not seconds. On for the three W = 10 rings (f / g / h): PM's columns have the lag-1 memory of
        // 10 snapshots (~30 s); 1204 pearson .54 / .60 / .63 -> .68 / .86 / .92. Off for i / j / k (300 / 60 / 60 s), which a
        // count window made worse.
        bool by_count = false;
        double n = 0;
        bool spanned = false;
        // probe CRUCIBLE_ZZWA_RING tokens (under grade): z = every ring is a zero-filled circular buffer of W slots (the value
        // W pushes ago, 0 until W pushes were made); z3 = that for f / g / h only; nowarm = no step before the scored window.
        // PM's first scored row of f / g / h is ~x itself (mean .0013 / .0006 / .27, the engine's ~0), which a zero-filled
        // ring gives, and PM's i is 0 at the first row and lower in the first half hour (ratio against a 0 -> output 0).
        static bool tok(const char* k) {
            static const std::string v = [] { const char* e = std::getenv("CRUCIBLE_ZZWA_RING"); return std::string(e ? e : ""); }();
            for (std::size_t i = 0; (i = v.find(k, i)) != std::string::npos; i += 1) {
                const std::size_t j = i + std::string(k).size();
                if ((i == 0 || v[i - 1] == ',') && (j == v.size() || v[j] == ',')) return true;
            }
            return false;
        }
        double push(double t, double x) {
            if (tok("z") || (by_count && tok("z3"))) {
                const std::size_t cap = static_cast<std::size_t>(w) - (tok("c9") ? 1 : 0);  // c9: the value W - 1 pushes ago
                q.emplace_back(0.0, x);
                if (q.size() <= cap) return 0.0;
                const double old = q.front().second;
                q.pop_front();
                return old;
            }
            if (by_count) t = n++;
            if (!by_count && tok("zt")) {  // zt: a time window that returns 0 until it has spanned W seconds once
                bool ev = spanned;
                while (!q.empty() && q.front().first + w <= t) q.pop_front(), ev = true;
                spanned = ev;
                q.emplace_back(t, x);
                return spanned ? q.front().second : 0.0;
            }
            while (!q.empty() && q.front().first + w <= t) q.pop_front();  // 0x142780 (relay asm read): evict t_k + W <= t,
            q.emplace_back(t, x);                                            // push, return the OLDEST kept value
            return q.front().second;
        }
    };
    bool on = false;
    const day_table* t1 = nullptr;
    const day_table* t2 = nullptr;
    int f_aq = -1, f_bq = -1, f_bn = -1, f_an = -1, f_n = -1;
    double ta = 0, tq = 0, sa = 0, sq = 0, p = 0;  // [0x120] [0x128] [0x130] [0x138] [0x148]
    mutable lag rf{10, {}, true}, rg{10, {}, true}, rh{10, {}, true}, ri{300, {}}, rj{60, {}}, rk{60, {}};
    zzwa() {
        t1 = find_table("ZZWA");
        t2 = find_table("ZZMS");
        on = t1 && t2;
        if (on) {
            f_aq = t1->field("aq");
            f_bq = t1->field("bq");
            f_bn = t1->field("bn");
            f_an = t1->field("an");
            f_n = t2->field("n");
        }
    }
    static double dv(double a, double b) { return b == 0 ? 0.0 : a / b; }
    static double clip01(double x) { return x < 0 ? 0.0 : (x > 1 ? 1.0 : x); }
    void on_trade(const tape& tp, double, double, double, double) {
        if (!on) return;
        const double q = tp.trade_vol, a = tp.trade_px * q;
        if (!(a != 0) || std::isnan(a)) return;
        ta += a;
        tq += q;
    }
    void on_snap(const tape& tp, double t, double, double, double) {
        if (!on) return;
        const bool b = tp.bid >= 1e-10, a = tp.ask >= 1e-10;
        if (a && b && tp.ask >= tp.bid) p = (tp.ask + tp.bid) * 0.5;
        else if (a) p = tp.ask;
        else if (b) p = tp.bid;
        else if (tp.snap_px > 0) p = tp.snap_px;
        else p = tp.pc;
        sa = tp.lv_cum_a();
        sq = tp.lv_cum_q();
        // PM's lag rings already hold values at the first scored row (its f..k are non-zero there on every stock; with an
        // empty ring x - oldest = 0): the slot-7 step also runs on the snapshots before the scored window
        if (!(t > 0) && !lag::tok("nowarm")) {
            double tmp[11];
            step(tmp, tp, t);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!find_table("ZZWA") || !find_table("ZZMS")) return o;
        for (const char* c : {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k"}) o.push_back(std::string("zzwa.") + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {  // t <= 0: on_snap already ran the step for this snapshot
            for (int i = 0; i < 11; ++i) *o++ = 0.0;
            return o;
        }
        return step(o, tp, t);
    }
    double* step(double* o, const tape& tp, double t) const {
        double ask_n = 0, ask_q = 0, bid_n = 0, bid_q = 0;
        tp.book.levels(hob::ask, -1, [&](double px, double q, int, const hob::level&) {
            if (px > 1e-6 && px < 1e6) ask_n += px * q, ask_q += q;
        });
        tp.book.levels(hob::bid, -1, [&](double px, double q, int, const hob::level&) {
            if (px > 1e-6 && px < 1e6) bid_n += px * q, bid_q += q;
        });
        double A = sa, Q = sq;
        if (ta > sa) A = ta, Q = tq;
        const double fs = tp.wa_fs, now = tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
        const double aq = t1->at(tp.sid, f_aq, now), bq = t1->at(tp.sid, f_bq, now), bn = t1->at(tp.sid, f_bn, now),
                     an = t1->at(tp.sid, f_an, now), n = t2->at(tp.sid, f_n, now);
        const double fq = fs - Q, fp = fs * p;
        *o++ = dv(dv(ask_q, Q), aq);
        *o++ = dv(dv(bid_q, Q), bq);
        *o++ = dv(dv(bid_q, fq), bn);
        *o++ = clip01((dv(dv(ask_q, fq), an) - 0.75) / 1.75);
        *o++ = clip01((dv(dv(bid_q, fq), bn) - 0.7) / 1.8);
        const double x = dv(ask_q, fq), y = dv(bid_q, fq), z = dv(Q, ask_q);
        *o++ = x - rf.push(t, x);
        *o++ = y - rg.push(t, y);
        *o++ = z - rh.push(t, z);
        const double w = dv(bid_n, fp), r300 = ri.push(t, w);
        *o++ = r300 == 0 ? 0.0 : std::min(25.0, std::max(-25.0, w / r300 - 1.0));
        const double v = dv(bid_n + A, fp), u = dv(A, n);
        *o++ = v - rj.push(t, v);
        *o++ = u - rk.push(t, u);
        return o;
    }
};

}  // namespace eng
