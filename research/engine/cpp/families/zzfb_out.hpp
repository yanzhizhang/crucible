// ZZFB outputs (docs/specs/ZZFB.md, slots 5 / 6 / 7 read 2026-12-04): the stock's share of two index instruments' turnover.
// Slot 5: tod windows 09:30-11:32:30 / 13:00-15:02:30, F = rec+0x30 (cumulative amount), binned (0x133d50, width <term>.blen).
// Slot 6: index records A / B (r246: CSI 300 = 399300, CSI 500 = 399905, SZ copies; which is A is irrelevant to the sum),
// v = rec+0x30 > 0, binned. Slot 7: e <= 0 -> 0; k = floor(e / w) out of range -> outputs kept; out[0] = 800 F / (A + B),
// out[1] = 800 F[k] / (A[k] + B[k]), 0 on a zero sum. HELD: the A / B names (registry 1b7e10 unread), byte flags [0x1e0] (bins
// on) / [0x1e1] (pre-open) taken as on / off, forH's session check on index records not applied.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "zzzl.hpp"

namespace eng {

struct zzfb_pm : family {
    struct term {
        std::string name;
        zzzl_bins sf, sa, sb;
        mutable double o0 = 0, o1 = 0;
    };
    std::vector<term> terms;
    double F = 0, A = 0, B = 0;
    static constexpr double code_a = 399300, code_b = 399905;  // both SZ (market 2); 000300.SH arrives as code 300, market 1
    // slot 6 v = the index's cumulative AMOUNT (1203: PM / engine ~1 with amounts, so the SZ index copies arrive as snapshot records,
    // rec+0x30 = amount); probe CRUCIBLE_ZZFB_V=level (index-record layout, QTAPI_LAYOUT.md)
    static double index_v(double amount, double level) {
        static const bool lvl = [] { const char* e = std::getenv("CRUCIBLE_ZZFB_V"); return e && std::string(e) == "level"; }();
        return lvl ? level : amount;
    }
    // denominator = 399300 only by default (FB3 on 1203: zzfb2.a exact .99934 -- PM's B instrument never arrives on this feed);
    // probe CRUCIBLE_ZZFB_SUM = ab (both) / b (399905 only)
    static int sum_mode() {
        static const int m = [] { const char* e = std::getenv("CRUCIBLE_ZZFB_SUM"); return !e ? 1 : std::string(e) == "ab" ? 0 : std::string(e) == "b" ? 2 : 1; }();
        return m;
    }
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzfb", "zzfb2"})
            if (!std::isnan(rc((std::string(nm) + ".blen").c_str()))) o.emplace_back(nm);
        return o;
    }
    zzfb_pm() {
        for (const auto& n : names()) {
            term t;
            t.name = n;
            const double w = rc((n + ".blen").c_str());
            t.sf.init(w);
            t.sa.init(w);
            t.sb.init(w);
            terms.push_back(std::move(t));
        }
    }
    static double elapsed(double tod) {  // trading seconds since 09:30, frozen at 7200 over lunch
        return tod < 41400.0 ? tod - 34200.0 : (tod > 46800.0 ? tod - 39600.0 : 7200.0);
    }
    void on_snap(const tape& tp, double, double, double lsod, double amount) {
        if (terms.empty()) return;
        if (!((34199.99999 <= lsod && lsod <= 41550.0) || (46799.99999 <= lsod && lsod <= 54150.0))) return;
        const double e = elapsed(lsod);
        if (!(e > 0)) return;
        (void)tp;
        if (std::isnan(amount)) return;
        F = amount;
        for (auto& t : terms) t.sf.push(e, amount);
    }
    void on_index_amount(double lsod, double code, double mkt, double v) {  // slot 6, every kind-4 record (main.cpp); mkt 1 SH, 2 SZ
        if (terms.empty() || !(v > 0)) return;
        const bool sz = mkt == 2 || mkt == 0;  // 0 = an events.bin from before f[3] existed: that exporter wrote SZ codes only
        bool a = sz && code == code_a, b = sz && code == code_b;
        if (sum_mode() == 1) b = false;
        if (sum_mode() == 2) a = false;
        if (!a && !b) return;
        const double e = elapsed(lsod);
        if (!(e > 0)) return;
        (a ? A : B) = v;
        for (auto& t : terms) (a ? t.sa : t.sb).push(e, v);
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& n : names()) {
            o.push_back(n + ".a");
            o.push_back(n + ".b");
        }
        return o;
    }
    double* outputs(double* o, double tm) const {
        for (const auto& t : terms) {
            if (!(tm > 0)) {
                t.o0 = t.o1 = 0.0;
            } else {
                const long k = static_cast<long>(std::floor(tm / t.sf.w));
                if (k >= 0 && k < static_cast<long>(t.sf.v.size())) {  // out of range: outputs kept
                    const double s0 = A + B;
                    t.o0 = s0 == 0 ? 0.0 : F * 800.0 / s0;
                    const std::size_t i = static_cast<std::size_t>(k);
                    // a bin vector that was never pushed reads 0, not NaN (PM's vectors are plain doubles)
                    const double s1 = (t.sa.last < 0 ? 0.0 : t.sa.v[i]) + (t.sb.last < 0 ? 0.0 : t.sb.v[i]);
                    t.o1 = s1 == 0 ? 0.0 : t.sf.v[i] * 800.0 / s1;
                }
            }
            *o++ = t.o0;
            *o++ = t.o1;
        }
        return o;
    }
};

}  // namespace eng
