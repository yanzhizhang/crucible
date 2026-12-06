// ZZWA (docs/specs/ZZWA.md; ctor bindings 91cf21b): full-depth book sizes vs free float, yesterday's ZZWA / ZZMS profiles.
// Slot 3: trade sums A_t / Q_t. Slot 5: P (mid, one side, last, rec+0x58), snapshot cumulative amount / qty.
// Slot 7 (useOb): ask / bid totals of the order-level book; Q = the larger-amount pair; a..k, every x / 0 = 0;
// R_W = 0x142780: evict t_k + W <= t, push, return the oldest kept. Open: its call cadence (rings5 / 6 disagree). Open: the tables' label -> time conversion.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "variants.hpp"
#include "outs.hpp"

namespace eng {

struct zzwa : family {
    // The lag rings of f..k start empty and return 0 until they are full; nothing is pushed before the scored window.
    // f / g / h (W = 10): a ring of slots, the value W - 1 pushes ago. i / j / k (W = 300 / 60 / 60): a time window, the oldest
    // value kept (evict t_k + W <= t), 0 until the window has spanned W seconds once. 1204: PM's first-row means match on
    // all six to 3 digits; pearson f .68 -> .96, g .86 -> .96, i .71 -> .95, j .91 -> .95 (h .92, k .91 unchanged).
    struct lag {
        double w;
        bool by_count = false;
        std::deque<std::pair<double, double>> q;  // (t, x)
        bool spanned = false;
        double push(double t, double x) {
            if (by_count) {
                const std::size_t cap = static_cast<std::size_t>(w) - 1;
                q.emplace_back(0.0, x);
                if (q.size() <= cap) return 0.0;
                const double old = q.front().second;
                q.pop_front();
                return old;
            }
            while (!q.empty() && q.front().first + w <= t) q.pop_front(), spanned = true;
            q.emplace_back(t, x);
            return spanned ? q.front().second : 0.0;
        }
    };
    bool on = false;
    const day_table* t1 = nullptr;
    const day_table* t2 = nullptr;
    int f_aq = -1, f_bq = -1, f_bn = -1, f_an = -1, f_n = -1;
    double ta = 0, tq = 0, sa = 0, sq = 0, p = 0;  // [0x120] [0x128] [0x130] [0x138] [0x148]
    mutable lag rf{10, true}, rg{10, true}, rh{10, true}, ri{300}, rj{60}, rk{60};
    bool k_hbid = false, k_hinv = false, k_hsum = false, k_htq = false, k_kq = false, k_kta = false, k_ksa = false;  // probe knobs
    zzwa() {
        const char* km = knob("CRUCIBLE_ZZWA");
        const std::string kn(km ? km : "");
        auto has = [&](const char* f) { return kn.find(f) != std::string::npos; };
        k_hbid = has("hbid"), k_hinv = has("hinv"), k_hsum = has("hsum"), k_htq = has("htq"), k_kq = has("kq"), k_kta = has("kta"), k_ksa = has("ksa");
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
    void on_snap(const tape& tp, double, double, double, double) {
        if (!on) return;
        const bool b = tp.bid >= 1e-10, a = tp.ask >= 1e-10;
        if (a && b && tp.ask >= tp.bid) p = (tp.ask + tp.bid) * 0.5;
        else if (a) p = tp.ask;
        else if (b) p = tp.bid;
        else if (tp.snap_px > 0) p = tp.snap_px;
        else p = tp.pc;
        sa = tp.lv_cum_a();
        sq = tp.lv_cum_q();
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!find_table("ZZWA") || !find_table("ZZMS")) return o;
        for (const char* c : {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k"}) o.push_back(std::string("zzwa.") + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        if (!on) return o;
        if (!(t > 0)) {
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
        // probes, CRUCIBLE_ZZWA = any of: hbid (h on Q / bid qty) hinv (h on ask qty / Q) hsum (h on Q / (ask + bid qty))
        // htq (h on trade Q only) kq (k on Q / n) kta (k on the trade amount / n) ksa (k on the snapshot amount / n)
        const double x = dv(ask_q, fq), y = dv(bid_q, fq);
        const double z = k_hbid ? dv(Q, bid_q) : k_hinv ? dv(ask_q, Q) : k_hsum ? dv(Q, ask_q + bid_q) : k_htq ? dv(tq, ask_q) : dv(Q, ask_q);
        *o++ = x - rf.push(t, x);
        *o++ = y - rg.push(t, y);
        *o++ = z - rh.push(t, z);
        const double w = dv(bid_n, fp), r300 = ri.push(t, w);
        *o++ = r300 == 0 ? 0.0 : std::min(25.0, std::max(-25.0, w / r300 - 1.0));
        const double v = dv(bid_n + A, fp), u = k_kq ? dv(Q, n) : k_kta ? dv(ta, n) : k_ksa ? dv(sa, n) : dv(A, n);
        // trace: t ask_q ask_n bid_q bid_n A Q ta tq sa sq p fs aq bq bn an n x y z w v u
        ptrace_().row("zzwa", "in", tp.sid, {t, ask_q, ask_n, bid_q, bid_n, A, Q, ta, tq, sa, sq, p, fs, aq, bq, bn, an, n, x, y, z, w, v, u});
        *o++ = v - rj.push(t, v);
        *o++ = u - rk.push(t, u);
        return o;
    }
};

template <>
struct variant_name<zzwa> {
    static constexpr const char* v = "zzwa";
};

}  // namespace eng
