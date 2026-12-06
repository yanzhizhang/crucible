// ZZOP intraday outputs a..g (docs/specs/ZZOP.md, complete): order age at the fill, Emas C (all) / A (buy) / B (sell), hl = cfg.
// Priors (t = 0 update) = ZZSQ samplerS ab / a / b, the sod keys zzop.h / i / j (zzop.i / j exact on 1202); zzop2 uses the same
// file (unread: its own ptdata). Order lookup AFTER the book applies the fill (grade Y: zzop.a .037 -> .235, zzop2.b .008 ->
// .155 vs before). Side 1 = rec+0x28 (rec+0x30 grades 0). HELD: the age unit (exchange second of the trade minus the order's).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"
#include "variants.hpp"

namespace eng {

struct zzop : family {
    struct term {
        std::string name;
        pm_ema a, b, c;  // A buy (+0x138), B sell (+0x168), C all (+0x108)
        double la = 0, lb = 0, lc = 0;
        bool seeded = false;
    };
    std::vector<term> terms;
    bool k_other = false, k_pre = false, k_tloc = false;
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzop", "zzop2"})
            if (!std::isnan(rc((std::string(nm) + ".hl").c_str()))) o.emplace_back(nm);
        return o;
    }
    zzop() {
        const char* km = knob("CRUCIBLE_ZZOP");
        const std::string kn(km ? km : "");
        auto has = [&](const char* f) { return kn.find(f) != std::string::npos; };
        k_other = has("other"), k_pre = has("pre"), k_tloc = has("tloc");
        for (const auto& n : names()) {
            term t;
            t.name = n;
            t.a.half = t.b.half = t.c.half = rc((n + ".hl").c_str());
            terms.push_back(std::move(t));
        }
    }
    static double mean(const pm_ema& e, double x) { return e.w != 0 ? e.s / e.w : x; }
    void seed(const tape& tp) {  // one update at t = 0 with each prior; a NaN prior leaves that Ema unseeded
        for (auto& t : terms) {
            if (t.seeded) continue;
            t.seeded = true;
            t.c.update(0.0, tp.op_prior[0]);
            t.a.update(0.0, tp.op_prior[1]);
            t.b.update(0.0, tp.op_prior[2]);
        }
    }
    void on_snap(const tape& tp, double, double, double, double) { seed(tp); }
    void on_order(const tape& tp, double, double, double, double, double) { seed(tp); }
    void on_trade(const tape& tp, double t, double s_ex, double, double side) {
        if (terms.empty()) return;
        seed(tp);
        if (!outs::in_window(tp.ev_lsod) || !(t > 0)) return;  // session gate; t = trading clock of rec+0x18
        double x = 0;
        const bool buy = side > 0, sell = side < 0;
        if (buy || sell) {
            // probes, CRUCIBLE_ZZOP = any of: other (the order on the other side of the record) pre (the order's time as it stood
            // BEFORE the book applied this fill, so an order the fill completes still counts) tloc (age on the local trading clock)
            const bool first = buy != k_other;
            const double no = first ? tp.tr_ano : tp.tr_bno;  // side 1 -> the order at rec+0x28 (ZZOP.md), which the tape calls tr_ano
            if (!(no > 0)) return;
            auto it = tp.book.orders.find(static_cast<std::int64_t>(no));  // looked up after the book applies the fill
            double os = it == tp.book.orders.end() ? std::nan("") : it->second.s;
            if (k_pre) os = first ? tp.tr_a_os : tp.tr_b_os;
            if (std::isnan(os)) return;  // not in the order table: no update at all
            x = s_ex - os;
            if (k_tloc) {
                if (it == tp.book.orders.end()) return;
                x = t - it->second.t;
            }
        }
        for (auto& tm : terms) {
            if (buy) {
                tm.a.update(t, x);
                tm.la = x - mean(tm.a, x);
            } else if (sell) {
                tm.b.update(t, x);
                tm.lb = x - mean(tm.b, x);
            }
            tm.c.update(t, x);
            tm.lc = x - mean(tm.c, x);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& n : names())
            for (const char* c : {"a", "b", "c", "d", "e", "f", "g"}) o.push_back(n + "." + c);
        return o;
    }
    double* outputs(double* o, double) const {  // the spec gives no pre-open zeroing for ZZOP
        for (const auto& t : terms) {
            const double a = t.a.w != 0 ? t.a.s / t.a.w : 0.0, b = t.b.w != 0 ? t.b.s / t.b.w : 0.0,
                         c = t.c.w != 0 ? t.c.s / t.c.w : 0.0;
            *o++ = a;
            *o++ = b;
            *o++ = c;
            *o++ = a != 0 ? t.la / a : 0.0;
            *o++ = b != 0 ? t.lb / b : 0.0;
            *o++ = c != 0 ? t.lc / c : 0.0;
            *o++ = (a == 0 && b == 0) ? 0.0 : (b - a) / (a + b);
        }
        return o;
    }
};

template <>
struct variant_name<zzop> {
    static constexpr const char* v = "zzop";
};

}  // namespace eng
