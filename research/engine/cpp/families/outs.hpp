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

// ZZHT (docs/specs/ZZHT.md): N-snapshot ring sums of the cumulative buy / sell notional; out = (ΣA - ΣB) / (ΣA + ΣB).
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

struct outs : family {
    static constexpr const char* stem = "outs";
    static constexpr status st = status::guessed;
    std::vector<zzvm_term> vm;
    std::vector<zzht_term> ht;
    double t_max = rc("window.t_max");
    // terms named by "<name>.<key>" constants: zzvm* with .hl, zzht* with .n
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
        for (const auto& nm : terms("zzht", "n")) {
            zzht_term h;
            h.name = nm;
            h.n = static_cast<std::size_t>(rc((nm + ".n").c_str()));
            h.ra.assign(h.n, 0.0);
            h.rb.assign(h.n, 0.0);
            ht.push_back(h);
        }
    }
    static bool in_window(double lsod) { return (34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150); }
    void on_snap(const tape&, double t, double, double lsod, double) {
        if (!in_window(lsod) || !(t > 0)) return;
        for (auto& h : ht) h.snap();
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
        for (const auto& nm : terms("zzht", "n")) o.push_back(nm);
        return o;
    }
    void outputs(double* o, double t) const {
        for (const auto& v : vm) *o++ = v.out(t);
        for (const auto& h : ht) *o++ = h.out(t);
    }
    void dump(std::string& o, const tape&) {
        for (const auto& v : vm) put(o, v.name + ".out", v.out(1.0));
        for (const auto& h : ht) put(o, h.name + ".out", h.out(1.0));
    }
};

}  // namespace eng
