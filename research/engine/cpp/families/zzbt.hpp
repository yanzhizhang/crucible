// ZZBT (docs/specs/ZZBT.md, closed 2026-12-03, 8a0e373 + 6f76b33): traded price levels with per-side decayed volume.
// Terms zzbt, zzbt2; cfg <name>.cutoff = X, <name>.hl = the total Ema's hl, <name>.lhl = the level Emas' hl ([0x168]).
// Slot 5: P = best-level mid (kept when invalid). Slot 3: total Ema.push(qty) for every trade, then by side the level's
// buy (B) or sell (A) Ema.push(qty); levels kept in first-trade order, never erased.
// Slot 7 (t <= 0 -> 0): a, b = F(+1); c, d = F(-1); e..h = log(P / q) for q = the max-weight level (below B, below A,
// above B, above A).
#pragma once

#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzbt_term {
    struct level {
        double price = 0;
        pm_ema b, a;  // buy / sell volume Emas (0x1329d0)
    };
    std::string name;
    double cut = std::nan(""), lhl = std::nan("");
    pm_ema tot;  // [0x160]
    std::vector<level> lv;  // the std::list, oldest first
    std::unordered_map<double, size_t> at;
    double p = 0;  // [0xf8]

    static double decayed(const pm_ema& e, double clk) {  // s decayed to clk (0 past 20 half-lives)
        if (!e.has_t) return 0.0;
        const double g = (clk - e.t) / e.half;
        return g > 20.0 ? 0.0 : e.s * std::exp(-g * 0.6931471805599453);
    }
    void trade(double clk, double px, double q, double side) {
        tot.update(clk, q);
        if (!(side > 0) && !(side < 0)) return;
        auto it = at.find(px);
        size_t i;
        if (it == at.end()) {
            i = lv.size();
            lv.push_back(level{});
            lv[i].price = px;
            lv[i].b.half = lv[i].a.half = lhl;
            at.emplace(px, i);
        } else {
            i = it->second;
        }
        (side > 0 ? lv[i].b : lv[i].a).update(clk, q);
    }
    // 0x134b50: dir +1 = levels below P with the buy weight, dir -1 = above P with the sell weight; both passes newest first
    void f(int dir, double clk, double& r, double& v) const {
        const bool up = dir > 0;
        double w_all = 0;
        for (size_t k = lv.size(); k-- > 0;) w_all += decayed(up ? lv[k].b : lv[k].a, clk);
        const double n = static_cast<double>(lv.size()), thr = cut * w_all;
        double s = 0, nsel = 0;
        for (size_t k = lv.size(); k-- > 0;) {
            const level& l = lv[k];
            if (!(up ? p > l.price : l.price > p)) continue;
            s += decayed(up ? l.b : l.a, clk);
            if (s < thr) nsel += 1;
            else break;
        }
        r = n > 0 ? (up ? nsel / n : -(nsel / n)) : 0.0;
        const double d = decayed(tot, clk);
        v = d > 0 ? s / d : 0.0;
    }
    // 0x135110: the price of the side's level with the max decayed weight (strict >, first wins, oldest first)
    double best(bool above, bool buy, double clk) const {
        if (lv.empty()) return 0.0;
        double bw = 0;
        const level* hit = nullptr;
        for (const level& l : lv) {
            if (!(above ? l.price > p : p > l.price)) continue;
            const double w = decayed(buy ? l.b : l.a, clk);
            if (w > bw) {
                bw = w;
                hit = &l;
            }
        }
        return hit ? hit->price : lv.front().price;
    }
    double lg(double q) const { return (q == 0 || std::isnan(q) || p == 0 || std::isnan(p)) ? 0.0 : std::log(p / q); }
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
            double r, v;
            x.f(+1, t, r, v);
            *o++ = r;
            *o++ = v;
            x.f(-1, t, r, v);
            *o++ = r;
            *o++ = v;
            *o++ = x.lg(x.best(false, true, t));
            *o++ = x.lg(x.best(false, false, t));
            *o++ = x.lg(x.best(true, true, t));
            *o++ = x.lg(x.best(true, false, t));
        }
        return o;
    }
};

}  // namespace eng
