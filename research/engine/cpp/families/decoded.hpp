// decoded: the averages read from the runtime's own update slots (zzhj.p, zztx.r, zzeb.r, zzui.k / zzui.r / zzui.er, zzcb.r).
// Their constants (half-lives, slot steps and counts, the adaptive average's window) live in a private key<TAB>value file
// named by $CRUCIBLE_RUNTIME_CONSTS, kept off git; without it the family is inert and dumps nothing.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "base.hpp"

namespace eng {

// The private constants, read once; empty when the env var is unset or the file is missing.
inline const std::map<std::string, double>& runtime_consts() {
    static const std::map<std::string, double> m = [] {
        std::map<std::string, double> out;
        const char* p = std::getenv("CRUCIBLE_RUNTIME_CONSTS");
        if (!p) return out;
        std::ifstream f(p);
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            std::string k;
            double v;
            if (ss >> k >> v) out[k] = v;
        }
        return out;
    }();
    return m;
}

inline double rc(const char* key) {
    const auto& m = runtime_consts();
    auto it = m.find(key);
    return it == m.end() ? std::nan("") : it->second;
}

// The runtime's half-life average: time runs through max(), a gap over 20 half-lives restarts it, tiny sums snap to 0.
struct pm_ema {
    double half = std::nan(""), s = 0, w = 0, t = 0;
    bool has_t = false;
    void update(double now, double x) {
        if (std::isnan(x) || std::isnan(now)) return;
        double nl = has_t && t > now ? t : now;
        // t == NaN with has_t: a state whose time restarts at its first update (no decay then)
        double g = has_t && !std::isnan(t) ? (nl - t) / half : 0.0;
        double d = has_t ? (g > 20.0 ? 0.0 : std::exp(-g * pm_ln2)) : 0.0;
        w = w * d + 1.0;
        s = s * d + x;
        if (std::fabs(s) < 1e-10) s = 0.0;
        t = nl;
        has_t = true;
    }
    void dump(std::string& o, const std::string& key) const {
        if (!has_t) return;
        put(o, key + ".sum", s);
        put(o, key + ".wgt", w);
        put(o, key + ".t", t);
    }
};

// The carried (loadCp) Ema: sum and wgt are loaded verbatim, the time as t_saved - 14220 (PM's dump of a 1204 replay cut at
// 09:31, 300 stocks: seed.t - dump.t = 14220.0 exactly for every Ema not yet pushed past it). With t_new = max(t_last, clock)
// the carried state takes no decay until today's session clock passes that value (~310 s for the snapshot Emas saved at
// 15:02, ~184 s for the trade Emas saved at 15:00); pushes before it only add.
inline void carry_time(pm_ema& e, double saved) { e.t = saved - 14220.0; }

// A decoded family's carried Ema in the day-end state, under PM's dumpCp key names <prefix>.sum / .wgt / .t (the names it seeds
// from). main.cpp's dump() lets these win over a rule Ema of the same name.
inline void put_ema(std::string& o, const std::string& prefix, const pm_ema& e) {
    put(o, prefix + ".sum", e.s);
    put(o, prefix + ".wgt", e.w);
    if (e.has_t) put(o, prefix + ".t", e.t);
}

// First snapshot of each new slot of a fixed-count grid (the runtime's slot samplers: no update past the last slot).
struct slot_first {
    double step = std::nan(""), count = 0;
    long last = -1;
    bool take(double t) {
        if (!(t > 0) || std::isnan(step)) return false;
        long k = static_cast<long>(std::floor(t / step));
        if (k <= last || k >= count) return false;
        last = k;
        return true;
    }
};

