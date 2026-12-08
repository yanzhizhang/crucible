// ZZKO, ZZOW (docs/specs/ZZKO.md, ZZOW.md): one-output EMA imbalances (ZZKP / ZZAV live in outs.hpp).
// Ema layout (hl, wgt, sum, t): ZZKO's slot 7 reads the raw sum decayed to now (ema_decayed_sum); ZZOW reads sum / wgt.
// ZZKO: per trade, r = fmod(local second, 60) > fxs -> clear both sums, skip; else add price * qty by side, x =
//       (S1 - S0) / (S1 + S0) (non-finite -> 0, clip [-3, 3]), push. cfg zzko.hl, zzko.fxs.
// ZZOW: per snapshot, S = sum over the book's levels (best = 1) of count / i (dir "ns") or log1p(qty) / i ("s"),
//       x = (S_bid - S_ask) / (S_bid + S_ask) (sides read: lvlPlain +0x10 asks / +0x28 bids), push; out = Ema mean. Two terms: zzow (dir "s" -> mode 1, log1p qty) and
//       zzow2 (dir "ns" -> mode 0, count) (ctor 0xfed1f..0xfed66, read); cfg <term>.hl. Held: the x = 0 pre-open path and the both-empty NaN branch.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzko : family {
    bool ko = false, ow = false;
    double fxs = 0, s0 = 0, s1 = 0;  // ZZKO [0x108] sell, [0x110] buy
    pm_ema eko;
    struct ow_term {
        bool lq;  // mode 1: log1p(qty), mode 0: count
        pm_ema e;
    };
    std::vector<ow_term> ows;
    zzko() {
        const double h1 = rc("zzko.hl");
        ko = !std::isnan(h1);
        eko.half = h1;
        const double f = rc("zzko.fxs");
        fxs = std::isnan(f) ? 60.0 : f;
        for (const auto& [nm, lq] : {std::pair<const char*, bool>{"zzow", true}, {"zzow2", false}}) {
            const double h = rc((std::string(nm) + ".hl").c_str());
            if (std::isnan(h)) continue;
            ow_term o;
            o.lq = lq;
            o.e.half = h;
            ows.push_back(o);
        }
        ow = !ows.empty();
    }
    void on_trade(const tape& tp, double t, double, double amt, double side) {
        if (!ko || !(t > 0)) return;
        if (std::fmod(tp.ev_lsod, 60.0) > fxs) {  // the record's local time, as the trading clock (rings5: drift with exchange s)
            s0 = s1 = 0;
            return;
        }
        const double a = amt;  // raw price x qty (vol * price == price * qty exactly); a 0-price trade adds 0
        if (side > 0) s1 += a;
        else if (side < 0) s0 += a;
        double x = (s1 - s0) / (s1 + s0);
        if (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) x = 0.0;
        x = std::min(3.0, std::max(-3.0, x));
        eko.update(t, x);
    }
    static double side_sum(const tape& tp, hob::side_t sd, bool lq) {
        double S = 0;
        int i = 0;
        tp.book.levels(sd, -1, [&](double, double q, int cnt, const hob::level&) {
            ++i;
            S += (lq ? std::log1p(q) : static_cast<double>(cnt)) / static_cast<double>(i);
        });
        return S;
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!ow || !outs::in_window(lsod) || !(t > 0)) return;
        for (auto& w : ows) {
            const double sa = side_sum(tp, hob::ask, w.lq), sb = side_sum(tp, hob::bid, w.lq);
            w.e.update(t, (sb - sa) / (sb + sa));  // (S_bid - S_ask) / (..): lvlPlain +0x10 = asks, +0x28 = bids (read)
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzko.hl"))) o.emplace_back("zzko");
        if (!std::isnan(rc("zzow.hl"))) o.emplace_back("zzow");
        if (!std::isnan(rc("zzow2.hl"))) o.emplace_back("zzow2");
        return o;
    }
    double* outputs(double* o, double t) const {
        const bool on = t > 0;
        if (ko) *o++ = on ? ema_decayed_sum(eko, t) : 0.0;
        for (const auto& w : ows) *o++ = (on && w.e.w != 0) ? w.e.s / w.e.w : 0.0;
        return o;
    }
};

}  // namespace eng
