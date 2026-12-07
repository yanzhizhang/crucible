// ZZUC (docs/specs/ZZUC.md, complete) and ZZHX.d (docs/specs/ZZHX.md, complete for d). Both run on a binned sampler
// (0x133d50, k = floor(t / blen)) and act once per new bin.
// ZZUC: at a new bin, M = mean size (shares) of the orders that came to rest today so far (both sides / asks / bids);
//       F = ZZUG samplerS ab / a / b at the record time, D = whole-day means of yesterday's cd / c / d; R1_i.push(M_i - F_i), R2_i.push(clip((M_i -
//       F_i) / D_i, -10, 10)) unless D_i is 0 / NaN. Out a..c = cbrt(R1 mean), d..f = R2 mean. cfg zzuc.hl, zzuc.blen.
// ZZHX: at a new bin k >= 2 (mid bins) with 0 < mid < 1e20, d = P[k-1] - P[k-2] (last price, last two completed bins); U / D Emas (hl) of max(d, 0) / max(-d, 0); RSI = 100 - 100 /
//       (1 + U / D) (D < 1e-7 -> 100); Ema_hlf(RSI); zzhx.d = its mean. cfg zzhx.hl, zzhx.hlf, zzhx.blen.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "variants.hpp"
#include "zzhi.hpp"
#include "zzzl.hpp"

