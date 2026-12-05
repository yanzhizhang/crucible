// zzqf: per term, log mid -> kernel smoother over a sthspan window -> ZigZag swings; outputs a / b / c1..c5 / d1..d5 / last.
// Decoded from TermZZQF slots 5 / 7 and cte::DenoiSGraph (0x1070e0 smoother, 0x106920 swings). Per-term sthspan / sOrder /
// jumpval come from the private constants (zzqf.q.sthspan ...; jumpval_int = 1 when cfg gives jumpval as an int).
#pragma once

#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "base.hpp"
#include "decoded.hpp"

namespace eng {

// The configured zzqf terms: every "<name>.sthspan" key of the private constants whose name starts with "zzqf".
inline const std::vector<std::string>& zzqf_terms() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> out;
        for (const auto& [k, x] : runtime_consts()) {
            const std::string suf = ".sthspan";
            if (k.rfind("zzqf", 0) == 0 && k.size() > suf.size() && k.compare(k.size() - suf.size(), suf.size(), suf) == 0)
                out.push_back(k.substr(0, k.size() - suf.size()));
        }
        return out;
    }();
    return v;
}

constexpr int zzqf_nc = 5;  // ZZQF+0xf8: the fixed number of c / d outputs

// cte::DenoiSGraph: a time window of (t, log mid), its kernel estimate at the newest time, and a ZigZag on that estimate.
struct denoi_sgraph {
    double h = qnan, thr = qnan;
    int deg = 0;  // sOrder: 0 = kernel-weighted mean, 1 = local linear
    std::deque<std::pair<double, double>> win;
    std::vector<std::pair<double, double>> nodes;  // confirmed swings, oldest first
    std::pair<double, double> pend{qnan, qnan};
    bool has_pend = false, up = false;
    double pos = 0, yhat = qnan, tlast = qnan, yprev = qnan, tprev = qnan;
    std::vector<double> stale_q;  // the outputs as they stood before the latest add (probe token stale)
    // CRUCIBLE_ZZQF_C tokens, under grade: cur = c / d measured from the current smoothed value; prevyh = from the smoothed
    // value of the previous snapshot; stale = every output taken before this snapshot's update. 1204: inside runs PM's c
    // equals held + (yh - pend) (per-run slope 1.04, R2 .88); the misses sit on the rows where the pending extreme moves.
    static bool ctok(const char* k) {
        static const std::string v = [] { const char* e = std::getenv("CRUCIBLE_ZZQF_C"); return std::string(e ? e : ""); }();
        for (std::size_t i = 0; (i = v.find(k, i)) != std::string::npos; i += 1) {
            const std::size_t j = i + std::string(k).size();
            if ((i == 0 || v[i - 1] == ',') && (j == v.size() || v[j] == ',')) return true;
        }
        return false;
    }
    long n_over = 0;
    int cap = 0;            // probe CRUCIBLE_ZZQF_CAP=N: keep only the newest N confirmed swings (0 = keep all, as decoded)
    bool node_win = false;  // probe CRUCIBLE_ZZQF_NODE_WINDOW=1: drop confirmed swings older than now - h  // output calls with more than 6 swing points (PM throws "invalid len")

    // Epanechnikov weight of distance u (the "m1" tricube kernel is never configured)
    static double kern(double u) { return u <= 1.0 ? 0.75 * (1.0 - u * u) : 0.0; }

    void add(double t, double lv) {
        if (ctok("stale")) {
            stale_q.assign(2 + 2 * zzqf_nc + 1, 0.0);
            compute(stale_q.data());
        }
        yprev = yhat;
        tprev = tlast;
        tlast = t;
        win.emplace_back(t, lv);
        const double cut = t - h;  // 0x107184: t - h first, then the front goes while its time <= that
        while (!win.empty() && win.front().first <= cut) win.pop_front();
        double s0 = 0, s1 = 0, s2 = 0, t0 = 0, t1 = 0;
        for (const auto& [x, y] : win) {  // 0x1070e0: oldest first, raw x (not centred), w = (1 - u u) 0.75
            double w = kern(std::fabs(x - t) / h);
            s0 += w, s1 += w * x, s2 += w * x * x, t0 += w * y, t1 += w * x * y;
        }
        double d = s0 * s2 - s1 * s1;
        if (deg == 1 && win.size() > 2 && !(std::fabs(d) < 1e-10))
            yhat = ((s2 - s1 * t) * t0 + (s0 * t - s1) * t1) / d;
        else
            yhat = s0 != 0 ? t0 / s0 : qnan;
        if (!std::isnan(yhat)) swing(t, yhat);
        if (node_win)
            while (!nodes.empty() && t - nodes.front().first > h) nodes.erase(nodes.begin());
        if (cap > 0 && static_cast<int>(nodes.size()) > cap) nodes.erase(nodes.begin(), nodes.end() - cap);
    }