struct decoded : family {
    static constexpr const char* stem = "decoded";
    static constexpr status st = status::guessed;
    bool on = !runtime_consts().empty();
    pm_ema hj, tx, eb1, eb2, ui, cb;
    slot_first hj_slot, ui_slot;
    long ui_lp_k = -1;
    double hj_prev = 0, hj_last = std::nan(""), amt_now = std::nan(""), kama = std::nan(""), ui_er = std::nan("");
    // zzcb (slots 3 / 5 @ d2760 / d3a00): [+0xf8] summed level-1 size, [+0x100] its level-1 price, [+0x108] summed sell amount
    double cb_q = 0, cb_px = std::nan(""), cb_sell = 0;
    bool cb_bid = [] { const char* s = std::getenv("CRUCIBLE_ZZCB_SIDE"); return s && std::string(s) == "bid"; }();  // side probe; default ask
    std::vector<double> hj_cy = std::vector<double>(16, 0.0);  // yesterday's zzhj.c.* (.jz loadCp: 152 on 1130; CRUCIBLE_HJ_PREV: 16)
    void seed_hj(const std::vector<double>* row) {  // the .jz table zzhj.c.0..N-1 (slot 5 0xe71e0 reads v[k], vector [0x170])
        std::vector<double> v;
        for (int i = 0;; ++i) {
            const double x = seed_of(row, "zzhj.c." + std::to_string(i));
            if (std::isnan(x) && seed_index().find("zzhj.c." + std::to_string(i)) == seed_index().end()) break;
            v.push_back(std::isnan(x) ? 0.0 : x);
        }
        if (!v.empty()) hj_cy = std::move(v);
    }
    // PM's loadCp for the decoded Emas, as for the rule Emas: sum / wgt verbatim, t = saved - 14220 (carry_time). Unseeded, the
    // 1204 cuts read zzhj.p.wgt PM / ours x14.9 at 09:30:03, x1.016 at 10:00, x1.0000001 at 11:30 (t exact): the missing carry.
    void seed_emas(const std::vector<double>* row) {
        auto ld = [&](pm_ema& e, const std::string& k) {
            const double s = seed_of(row, k + ".sum"), w = seed_of(row, k + ".wgt"), t = seed_of(row, k + ".t");
            if (std::isnan(s) || std::isnan(w) || std::isnan(t)) return;
            e.s = s;
            e.w = w;
            carry_time(e, t);
            e.has_t = true;
        };
        ld(hj, "zzhj.p");
        ld(tx, "zztx.r");
        ld(eb1, "zzeb.p");  // the price average whose sum divides zzeb.r's input
        ld(eb2, "zzeb.r");
        ld(ui, "zzui.r");
        ld(cb, "zzcb.r");
        // zzui's sampler: the Kaufman level zzui.k carries; the sample window zzui.r.0.. does not (PM's 1204 dump at 09:30:03:
        // zzui.k == seed on 300 / 300 stocks, the window all 0 on 300 / 300 while the seed's is full). Only its size is taken.
        if (const double k = seed_of(row, "zzui.k"); !std::isnan(k)) kama = k;
        while (!std::isnan(seed_of(row, "zzui.r." + std::to_string(ui_cap)))) ++ui_cap;
    }
    std::size_t ui_cap = 0;  // the window's dumped size (PM dumps unfilled positions as 0)
    double hj_acc1 = 0, hj_acc2 = 0;  // [+0x100]: sum of x * log(mid / c_yesterday[idx]); 1 = idx on the 30 s slot, 2 = quarter-hour index
    std::deque<double> ui_win, ui_lp;  // ui_lp: the |lp probe, the snapshot price instead of the mid
    double kama_lp = std::nan(""), er_lp = std::nan(""), er_lp10 = std::nan("");
    double buy_q = 0, buy_a = 0, sell_q = 0, sell_a = 0;
    decoded() {
        hj.half = rc("zzhj.p.half");
        hj_slot.step = rc("zzhj.p.step");
        hj_slot.count = rc("zzhj.p.count");
        tx.half = rc("zztx.r.half");
        eb1.half = rc("zzeb.p.half");
        eb2.half = rc("zzeb.r.half");
        ui.half = rc("zzui.r.half");
        ui_slot.step = rc("zzui.step");
        ui_slot.count = rc("zzui.count");
        cb.half = rc("zzcb.r.half");
    }
    double am_lo = rc("window.am_open"), am_hi = rc("window.am_close"), pm_lo = rc("window.pm_open"), pm_hi = rc("window.pm_close");
    double t_max = rc("window.t_max");  // the same close on the trading clock, for the trade hook (it has no local time of day)
    bool in_window(double lsod) const { return (am_lo <= lsod && lsod <= am_hi) || (pm_lo <= lsod && lsod <= pm_hi); }
    // The runtime's price: the mid when both sides quote (and do not cross), else the side that quotes, else the snapshot price.
    static double px_of(const tape& t) {
        bool b = !std::isnan(t.bid), a = !std::isnan(t.ask);
        if (b && a && t.ask >= t.bid) return (t.bid + t.ask) / 2;
        if (a) return t.ask;
        if (b) return t.bid;
        return t.snap_px;
    }
    void on_snap(const tape& tp, double t, double, double lsod, double amount) {
        if (!on || !in_window(lsod) || !(t > 0)) return;
        double px = px_of(tp);
        amt_now = amount;
        if (hj_slot.take(t)) {  // zzhj.p: amount since the previous update, at the first snapshot of each slot
            hj_last = amount - hj_prev;
            if (!std::isnan(px) && px > 0 && hj_last > 0) {
                long i1 = static_cast<long>(std::floor(t / hj_slot.step));
                long i2 = static_cast<long>(std::floor((t + 30.0) / 900.0));
                if (i1 >= 0 && i1 < static_cast<long>(hj_cy.size()) && hj_cy[i1] > 1e-10) hj_acc1 += hj_last * std::log(px / hj_cy[i1]);
                if (i2 >= 0 && i2 < static_cast<long>(hj_cy.size()) && hj_cy[i2] > 1e-10) hj_acc2 += hj_last * std::log(px / hj_cy[i2]);
            }
            hj.update(t, hj_last);
            hj_prev = amount;
        }
        if (!std::isnan(px)) {  // zzeb.r: -p log2 p, p = the price over the 100 s price average's sum just updated
            eb1.update(t, px);
            double p = eb1.s != 0 ? px / eb1.s : std::nan("");
            if (p > 0) eb2.update(t, -p * std::log2(p));
        }
        double q = cb_bid ? tp.bid_q : tp.ask_q;  // zzcb.r: summed level-1 size x that level's price / summed sell amount
        if (!std::isnan(q)) {
            if (q > 0) {
                cb_q += q;
                cb_px = cb_bid ? tp.bid : tp.ask;
            }
            if (cb_sell != 0) cb.update(t, cb_q * cb_px / cb_sell);
        }
        if (!std::isnan(px) && ui_slot.take(t)) {  // zzui: Kaufman adaptive average on the slot samples, then its average
            std::size_t n = static_cast<std::size_t>(rc("zzui.window"));
            double f = 2.0 / (rc("zzui.fast") + 1), sl = 2.0 / (rc("zzui.slow") + 1);
            ui_win.push_back(px);
            if (ui_win.size() > n + 1) ui_win.pop_front();
            if (std::isnan(kama) || ui_win.size() <= n) {
                if (std::isnan(kama)) kama = px;
            } else {
                double path = 0;
                for (std::size_t i = 1; i < ui_win.size(); ++i) path += std::fabs(ui_win[i] - ui_win[i - 1]);
                double er = path > 0 ? std::fabs(px - ui_win.front()) / path : 0.0;
                ui_er = er;  // zzui.er = [+0x108], the efficiency ratio of the last step
                double sc = er * (f - sl) + sl;
                kama += sc * sc * (px - kama);
                ui.update(t, kama);  // only on a full window: PM's zzui.r takes no push before 09:31 (the window refills from empty)
            }
        }
        if (!std::isnan(tp.snap_px) && ui_slot.last >= 0 && ui_lp_k != ui_slot.last) {  // the same slots, the snapshot price
            ui_lp_k = ui_slot.last;
            std::size_t n = static_cast<std::size_t>(rc("zzui.window"));
            double f = 2.0 / (rc("zzui.fast") + 1), sl = 2.0 / (rc("zzui.slow") + 1), px2 = tp.snap_px;
            ui_lp.push_back(px2);
            if (ui_lp.size() > n + 1) ui_lp.pop_front();
            if (std::isnan(kama_lp)) kama_lp = px2;
            if (ui_lp.size() == n + 1) {
                double path = 0, path10 = 0;
                for (std::size_t i = 1; i < ui_lp.size(); ++i) path += std::fabs(ui_lp[i] - ui_lp[i - 1]);
                for (std::size_t i = 2; i < ui_lp.size(); ++i) path10 += std::fabs(ui_lp[i] - ui_lp[i - 1]);
                er_lp = path > 0 ? std::fabs(px2 - ui_lp.front()) / path : 0.0;
                er_lp10 = path10 > 0 ? std::fabs(px2 - ui_lp[1]) / path10 : 0.0;  // a 10-value window
                double sc = er_lp * (f - sl) + sl;
                kama_lp += sc * sc * (px2 - kama_lp);
            }
        }
    }
    void on_trade(const tape& tp, double t, double, double amt, double side) {
        if (!on || !(t > 0) || !(t <= t_max) || !(tp.trade_px > 0)) return;  // zztx.r: the cumulative sell VWAP minus the buy VWAP
        if (side < 0) cb_sell += amt;  // zzcb slot 3: side byte 0xff adds price x qty
        double q = amt / tp.trade_px;
        if (side > 0) {
            buy_q += q;
            buy_a += amt;
        } else if (side < 0) {
            sell_q += q;
            sell_a += amt;
        }
        if (buy_q > 0 && sell_q > 0) tx.update(t, sell_a / sell_q - buy_a / buy_q);
    }
    // ZZHJ term output (slot 7 @ e5150): [+0x100] / (s / w) of the zzhj.p average = its last input over its mean (0 before 09:30).
    double hj_out_last() const { return (hj.has_t && hj.w != 0 && hj.s != 0) ? hj_last / (hj.s / hj.w) : std::nan(""); }
    double hj_out1() const { return (hj.has_t && hj.w != 0 && hj.s != 0) ? hj_acc1 / (hj.s / hj.w) : std::nan(""); }
    // Model column zzhj, slot 7 0xe5150 (read on screen 2026-12-04): t <= 0 -> 0; weight [0x120] == 0 or mean == 0 -> NOT
    // written (previous value kept); else [0x100] / (sum [0x128] / weight). [0x100] = hj_acc1 (slot 5 0xe71e0: += delta amount
    // * log(px / v[k]), k = the zzhj.p slot index). Open: PM's px (rec+0x60, else book mid, else rec+0x58) vs our snapshot price.
    mutable double hj_hold = 0.0;
    double hj_model(double tm) const {
        if (!(tm > 0)) return hj_hold = 0.0;
        if (hj.w == 0) return hj_hold;
        const double m = hj.s / hj.w;
        if (m == 0) return hj_hold;
        return hj_hold = hj_acc1 / m;
    }
    double hj_out2() const { return (hj.has_t && hj.w != 0 && hj.s != 0) ? hj_acc2 / (hj.s / hj.w) : std::nan(""); }
    double hj_out_now() const { return (hj.has_t && hj.w != 0 && hj.s != 0) ? (amt_now - hj_prev) / (hj.s / hj.w) : std::nan(""); }
    void dump(std::string& o, const tape&) {
        if (!on) return;
        hj.dump(o, "zzhj.p");
        tx.dump(o, "zztx.r");
        eb1.dump(o, "zzeb.p");
        eb2.dump(o, "zzeb.r");
        ui.dump(o, "zzui.r");
        for (std::size_t i = 0; i < std::max(ui_cap, ui_win.size()); ++i) put(o, "zzui.r." + std::to_string(i), i < ui_win.size() ? ui_win[i] : 0.0);
        if (!std::isnan(kama)) put(o, "zzui.k", kama);
        if (!std::isnan(ui_er)) put(o, "zzui.er", ui_er);
        if (!std::isnan(er_lp)) put(o, "zzui.er|lp", er_lp);
        if (!std::isnan(er_lp10)) put(o, "zzui.er|lp10", er_lp10);
        if (!std::isnan(kama_lp)) put(o, "zzui.k|lp", kama_lp);
        cb.dump(o, "zzcb.r");
    }
};

}  // namespace eng
