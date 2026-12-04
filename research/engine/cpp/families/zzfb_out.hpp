// ZZFB outputs (docs/specs/ZZFB.md, slots 5 / 6 / 7 read 2026-12-04): the stock's share of two index instruments' turnover.
// Slot 5: tod windows 09:30-11:32:30 / 13:00-15:02:30, F = rec+0x30 (cumulative amount), binned (0x133d50, width <term>.blen).
// Slot 6: index records A = 399300.SZ, B = 399905.SZ on the RECEIVE clock (PM's end-of-day bins zzfb.c3 / zzfb.c5 equal the two
// indices' per-bin cumulative amounts to 1e-9 on 1130), v = rec+0x30 > 0, binned. Slot 7: e <= 0 -> 0; k = floor(e / w) out of
// range -> outputs kept; out[0] = 800 F / (A + B), out[1] = 800 F[k] / (A[k] + B[k]), 0 on a zero sum.
// out[1] reads YESTERDAY's three bin vectors (loadCp: .jz zzfb.c / c3 / c5 .<k>): on 1204, 800 * F_1203[k] / (c3 + c5)[k] equals
// PM's zzfb.b to 1e-6 at k = 0..3, 355, 356 for 600000 (PM holds one value per bin); today's bins are pushed and dumped for
// tomorrow. Without a seed (zzfb2, or a stock missing from the file) out[1] reads today's bins as before.
// F / A / B are set before the e > 0 test (PM has out[0] from the first row after 09:30, from records at e <= 0). B enters term zzfb only:
// zzfb2.a grades exact .99934 with A alone (with B its ratio to PM is 1.9), and PM's .jz carries bins for term zzfb only.
// HELD: byte flags [0x1e0] (bins on) / [0x1e1] (pre-open) taken as on / off, forH's session check on index records not applied.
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
        bool use_b = false;  // term zzfb sums both indices, zzfb2 only A
        std::vector<double> yf, ya, yb;  // yesterday's bins (seed), empty = not seeded
        double B = 0;
        mutable double o0 = 0, o1 = 0;
    };
    std::vector<term> terms;
    double F = 0, A = 0;
    static constexpr double code_a = 399300, code_b = 399905;  // both SZ (market 2); 000300.SH arrives as code 300, market 1
    // slot 6 v = the index's cumulative AMOUNT (with the index level the ratio to PM is 2.7e-8): the SZ index copies arrive as
    // snapshot records, rec+0x30 = amount.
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
            t.use_b = n == "zzfb";
            const double w = rc((n + ".blen").c_str());
            t.sf.init(w);
            t.sa.init(w);
            t.sb.init(w);
            terms.push_back(std::move(t));
        }
    }
    void seed(const std::vector<double>* row) {  // .jz keys exist for term zzfb only
        if (!row) return;
        for (auto& t : terms) {
            if (t.name != "zzfb") continue;
            const std::size_t n = t.sf.v.size();
            std::vector<double> f(n), a(n), b(n);
            bool any = false;
            for (std::size_t i = 0; i < n; ++i) {
                const std::string j = std::to_string(i);
                f[i] = seed_of(row, t.name + ".c." + j);
                a[i] = seed_of(row, t.name + ".c3." + j);
                b[i] = seed_of(row, t.name + ".c5." + j);
                any = any || !std::isnan(f[i]) || !std::isnan(a[i]) || !std::isnan(b[i]);
            }
            if (any) t.yf = std::move(f), t.ya = std::move(a), t.yb = std::move(b);
        }
    }
    void dump(std::string& o, const tape&) const {  // today's index bins for tomorrow's seed (zzfb.c comes from families/zzfb.hpp)
        for (const auto& t : terms) {
            if (t.name != "zzfb") continue;
            for (std::size_t i = 0; i < t.sa.v.size(); ++i) put(o, t.name + ".c3." + std::to_string(i), t.sa.v[i]);
            for (std::size_t i = 0; i < t.sb.v.size(); ++i) put(o, t.name + ".c5." + std::to_string(i), t.sb.v[i]);
        }
    }
    static double elapsed(double tod) {  // trading seconds since 09:30, frozen at 7200 over lunch
        return tod < 41400.0 ? tod - 34200.0 : (tod > 46800.0 ? tod - 39600.0 : 7200.0);
    }
    void on_snap(const tape& tp, double, double, double lsod, double amount) {
        if (terms.empty()) return;
        if (!((34199.99999 <= lsod && lsod <= 41550.0) || (46799.99999 <= lsod && lsod <= 54150.0))) return;
        (void)tp;
        if (std::isnan(amount)) return;
        F = amount;
        const double e = elapsed(lsod);
        if (!(e > 0)) return;
        for (auto& t : terms) t.sf.push(e, amount);
    }
    void on_index_amount(double lsod, double code, double mkt, double v) {  // slot 6, every kind-4 record (main.cpp); mkt 1 SH, 2 SZ
        if (terms.empty() || !(v > 0)) return;
        const bool sz = mkt == 2 || mkt == 0;  // 0 = an events.bin from before f[3] existed: that exporter wrote SZ codes only
        const bool a = sz && code == code_a, b = sz && code == code_b;
        if (!a && !b) return;
        if (a) A = v;
        for (auto& t : terms)
            if (b && t.use_b) t.B = v;
        const double e = elapsed(lsod);
        if (!(e > 0)) return;
        for (auto& t : terms) {
            if (a) t.sa.push(e, v);
            else if (t.use_b) t.sb.push(e, v);
        }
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
                    const double s0 = A + t.B;
                    t.o0 = s0 == 0 ? 0.0 : F * 800.0 / s0;
                    const std::size_t i = static_cast<std::size_t>(k);
                    if (!t.yf.empty()) {  // yesterday's bins (PM loadCp); a NaN slot gives NaN
                        const double sy = t.ya[i] + t.yb[i];
                        t.o1 = sy == 0 ? 0.0 : t.yf[i] * 800.0 / sy;
                    } else {  // a bin vector that was never pushed reads 0, not NaN (PM's vectors are plain doubles)
                        const double s1 = (t.sa.last < 0 ? 0.0 : t.sa.v[i]) + (t.sb.last < 0 ? 0.0 : t.sb.v[i]);
                        t.o1 = s1 == 0 ? 0.0 : t.sf.v[i] * 800.0 / s1;
                    }
                }
            }
            *o++ = t.o0;
            *o++ = t.o1;
        }
        return o;
    }
};

}  // namespace eng
