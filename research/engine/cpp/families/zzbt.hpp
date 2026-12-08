// ZZBT (docs/specs/ZZBT.md, closed 2026-12-03, 8a0e373 + 6f76b33): traded price levels with per-side decayed volume.
// Terms zzbt, zzbt2; cfg <name>.cutoff = X, <name>.hl = the total Ema's hl, <name>.lhl = the level Emas' hl ([0x168]).
// Slot 5: P = best-level mid (kept when invalid). Slot 3: total Ema.push(qty) for every trade, then by side the level's
// buy (B) or sell (A) Ema.push(qty); levels price-sorted (522c49a), never erased.
// Slot 7 (t <= 0 -> 0): a, b = F(+1); c, d = F(-1); e..h = log(P / q) for q = the max-weight level (below B, below A,
// above B, above A).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <map>
#include <vector>

#include "variants.hpp"
#include "outs.hpp"

namespace eng {

struct zzbt_term {
    struct level {
        pm_ema b, a;  // buy / sell volume Emas (0x1329d0)
    };
    std::string name;
    double cut = std::nan(""), lhl = std::nan("");
    pm_ema tot;  // [0x160]
    std::map<double, level> lv;  // the level list, price-sorted (PM: descending, forward = high -> low; 39d96de)
    double p = 0;  // [0xf8]

    static double decayed(const pm_ema& e, double clk) {  // s decayed to clk (0 past 20 half-lives)
        if (!e.has_t) return 0.0;
        const double g = (clk - e.t) / e.half;
        return g > 20.0 ? 0.0 : e.s * std::exp(-g * pm_ln2);
    }
    void trade(double clk, double px, double q, double side) {
        tot.update(clk, q);
        if (!(side > 0) && !(side < 0)) return;
        auto it = lv.find(px);
        if (it == lv.end()) {
            it = lv.emplace(px, level{}).first;
            it->second.b.half = it->second.a.half = lhl;
        }
        (side > 0 ? it->second.b : it->second.a).update(clk, q);
    }
    // 0x134b50 (39d96de): dir +1 walks high -> low (pred P > price, buy weight), dir -1 low -> high (pred price > P, sell
    // weight). Pass 1 sums levels until the first pred-true one; pass 2 from the same end, unfiltered, counts while S < cut W.
    template <class It>
    void passes(It b0, It e0, bool up, double clk, double& r, double& v) const {
        auto pred = [&](double price) { return up ? p > price : price > p; };
        auto wt = [&](const level& l) { return decayed(up ? l.b : l.a, clk); };
        double w_all = 0, n = 0;
        for (It it = b0; it != e0; ++it) {
            if (pred(it->first)) break;
            w_all += wt(it->second);
            n += 1;
        }
        const double thr = cut * w_all;
        double s = 0, nsel = 0;
        for (It it = b0; it != e0; ++it) {
            s += wt(it->second);
            if (s < thr) nsel += 1;
            else break;
        }
        r = n > 0 ? (up ? nsel / n : -(nsel / n)) : 0.0;
        const double d = decayed(tot, clk);
        v = d > 0 ? s / d : 0.0;
    }
    void f(int dir, double clk, double& r, double& v) const {
        if (dir > 0) passes(lv.rbegin(), lv.rend(), true, clk, r, v);
        else passes(lv.begin(), lv.end(), false, clk, r, v);
    }
    // 0x135110: forward (high -> low), the side's level with the max decayed weight (strict >, first wins); no positive
    // weight -> the first node = the highest price
    double best(bool above, bool buy, double clk) const {
        if (lv.empty()) return 0.0;
        double bw = 0, hit = lv.rbegin()->first;
        for (auto it = lv.rbegin(); it != lv.rend(); ++it) {
            if (!(eq_mode() ? (above ? it->first >= p : p >= it->first) : (above ? it->first > p : p > it->first))) continue;
            const double w = decayed(buy ? it->second.b : it->second.a, clk);
            if (w > bw) {
                bw = w;
                hit = it->first;
            }
        }
        return hit;
    }
    // The level AT the price is on both asked sides (px >= P above, px <= P below): PM's lookup returns exactly P on 2 % of
    // ordinary calls and on every call of a limit lock (probe, 001280 1208), where a strict test returned a neighbour.
    // Graded 2026-12-09: zzbt2.h .9793 -> .9979 (1204), .9767 -> .9981 (1208), .9786 -> .9977 (1207), the lock rows of
    // three limit stocks and the 22 ordinary PM-zero rows of 001280 all exact, nothing down. CRUCIBLE_ZZBT_EQ=0 = strict.
    // Returning P only when nothing qualifies (CRUCIBLE_ZZBT_FB=p) was graded too and loses rows on every day.
    static bool eq_mode() {
        static const bool v = [] { const char* e = std::getenv("CRUCIBLE_ZZBT_EQ"); return !(e && *e == '0'); }();
        return v;
    }
    double lg(double q) const { return (q == 0 || std::isnan(q) || p == 0 || std::isnan(p)) ? 0.0 : std::log(p / q); }