namespace eng {

struct zzuc : family {
    bool uc = false, hx = false;
    zzzl_bins buc, bhx, bhp;  // bhp: ZZHX's last-price bins (the difference); bhx: mid bins (the bin clock and gate)
    long kuc = -1, khx = -1;
    pm_ema r1[3], r2[3];
    const day_table* tug = nullptr;
    int fF[3] = {-1, -1, -1}, fD[3] = {-1, -1, -1};
    pm_ema hu, hd, hr;
    std::int32_t dsid = -1;
    // M = the AOS view's means (hob::aos_s / aos_n) over the day so far, never cleared: the sizes of the orders that came to
    // rest, [0] both sides, [1] asks, [2] bids (ZZUC.md "O = misc::hob::AOS").
    double dday[3] = {std::nan(""), std::nan(""), std::nan("")};
    zzuc() {
        const double h = rc("zzuc.hl"), b = rc("zzuc.blen");
        uc = !std::isnan(h) && !std::isnan(b) && b > 0;
        if (uc) {
            buc.init(b);
            for (int i = 0; i < 3; ++i) r1[i].half = r2[i].half = h;
            tug = find_table("ZZUG");
            if (tug) {
                const char* fn[3] = {"ab", "a", "b"};
                const char* dn[3] = {"cd", "c", "d"};
                for (int i = 0; i < 3; ++i) {
                    fF[i] = tug->field(fn[i]);
                    fD[i] = tug->field(dn[i]);
                }
            }
        }
        const double xh = rc("zzhx.hl"), xf = rc("zzhx.hlf"), xb = rc("zzhx.blen");
        hx = !std::isnan(xh) && !std::isnan(xf) && !std::isnan(xb) && xb > 0;
        if (hx) {
            bhx.init(xb);
            bhp.init(xb);
            hu.half = hd.half = xh;
            hr.half = xf;
        }
    }
    // ZZHX loadCp: the up / down / RSI Emas come from yesterday's .jz (zzhx.uEma / dEma / rEma)
    void seed(const std::vector<double>* row) {
        if (!hx) return;
        auto ld = [&](pm_ema& e, const std::string& k) {
            const double s = seed_of(row, k + ".sum"), w = seed_of(row, k + ".wgt"), t = seed_of(row, k + ".t");
            if (std::isnan(s) || std::isnan(w) || std::isnan(t)) return;
            e.s = s;
            e.w = w;
            carry_time(e, t);
            e.has_t = true;
        };
        ld(hu, "zzhx.uEma");
        ld(hd, "zzhx.dEma");
        ld(hr, "zzhx.rEma");
    }
    void dump(std::string& o, const tape&) const {
        if (!hx) return;
        put_ema(o, "zzhx.uEma", hu);
        put_ema(o, "zzhx.dEma", hd);
        put_ema(o, "zzhx.rEma", hr);
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!outs::in_window(lsod) || !(t > 0)) return;
        if (uc) {
            buc.push(t, tp.snap_px > 0 ? tp.snap_px : std::nan(""));
            if (buc.last > kuc) {
                kuc = buc.last;
                // table seek on the local second (rec+0x18; TABLES.md); probe CRUCIBLE_ZZUC_SEEK = exch | exchfloor: on the
                // snapshot's exchange second
                static const int seek = [] { const char* e = std::getenv("CRUCIBLE_ZZUC_SEEK"); const std::string v(e ? e : ""); return v == "exch" ? 1 : v == "exchfloor" ? 2 : 0; }();
                const double now = seek == 1 ? tp.book.now_s : seek == 2 ? std::floor(tp.book.now_s) : tp.ev_lsod;
                // D = whole-day means of yesterday's ZZUG cd / c / d (ctor 0x11f21b / 0x11f26f / 0x11f2c3 -> 0x1367b0 into
                // [0x170] / [0x178] / [0x180]; slot 5 seeks only F0..F2), as ZZHI's day aggregates
                static const char* dn[3] = {"cd", "c", "d"};
                if (dsid != tp.sid) {
                    dsid = tp.sid;
                    for (int i = 0; i < 3; ++i) dday[i] = zzhi::day_mean(tug, tp.sid, dn[i]);
                }
                for (int i = 0; i < 3; ++i) {
                    const double F = tug ? tug->at(tp.sid, fF[i], now) : std::nan(""), D = dday[i];
                    const double as = tp.book.aos_s[i], an = tp.book.aos_n[i];
                    const double M = an > 0 ? as / an : 0.0;  // no order rested yet: 0
                    const double dev = M - F;
                    if (tug) {
                        // trace, tags bin0 / bin1 / bin2 (both sides / asks / bids): t local exch bin row F(row-1) F(row) F(row+1) M D
                        // aos_sum aos_n, then the R1 and R2 Emas' sum / wgt BEFORE this push
                        static const char* tg3[3] = {"bin0", "bin1", "bin2"};
                        const long r = static_cast<long>(tug->row_at(now));
                        ptrace_().row("zzuc", tg3[i], tp.sid, {t, tp.ev_lsod, tp.book.now_s, static_cast<double>(kuc), static_cast<double>(r),
                                                               r > 0 ? tug->at_row(tp.sid, fF[i], r - 1) : std::nan(""), F,
                                                               r + 1 < static_cast<long>(tug->lab.size()) ? tug->at_row(tp.sid, fF[i], r + 1) : std::nan(""), M, D, as, an,
                                                               r1[i].s, r1[i].w, r2[i].s, r2[i].w});
                    }
                    r1[i].update(t, dev);
                    if (D != 0 && !std::isnan(D)) r2[i].update(t, std::min(10.0, std::max(-10.0, dev / D)));
                }
            }
        }
        if (hx) {
            const double p = outs::mid_of(tp);
            if (std::isnan(p)) return;
            bhx.push(t, p);
            bhp.push(t, tp.snap_px > 0 ? tp.snap_px : std::nan(""));
            const long k = bhx.last;
            if (k <= khx) return;
            khx = k;  // [0x260] = the new bin, before the checks (ZZHX caller of 0x133790, 0xee647..0xee768)
            if (std::isfinite(p) && p > 0 && p < 1e20 && k >= 2) {
                // the last PRICE of the two most recent completed bins (1204 cuts 09:35..11:29:57: uEma / dEma sums bit-exact on
                // 300 / 300 stocks; the mid's difference matched 0..7%)
                const double d = bhp.v[static_cast<std::size_t>(k - 1)] - bhp.v[static_cast<std::size_t>(k - 2)];
                if (std::isnan(d)) return;
                hu.update(t, std::max(d, 0.0));
                hd.update(t, std::max(-d, 0.0));
                const double U = hu.w != 0 ? hu.s / hu.w : 0.0, D = hd.w != 0 ? hd.s / hd.w : 0.0;
                hr.update(t, D < 1e-7 ? 100.0 : 100.0 - 100.0 / (1.0 + U / D));
            }
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        const double b = rc("zzuc.blen"), xb = rc("zzhx.blen");
        if (!std::isnan(rc("zzuc.hl")) && !std::isnan(b) && b > 0)
            for (const char* c : {"a", "b", "c", "d", "e", "f"}) o.push_back(std::string("zzuc.") + c);
        if (!std::isnan(rc("zzhx.hl")) && !std::isnan(rc("zzhx.hlf")) && !std::isnan(xb) && xb > 0) o.emplace_back("zzhx.d");
        return o;
    }
    double* outputs(double* o, double t) const {
        const bool on = t > 0;
        if (uc) {
            for (int i = 0; i < 3; ++i) *o++ = (on && r1[i].w != 0) ? std::cbrt(r1[i].s / r1[i].w) : 0.0;
            for (int i = 0; i < 3; ++i) *o++ = (on && r2[i].w != 0) ? r2[i].s / r2[i].w : 0.0;
        }
        if (hx) *o++ = (on && hr.w != 0) ? hr.s / hr.w : 0.0;
        return o;
    }
};

template <>
struct variant_name<zzuc> {
    static constexpr const char* v = "zzuc";
};

}  // namespace eng