    // 0x106920: extend the pending extreme, confirm it on a move of thr against it, else track the retracement position.
    void swing(double t, double v) {
        if (nodes.empty() && !has_pend) {
            nodes.emplace_back(t, v);
            pos = 0;
            return;
        }
        if (!has_pend) {  // the second point sets the first direction (0x106f60 not read: assumed by sign)
            if (v == nodes.front().second) {
                pos = 0;
                return;
            }
            up = v > nodes.front().second;
            pend = {t, v};
            has_pend = true;
            pos = up ? 1.0 : -1.0;
            return;
        }
        if (up) {
            if (v > pend.second) {
                pend = {t, v};
                pos = 1.0;
            } else if (pend.second - thr >= v) {
                nodes.push_back(pend);
                pend = {t, v};
                up = false;
                pos = -1.0;
            } else {
                pos = 1.0 - 2.0 * (pend.second - v) / thr;
            }
        } else {
            if (pend.second > v) {
                pend = {t, v};
                pos = -1.0;
            } else if (v >= pend.second + thr) {
                nodes.push_back(pend);
                pend = {t, v};
                up = true;
                pos = 1.0;
            } else {
                pos = 2.0 * (v - pend.second) / thr - 1.0;
            }
        }
    }

    // ZZQF slot 7: a, b, c1..c5, d1..d5, last over [pending, newest swings] (anchor = the pending extreme); all 0 with < 2 points.
    void outputs(double* o) {
        if (ctok("stale") && !stale_q.empty()) {
            for (std::size_t i = 0; i < stale_q.size(); ++i) o[i] = stale_q[i];
            return;
        }
        compute(o);
    }
    void compute(double* o) {
        const int n_out = 2 + 2 * zzqf_nc + 1;
        for (int i = 0; i < n_out; ++i) o[i] = 0.0;
        std::vector<std::pair<double, double>> l(nodes);
        if (has_pend) l.push_back(pend);
        // a (the largest leg) also counts the leg from the newest swing point to the CURRENT smoothed value; c / d stay anchored
        // on the pending extreme (1204 grade with the current point heading the whole list: zzqf.q.a pearson .915 -> .997,
        // zzqf6.q.a .926 -> .998, while every c column fell)
        const bool has_cur = !std::isnan(yhat) && !l.empty() && !(l.back().first == tlast && l.back().second == yhat);
        std::reverse(l.begin(), l.end());  // slot 7: newest first (pending extreme, then the newest swings) ...
        std::vector<std::pair<double, double>> la;  // a's list: the current point first, then the same points, kept to 6
        if (has_cur) la.emplace_back(tlast, yhat);
        la.insert(la.end(), l.begin(), l.end());
        if (static_cast<int>(la.size()) > zzqf_nc + 1) la.resize(zzqf_nc + 1);
        if (static_cast<int>(l.size()) > zzqf_nc + 1) l.resize(zzqf_nc + 1);  // ... kept to DG+0x8 + 1 = 6
        const int n = static_cast<int>(l.size());
        if (n - 1 > zzqf_nc) {
            ++n_over;
            for (int i = 0; i < n_out; ++i) o[i] = qnan;
            return;
        }
        if (n >= 2) {
            double mx = std::fabs(la[1].second - la[0].second);
            for (std::size_t i = 2; i < la.size(); ++i) mx = std::max(mx, std::fabs(la[i].second - la[i - 1].second));
            o[0] = mx;
            o[1] = pos;
            for (int k = 1; k <= zzqf_nc; ++k) {
                int j = k < n ? k : n - 1;  // short lists repeat the last difference
                // c_k / d_k from the pending extreme to the k-th older point. PM's c moves on .80-.98 of rows where this held value
                // moves on .24-.46, so a per-row ingredient is missing; measuring from the current smoothed value instead was
                // graded flat on 1204 (c2 +.01, c1 -.01) and is not it.
                double y0 = l[0].second, t0 = l[0].first;
                if (ctok("cur") && has_cur) y0 = yhat, t0 = tlast;
                if (ctok("prevyh") && !std::isnan(yprev)) y0 = yprev, t0 = tprev;
                o[1 + k] = y0 - l[j].second;
                o[1 + zzqf_nc + k] = t0 - l[j].first;
            }
        }
        o[n_out - 1] = std::isnan(yhat) ? 0.0 : std::exp(yhat);
    }
};

