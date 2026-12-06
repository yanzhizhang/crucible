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
    double pos = 0, yhat = qnan, tlast = qnan;
    long n_over = 0;
    int cap = 0;            // probe CRUCIBLE_ZZQF_CAP=N: keep only the newest N confirmed swings (0 = keep all, as decoded)
    bool node_win = false;  // probe CRUCIBLE_ZZQF_NODE_WINDOW=1: drop confirmed swings older than now - h  // output calls with more than 6 swing points (PM throws "invalid len")

    // Epanechnikov weight of distance u (the "m1" tricube kernel is never configured)
    static double kern(double u) { return u <= 1.0 ? 0.75 * (1.0 - u * u) : 0.0; }

    // probe CRUCIBLE_ZZQF_LUNCH = xgap / wgap: a second clock r with the break left in (s - 34200). xgap: window and weights on
    // the clamped clock, the local-linear fit's abscissa on r (the first afternoon point is a high-leverage point against the
    // morning cluster). wgap: window on the clamped clock, weights on r, abscissa clamped.
    std::deque<double> rwin;
    int two = 0, minlin = 3;
    double minspan = 0;
    void add(double t, double lv, double r = qnan) {
        if (std::isnan(r)) r = t;
        tlast = t;
        win.emplace_back(t, lv);
        rwin.push_back(r);
        const double cut = t - h;  // 0x107184: t - h first, then the front goes while its time <= that
        while (!win.empty() && win.front().first <= cut) win.pop_front(), rwin.pop_front();
        double s0 = 0, s1 = 0, s2 = 0, t0 = 0, t1 = 0;
        std::size_t i = 0;
        for (const auto& [xc, y] : win) {  // 0x1070e0: oldest first, raw x (not centred), w = (1 - u u) 0.75
            const double xr = rwin[i++];
            const double x = two == 1 ? xr : xc;
            double w = kern(std::fabs(two == 2 ? xr - r : xc - t) / h);
            s0 += w, s1 += w * x, s2 += w * x * x, t0 += w * y, t1 += w * x * y;
        }
        const double te = two == 1 ? r : t;
        double d = s0 * s2 - s1 * s1;
        // probes: CRUCIBLE_ZZQF_MINLIN = N (the local-linear fit needs at least N points, else the kernel mean; default 3);
        // CRUCIBLE_ZZQF_MINSPAN = F (it needs the window's points to span at least F * h seconds)
        const bool lin_ok = static_cast<int>(win.size()) >= minlin && (minspan <= 0 || win.back().first - win.front().first >= minspan * h);
        if (deg == 1 && lin_ok && !(std::fabs(d) < 1e-10))
            yhat = ((s2 - s1 * te) * t0 + (s0 * te - s1) * t1) / d;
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
        const int n_out = 2 + 2 * zzqf_nc + 1;
        for (int i = 0; i < n_out; ++i) o[i] = 0.0;
        std::vector<std::pair<double, double>> l(nodes);
        if (has_pend) l.push_back(pend);
        // The list all outputs use is headed by the CURRENT smoothed point (when it is not the pending extreme itself), then the
        // pending extreme, then the swings: a = its largest leg (1204: zzqf.q.a pearson .915 -> .997).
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
                // c_k / d_k: from the head of a's list (the current smoothed point; it IS the pending extreme on a row that
                // extends it) to the point k + 1 places behind it -- the head's neighbour is skipped. 1204, PM's c1 within 1e-9:
                // rows that extend the extreme = yh - 2nd swing .81, retracing rows = yh - newest swing .80, rows that confirm
                // a swing = the list before the confirm .82; the same pattern for c2 / c4.
                const int m = static_cast<int>(la.size()), jj = k + 1 < m ? k + 1 : m - 1;  // short lists repeat the last point
                o[1 + k] = la[0].second - la[static_cast<std::size_t>(jj)].second;
                o[1 + zzqf_nc + k] = la[0].first - la[static_cast<std::size_t>(jj)].first;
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
            // Graded lower on 1204 for the two int terms (zzqf9 / zzqf10, pearson ~.77 as is): N price ticks (N * 0.01 / price) .18-.46,
            // 0.01 / (N * price) .63-.77. A smoother clock with the lunch break in lowered all 21 columns (zzqf5.q.c4 .988 -> .901).
            d.thr *= tm;
            d.cap = cs ? std::atoi(cs) : 0;
            d.node_win = nw && std::string(nw) == "1";
            d.h *= hm;
            if (const char* e = std::getenv("CRUCIBLE_ZZQF_MINLIN")) d.minlin = std::atoi(e);
            if (const char* e = std::getenv("CRUCIBLE_ZZQF_MINSPAN")) d.minspan = std::atof(e);
            g.push_back(d);
        }
    }
    static double tc_of(double s) { return s <= 41400 ? s - 34200 : (s < 46800 ? 7200.0 : s - 46800 + 7200); }
    // probes for the lunch boundary, CRUCIBLE_ZZQF_LUNCH (2 / 3 / 5 / 8 are 1.000 every morning half hour and break at 13:00):
    //   unc13 / unc12 = the morning clock is NOT clamped at 11:30 (s - 34200 until 13:00 / 12:00, then the afternoon formula,
    //   so time steps back at the switch); drop = snapshots stamped inside the break are not fed; dropam = nothing after
    //   11:30:00 in the morning is fed; reset = the window and the swings restart at the first afternoon point; gap = raw
    //   seconds across the break (5400 s more)
    int lunch = [] {
        const char* s = std::getenv("CRUCIBLE_ZZQF_LUNCH");
        const std::string v(s ? s : "");
        return v == "unc13" ? 1 : v == "unc12" ? 2 : v == "drop" ? 3 : v == "dropam" ? 4 : v == "reset" ? 5 : v == "gap" ? 6 : v == "resetw" ? 7 : v == "xgap" ? 8 : v == "wgap" ? 9 : 0;
    }();
    bool pm_seen = false;
    double xgap_g = [] { const char* s = std::getenv("CRUCIBLE_ZZQF_XGAP"); return s ? std::atof(s) : -1.0; }();
    double tc_probe(double s) const {
        switch (lunch) {
            case 1: return s < 46800 ? s - 34200 : s - 46800 + 7200;
            case 2: return s < 43200 ? s - 34200 : s - 46800 + 7200;
            case 6: return s - 34200;
            default: return tc_of(s);
        }
    }
    void on_snap(const tape& tp, double t, double s, double lsod, double) {
        if (g.empty() || !((34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150))) return;
        // 0x132aa0 is not clamped: the 09:30:00.000 snapshot has clock 0 and earlier exchange stamps are negative; slot 5 has
        // no clock check (only the local-time session gate), so those points enter the smoother too.
        if ((lunch == 3 || lunch == 4) && s > 41400 && s < 46800) return;
        if (lunch == 4 && lsod > 41400 && lsod < 46800) return;
        if ((lunch == 5 || lunch == 7) && !pm_seen && s >= 46800) {
            pm_seen = true;
            for (auto& d : g) {
                d.win.clear();
                d.rwin.clear();
                if (lunch == 5) d.nodes.clear(), d.has_pend = false, d.pos = 0;
            }
        }
        double tt = local ? t : tc_probe(s);
        double a = tp.ask, b = tp.bid;  // NaN when not > 0
        if (!(a >= 1e-10 && b >= 1e-10 && a >= b)) return;
        double mid = (a + b) * 0.5;
        if (!(mid > 0)) return;
        double lv = std::log(mid);
        for (auto& d : g) {
            d.two = lunch == 8 ? 1 : lunch == 9 ? 2 : 0;
            // CRUCIBLE_ZZQF_XGAP = G (probe, with LUNCH=xgap / wgap): the second clock is the clamped one plus G seconds from
            // 13:00 on, instead of the full break
            d.add(tt, lv, xgap_g >= 0 ? tc_of(s) + (s >= 46800 ? xgap_g : 0.0) : s - 34200);
        }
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
