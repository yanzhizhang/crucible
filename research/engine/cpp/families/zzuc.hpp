// ZZUC (docs/specs/ZZUC.md, complete) and ZZHX.d (docs/specs/ZZHX.md, complete for d). Both run on a binned sampler
// (0x133d50, k = floor(t / blen)) and act once per new bin.
// ZZUC: at a new bin, M = mean order size (shares) accumulated in the AOS view since the last bin (both / asks / bids);
//       F = ZZUG samplerS ab / a / b at the record time, D = whole-day means of yesterday's cd / c / d; R1_i.push(M_i - F_i), R2_i.push(clip((M_i -
//       F_i) / D_i, -10, 10)) unless D_i is 0 / NaN. Out a..c = cbrt(R1 mean), d..f = R2 mean. cfg zzuc.hl, zzuc.blen.
// ZZHX: at a new bin k >= 2 with 0 < mid < 1e20, d = B[k-1] - B[k-2] (the last two completed bins); U / D Emas (hl) of max(d, 0) / max(-d, 0); RSI = 100 - 100 /
//       (1 + U / D) (D < 1e-7 -> 100); Ema_hlf(RSI); zzhx.d = its mean. cfg zzhx.hl, zzhx.hlf, zzhx.blen.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "zzhi.hpp"
#include "zzzl.hpp"

namespace eng {

struct zzuc : family {
    bool uc = false, hx = false;
    zzzl_bins buc, bhx;
    long kuc = -1, khx = -1;
    pm_ema r1[3], r2[3];
    const day_table* tug = nullptr;
    int fF[3] = {-1, -1, -1}, fD[3] = {-1, -1, -1};
    pm_ema hu, hd, hr;
    std::int32_t dsid = -1;
    // misc::hob::AOS (0x7e210, read 2026-12-03): per record with local tod in [34200, 41400] U [46800, 53820] (and rec+0x38 > 0),
    // every order of two lists S+0x48 / S+0x90 adds int(size) to its side histogram and to "both". Guessed: the lists are the
    // snapshot's best-level order queues (feitu buy/sellLevelQueueNo01, <= 50 orders), here the engine book's first 50 orders
    // at each touch; only snapshot records; list 1 = asks (CRUCIBLE_ZZUC_AOS_SWAP=1 swaps). [0] both, [1] asks, [2] bids.
    double as[3] = {0, 0, 0}, an[3] = {0, 0, 0};
    void aos_add(const tape& tp, double lsod) {
        if (!((34200 <= lsod && lsod <= 41400) || (46800 <= lsod && lsod <= 53820)) || !(tp.snap_px > 0)) return;
        static const bool swap = [] { const char* e = std::getenv("CRUCIBLE_ZZUC_AOS_SWAP"); return e && e[0] == '1'; }();
        for (int k = 0; k < 2; ++k) {
            const int i = (k == 0) != swap ? 1 : 2;
            int n = 0;
            tp.book.levels(k == 0 ? hob::ask : hob::bid, 1, [&](double, double, int, const hob::level& l) {
                tp.book.queue(l, [&](const hob::order& od) {
                    if (n++ >= 50) return;
                    const double x = static_cast<double>(static_cast<std::int32_t>(od.rem));
                    as[i] += x; an[i] += 1.0; as[0] += x; an[0] += 1.0;
                });
            });
        }
    }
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
            hu.half = hd.half = xh;
            hr.half = xf;
        }
    }
    static double wmean(const tape& tp, int which) {  // 0 = both sides, 1 = asks, 2 = bids: mean order size in lots
        int_hist h;
        auto walk = [&](hob::side_t sd) {
            tp.book.levels(sd, -1, [&](double, double, int, const hob::level& l) {
                std::map<std::int32_t, std::int32_t> lv;
                tp.book.queue(l, [&](const hob::order& od) { ++lv[static_cast<std::int32_t>(od.rem / 100.0)]; });
                for (const auto& [x, w] : lv) h.add(x, w);
            });
        };
        if (which != 2) walk(hob::ask);
        if (which != 1) walk(hob::bid);
        return h.mean();
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!outs::in_window(lsod) || !(t > 0)) return;
        if (uc) {
            buc.push(t, tp.snap_px > 0 ? tp.snap_px : std::nan(""));
            if (buc.last > kuc) {
                kuc = buc.last;
                const double now = tp.ev_lsod;  // table seek on the local second (rec+0x18; TABLES.md)
                // D = whole-day means of yesterday's ZZUG cd / c / d (ctor 0x11f21b / 0x11f26f / 0x11f2c3 -> 0x1367b0 into
                // [0x170] / [0x178] / [0x180]; slot 5 seeks only F0..F2), as ZZHI's day aggregates
                static const char* dn[3] = {"cd", "c", "d"};
                if (dsid != tp.sid) {
                    dsid = tp.sid;
                    for (int i = 0; i < 3; ++i) dday[i] = zzhi::day_mean(tug, tp.sid, dn[i]);
                }
                for (int i = 0; i < 3; ++i) {
                    const double F = tug ? tug->at(tp.sid, fF[i], now) : std::nan(""), D = dday[i];
                    const double M = an[i] > 0 ? as[i] / an[i] : 0.0;  // 0x85bb0 on an empty AOS histogram: 0
                    const double dev = M - F;
                    r1[i].update(t, dev);
                    if (D != 0 && !std::isnan(D)) r2[i].update(t, std::min(10.0, std::max(-10.0, dev / D)));
                }
                for (int i = 0; i < 3; ++i) as[i] = an[i] = 0.0;  // slot 5 clears O's histograms after the push
            }
            aos_add(tp, lsod);  // the AOS view updates after the family slot (PM's first bin sees M = 0)
        }
        if (hx) {
            const double p = outs::mid_of(tp);
            if (std::isnan(p)) return;
            bhx.push(t, p);
            const long k = bhx.last;
            if (k <= khx) return;
            khx = k;  // [0x260] = the new bin, before the checks (ZZHX caller of 0x133790, 0xee647..0xee768)
            if (std::isfinite(p) && p > 0 && p < 1e20 && k >= 2) {
                const double d = bhx.v[static_cast<std::size_t>(k - 1)] - bhx.v[static_cast<std::size_t>(k - 2)];  // completed bins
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

}  // namespace eng