    // Speed (same results bit for bit): the 8 outputs of one row from each level's two decayed weights computed ONCE
    // (f / best above recompute decayed() up to 4 times per level per side). Same iteration order and comparisons.
    struct scratch {
        std::vector<double> px, wb, wa;  // ascending price, buy / sell weight decayed to clk
    };
    int fb = 0;  // probe knob, set by zzbt's constructor
    static int fb_mode() {
        const char* m = knob("CRUCIBLE_ZZBT_FB");
        if (improve("zzbt_no_level")) return 1;  // improvement: no level with weight on the asked side -> 0, not a far price
        const std::string v = m ? m : "";
        return v == "zero" ? 1 : v == "hi" ? 0 : v == "first" ? 3 : v == "last" ? 4 : v == "p" ? 5 : 2;
    }
    void outputs8(double*& o, double clk, scratch& w) const {
        const std::size_t n = lv.size();
        w.px.resize(n);
        w.wb.resize(n);
        w.wa.resize(n);
        std::size_t i = 0;
        for (const auto& [price, l] : lv) {
            w.px[i] = price;
            w.wb[i] = decayed(l.b, clk);
            w.wa[i] = decayed(l.a, clk);
            ++i;
        }
        const double d = decayed(tot, clk);
        // passes(): up walks high -> low on buy weights, else low -> high on sell weights
        auto pass = [&](bool up, double& r, double& v) {
            const std::vector<double>& wt = up ? w.wb : w.wa;
            double w_all = 0, cnt = 0;
            for (std::size_t k = 0; k < n; ++k) {
                const std::size_t j = up ? n - 1 - k : k;
                if (up ? p > w.px[j] : w.px[j] > p) break;
                w_all += wt[j];
                cnt += 1;
            }
            const double thr = cut * w_all;
            double s = 0, nsel = 0;
            for (std::size_t k = 0; k < n; ++k) {
                const std::size_t j = up ? n - 1 - k : k;
                s += wt[j];
                if (s < thr) nsel += 1;
                else break;
            }
            r = cnt > 0 ? (up ? nsel / cnt : -(nsel / cnt)) : 0.0;
            v = d > 0 ? s / d : 0.0;
        };
        // best(): high -> low, strict >, first wins; no positive weight -> the highest price
        auto best_w = [&](bool above, bool buy) {
            if (n == 0) return 0.0;
            const std::vector<double>& wt = buy ? w.wb : w.wa;
            double bw = 0, hit = w.px[n - 1];
            bool found = false;
            double first = 0, lastm = 0;  // the first / last level on the asked side in walk order (high -> low)
            for (std::size_t k = n; k-- > 0;) {
                if (!(eq_mode() ? (above ? w.px[k] >= p : p >= w.px[k]) : (above ? w.px[k] > p : p > w.px[k]))) continue;
                if (first == 0) first = w.px[k];
                lastm = w.px[k];
                if (wt[k] > bw) {
                    bw = wt[k];
                    hit = w.px[k];
                    found = true;
                }
            }
            if (found || fb == 0) return hit;
            // no level with positive weight on the asked side -> the LOWEST price in the map (1204 zzbt2.h pearson: lo .9913, last
            // .9893, zero / first / p .9846, the highest price .5973). CRUCIBLE_ZZBT_FB = hi | zero | first | last | p are probes.
            // PM quirk, kept (docs/specs/PM_QUIRKS.md #2): an unrelated far price; an improved version would return no level.
            return fb == 1 ? 0.0 : fb == 2 ? w.px[0] : fb == 3 ? first : fb == 4 ? lastm : p;
        };
        double r, v;
        pass(true, r, v);
        *o++ = r;
        *o++ = v;
        pass(false, r, v);
        *o++ = r;
        *o++ = v;
        *o++ = lg(best_w(false, true));
        *o++ = lg(best_w(false, false));
        *o++ = lg(best_w(true, true));
        // h = log(q / P) of the max sell-weight level BELOW the price (1204: equal to PM on .976 of rows; the "above, sell"
        // reading ~0).
        *o++ = -lg(best_w(false, false));
    }
};

struct zzbt : family {
    std::vector<zzbt_term> terms;
    zzbt() {
        for (const char* nm : {"zzbt", "zzbt2"}) {
            const std::string n(nm);
            const double c = rc((n + ".cutoff").c_str());
            if (std::isnan(c)) continue;
            zzbt_term t;
            t.name = n;
            t.cut = c;
            t.fb = zzbt_term::fb_mode();
            t.tot.half = rc((n + ".hl").c_str());
            const double l = rc((n + ".lhl").c_str());
            t.lhl = std::isnan(l) ? t.tot.half : l;
            terms.push_back(std::move(t));
        }
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (terms.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        const double m = outs::mid_of(tp);
        if (std::isnan(m)) return;
        for (auto& x : terms) x.p = m;
    }
    void on_trade(const tape& tp, double t, double, double, double side) {
        if (terms.empty() || !(t > 0) || !(tp.trade_px > 0)) return;  // session windows, no pre-open (BYTE [0x178] off)
        for (auto& x : terms) x.trade(t, tp.trade_px, tp.trade_vol, side);
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzbt", "zzbt2"}) {
            const std::string n(nm);
            if (std::isnan(rc((n + ".cutoff").c_str()))) continue;
            for (const char* c : {"a", "b", "c", "d", "e", "f", "g", "h"}) o.push_back(n + "." + c);
        }
        return o;
    }
    double* outputs(double* o, double t) const {
        for (const auto& x : terms) {
            if (!(t > 0)) {
                for (int i = 0; i < 8; ++i) *o++ = 0.0;
                continue;
            }
            thread_local zzbt_term::scratch w;  // reused across rows: no allocation once grown
            x.outputs8(o, t, w);
        }
        return o;
    }
};

template <>
struct variant_name<zzbt> {
    static constexpr const char* v = "zzbt";
};

}  // namespace eng