struct zzqf : family {
    static constexpr const char* stem = "zzqf";
    static constexpr status st = status::guessed;
    std::vector<denoi_sgraph> g;
    // the clock the smoother runs on: exchange time (record+0x20) by default; CRUCIBLE_ZZQF_CLOCK=local probes the receive time
    bool local = [] { const char* s = std::getenv("CRUCIBLE_ZZQF_CLOCK"); return s && std::string(s) == "local"; }();
    // unit probes: CRUCIBLE_ZZQF_THR_MULT / CRUCIBLE_ZZQF_H_MULT scale every term's threshold / window (default 1)
    static double env_mult(const char* k) { const char* s = std::getenv(k); return s ? std::atof(s) : 1.0; }
    zzqf() {
        const double tm = env_mult("CRUCIBLE_ZZQF_THR_MULT"), hm = env_mult("CRUCIBLE_ZZQF_H_MULT");
        const char* cs = std::getenv("CRUCIBLE_ZZQF_CAP");
        const char* nw = std::getenv("CRUCIBLE_ZZQF_NODE_WINDOW");
        for (const auto& nm : zzqf_terms()) {
            denoi_sgraph d;
            d.h = rc((nm + ".sthspan").c_str());
            d.deg = static_cast<int>(rc((nm + ".sOrder").c_str()));
            double jv = rc((nm + ".jumpval").c_str());
            bool is_int = rc((nm + ".jumpval_int").c_str()) == 1.0;
            d.thr = is_int ? (jv > 0 ? 0.01 / jv : 0.005) : jv;  // cfg int jumpval N -> 0.01 / N (0.005 when N <= 0)
            d.thr *= tm;
            d.cap = cs ? std::atoi(cs) : 0;
            d.node_win = nw && std::string(nw) == "1";
            d.h *= hm;
            g.push_back(d);
        }
    }
    static double tc_of(double s) { return s <= 41400 ? s - 34200 : (s < 46800 ? 7200.0 : s - 46800 + 7200); }
    void on_snap(const tape& tp, double t, double s, double lsod, double) {
        if (g.empty() || !((34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150))) return;
        // 0x132aa0 is not clamped: the 09:30:00.000 snapshot has clock 0 and earlier exchange stamps are negative; slot 5 has
        // no clock check (only the local-time session gate), so those points enter the smoother too.
        double tt = local ? t : tc_of(s);
        double a = tp.ask, b = tp.bid;  // NaN when not > 0
        if (!(a >= 1e-10 && b >= 1e-10 && a >= b)) return;
        double mid = (a + b) * 0.5;
        if (!(mid > 0)) return;
        double lv = std::log(mid);
        for (auto& d : g) d.add(tt, lv);
    }
    void dump(std::string& o, const tape&) {
        const auto& names = zzqf_terms();
        double v[2 + 2 * zzqf_nc + 1];
        for (std::size_t i = 0; i < g.size(); ++i) {
            g[i].outputs(v);
            put(o, names[i] + ".a", v[0]);
            put(o, names[i] + ".b", v[1]);
            for (int k = 1; k <= zzqf_nc; ++k) put(o, names[i] + ".c" + std::to_string(k), v[1 + k]);
            put(o, names[i] + ".n_over", static_cast<double>(g[i].n_over));
            put(o, names[i] + ".n_nodes", static_cast<double>(g[i].nodes.size() + (g[i].has_pend ? 1 : 0)));
        }
    }
};

}  // namespace eng
