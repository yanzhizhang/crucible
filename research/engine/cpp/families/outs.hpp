// outs: model-column outputs (slot 7) of the classes decoded in docs/specs, each with the state its own slots keep.
// Per-term settings come from the private constants (runtime_consts); a term without its keys is skipped.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "base.hpp"
#include "decoded.hpp"

namespace eng {

// ZZVM (docs/specs/ZZVM.md): running VWAP since the open over its trade-clock average; out = V / E.
struct zzvm_term {
    std::string name;
    pm_ema e;
    double a = 0, q = 0;
    void trade(double t, double px, double qty) {
        a += px * qty;
        q += qty;
        if (q > 0) e.update(t, a / q);
    }
    double out(double t) const {
        if (!(t > 0) || !(q > 0) || !e.has_t || e.w == 0) return 0.0;
        return (a / q) / (e.s / e.w);
    }
};

// ZZHT (docs/specs/ZZHT.md): N-snapshot ring sums of the cumulative buy / sell notional; out = (sumA - sumB) / (sumA + sumB).
struct zzht_term {
    std::string name;
    std::vector<double> ra, rb;
    std::size_t n = 0, cur = 0, fill = 0;
    double buy = 0, sell = 0, sa = 0, sb = 0;
    void trade(double px, double qty, double side) {
        if (side < 0) sell += px * qty;  // side byte 0xff
        else if (side > 0) buy += px * qty;
    }
    void snap() {
        if (n == 0) return;
        sa += buy - ra[cur];
        sb += sell - rb[cur];
        ra[cur] = buy;
        rb[cur] = sell;
        cur = (cur + 1) % n;
        if (fill < n) ++fill;
    }
    double out(double t) const {
        if (!(t > 0) || fill < n || n == 0) return 0.0;
        double s = sa + sb;
        return std::fabs(s) <= 1e-5 ? 0.0 : (sa - sb) / s;
    }
};

// ZZEU (docs/specs/ZZEU.md): depth over the cfg level list, summed over the last N snapshots and scaled by the current
// best-level size, as a side imbalance. Arrays read as V1 = bid qty (rec+0x50), V2 = ask qty (rec+0x38), assuming +0x08 = ask.
struct zzeu_term {
    std::string name;
    std::vector<int> lvl;
    std::vector<double> ra, rb;
    std::size_t n = 0, cur = 0, fill = 0;
    double sa = 0, sb = 0, top1 = 0, top2 = 0;
    void snap(const tape& tp) {
        if (n == 0) return;
        double a = 0, b = 0;
        for (int i : lvl) {
            double x = tp.lv_bid_q(i), y = tp.lv_ask_q(i);
            if (!std::isnan(x)) a += x;  // a missing level counts as absent (PM skips indices past the level count)
            if (!std::isnan(y)) b += y;
        }
        sa += a - ra[cur];
        sb += b - rb[cur];
        ra[cur] = a;
        rb[cur] = b;
        cur = (cur + 1) % n;
        if (fill < n) ++fill;
        double x1 = tp.lv_bid_q(0), y1 = tp.lv_ask_q(0);
        top1 = std::isnan(x1) ? 0.0 : x1;
        top2 = std::isnan(y1) ? 0.0 : y1;
    }
    double out(double t) const {
        if (!(t > 0) || n == 0 || top1 == 0 || top2 == 0) return 0.0;
        double a = sa / top1, b = sb / top2, s = a + b;
        if (s == 0 || std::isnan(s) || std::fabs(s) > 1.7976931348623157e308) return 0.0;
        return (a - b) / s;
    }
};

struct outs : family {
    static constexpr const char* stem = "outs";
    static constexpr status st = status::guessed;
    std::vector<zzvm_term> vm;
    std::vector<zzht_term> ht;
    std::vector<zzeu_term> eu;
    double t_max = rc("window.t_max");
    // terms named by "<name>.<key>" constants: zzvm* with .hl, zzht* with .bts (its cfg key)
    static std::vector<std::string> terms(const char* prefix, const char* key) {
        std::vector<std::string> out;
        const std::string suf = std::string(".") + key;
        for (const auto& [k, x] : runtime_consts())
            if (k.rfind(prefix, 0) == 0 && k.size() > suf.size() && k.compare(k.size() - suf.size(), suf.size(), suf) == 0)
                out.push_back(k.substr(0, k.size() - suf.size()));
        return out;
    }
    outs() {
        for (const auto& nm : terms("zzvm", "hl")) {
            zzvm_term v;
            v.name = nm;
            v.e.half = rc((nm + ".hl").c_str());
            vm.push_back(v);
        }
        for (const auto& nm : terms("zzht", "bts")) {
            zzht_term h;
            h.name = nm;
            h.n = static_cast<std::size_t>(rc((nm + ".bts").c_str()));
            h.ra.assign(h.n, 0.0);
            h.rb.assign(h.n, 0.0);
            ht.push_back(h);
        }
        for (const auto& nm : terms("zzeu", "bts")) {  // <term>.bts = ring length, <term>.lvlIdxList.<j> = the cfg level indices (0-based)
            zzeu_term e;
            e.name = nm;
            e.n = static_cast<std::size_t>(rc((nm + ".bts").c_str()));
            for (int j = 0; j < 10; ++j) {
                double v = rc((nm + ".lvlIdxList." + std::to_string(j)).c_str());
                if (!std::isnan(v) && v >= 0 && v < 10) e.lvl.push_back(static_cast<int>(v));
            }
            e.ra.assign(e.n, 0.0);
            e.rb.assign(e.n, 0.0);
            eu.push_back(e);
        }
    }
    static bool in_window(double lsod) { return (34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150); }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!in_window(lsod) || !(t > 0)) return;
        for (auto& h : ht) h.snap();
        for (auto& e : eu) e.snap(tp);
    }
    void on_trade(const tape& tp, double t, double, double amt, double side) {
        if (!(t > 0) || !(t <= t_max) || !(tp.trade_px > 0)) return;  // session gate (the trade hook has no local time)
        double qty = amt / tp.trade_px;
        for (auto& v : vm) v.trade(t, tp.trade_px, qty);
        for (auto& h : ht) h.trade(tp.trade_px, qty, side);
    }
    // the model columns this family emits, in a fixed order (mark_keys / mark_values)
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : terms("zzvm", "hl")) o.push_back(nm);
        for (const auto& nm : terms("zzht", "bts")) o.push_back(nm);
        for (const auto& nm : terms("zzeu", "bts")) o.push_back(nm);
        return o;
    }
    void outputs(double* o, double t) const {
        for (const auto& v : vm) *o++ = v.out(t);
        for (const auto& h : ht) *o++ = h.out(t);
        for (const auto& e : eu) *o++ = e.out(t);
    }
    void dump(std::string& o, const tape&) {
        for (const auto& v : vm) put(o, v.name + ".out", v.out(1.0));
        for (const auto& h : ht) put(o, h.name + ".out", h.out(1.0));
        for (const auto& e : eu) put(o, e.name + ".out", e.out(1.0));
    }
};

}  // namespace eng
