// ZZPZ (docs/specs/ZZPZ.md, slot 7 instruction-level): touch-queue growth ratios over a 10-snapshot ring.
// Slot 5: the 10-level book goes into ring row c, c advances. Slot 7, per entry i (lag L_i, hl_i): prev = (c + 9) % 10,
// row_b = (prev - L_i + 10) % 10; V_side = [level-0 qty of row_b (needs level-0 px > 0)] + for k = 1..L_i further back the
// qty of the level priced at row_b's level-0 price (1e-5; a row with no match ends the walk); n > 1: m = n >> 1, r = S2 /
// S1 with S1 = v[0..m), S2 = v[m..n); ind = r >= 2.0; n <= 1: r = 1, ind = 0. bank1[i].push(clk, ind_bid), bank2[i].push(clk,
// ind_ask); out[2i] = (r_b - r_a) / (r_b + r_a) (sides by member offset, LEVELS.md), out[2i+1] = bank1 decayed sum - bank2 decayed sum; NaN / DBL_MAX -> 0.
// zzpz.a..d = entry 0 (a, b), entry 1 (c, d). The lag / hl values have no cfg key (relay): private constants zzpz.lag.<i>
// / zzpz.hl.<i> (rodata 0x17d330 / 0x17d340, read). Slot 5 gate: session windows on rec+0x20 (read); its stamp = the exchange second (outs::rec20_tod).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "variants.hpp"
#include "outs.hpp"

namespace eng {

struct zzpz : family {
    struct entry {
        int lag = 0;
        mutable pm_ema b1, b2;
    };
    std::vector<entry> ents;
    static constexpr int ring = 10;
    double bpx[ring][10], apx[ring][10], bq[ring][10], aq[ring][10];
    int c = 0;
    bool k_skip = false, k_zero = false, k_ceil = false, k_fc = false;  // probe knobs
    // r = the ratio of the halves' MEANS (entry 0's halves are one row each, so only entry 1 tells: 1204 c .856 -> .944, d
    // .571 -> .948). CRUCIBLE_ZZPZ=sum restores the sums.
    bool k_mean = true;
    int k_f = 0;
    int k_dl = 0, k_l1r = 0, k_l1i = 0;  // CRUCIBLE_ZZPZ_L1R / _L1I: entry 1's lag for the ratio (c) / the indicator (d)
    double k_thr1 = 0;                  // CRUCIBLE_ZZPZ_THR1: entry 1's indicator threshold
    static int count() {
        int n = 0;
        while (n < 8 && !std::isnan(rc(("zzpz.lag." + std::to_string(n)).c_str())) && !std::isnan(rc(("zzpz.hl." + std::to_string(n)).c_str()))) ++n;
        return n;
    }
    zzpz() {
        const char* km = knob("CRUCIBLE_ZZPZ");
        const std::string kn(km ? km : "");
        auto has = [&](const char* f) { return kn.find(f) != std::string::npos; };
        k_skip = has("skip"), k_zero = has("zero"), k_ceil = has("ceil"), k_fc = has("fromc"), k_mean = !has("sum");
        k_dl = has("lagm1") ? -1 : has("lagp1") ? 1 : 0;
        if (const char* m = knob("CRUCIBLE_ZZPZ_F")) {
            const std::string v(m);
            k_f = v == "touch" ? 1 : v == "refnew" ? 2 : v == "ends" ? 3 : v == "ovl" ? 4 : v == "last2" ? 5 : v == "mid" ? 6 : 0;
        }
        if (const char* m = knob("CRUCIBLE_ZZPZ_L1R")) k_l1r = std::atoi(m);
        if (const char* m = knob("CRUCIBLE_ZZPZ_L1I")) k_l1i = std::atoi(m);
        if (const char* m = knob("CRUCIBLE_ZZPZ_THR1")) k_thr1 = std::atof(m);
        for (int r = 0; r < ring; ++r)
            for (int j = 0; j < 10; ++j) bpx[r][j] = apx[r][j] = bq[r][j] = aq[r][j] = std::nan("");
        for (int i = 0, n = count(); i < n; ++i) {
            entry e;
            e.lag = static_cast<int>(rc(("zzpz.lag." + std::to_string(i)).c_str()));
            e.b1.half = e.b2.half = rc(("zzpz.hl." + std::to_string(i)).c_str());
            ents.push_back(e);
        }
    }
    void on_snap(const tape& tp, double, double s_ex, double lsod, double) {
        if (ents.empty() || !outs::ring_gate(lsod, s_ex)) return;  // slot 5 gate on rec+0x20
        for (int j = 0; j < 10; ++j) {
            bpx[c][j] = tp.lv_bid_px(j);
            apx[c][j] = tp.lv_ask_px(j);
            bq[c][j] = tp.lv_bid_q(j);
            aq[c][j] = tp.lv_ask_q(j);
        }
        c = (c + 1) % ring;
    }
    void side(int L, const double (*px)[10], const double (*q)[10], double& r, double& ind, double thr = 2.0) const {
        std::vector<double> v;
        // probes, CRUCIBLE_ZZPZ = any of: skip (a row without the price is skipped, the walk goes on) zero (it counts as 0)
        // ceil (m = (n + 1) >> 1) lagm1 / lagp1 (L - 1 / L + 1 rows) fromc (row_b counted from c, not from the newest row)
        L += k_dl;
        const int prev = k_fc ? c : (c + 9) % ring, rb = (prev - L + 10) % ring;
        // probes, CRUCIBLE_ZZPZ_F: touch = every row's own level-0 qty (no price match); refnew = the price is the NEWEST row's
        // level 0, looked up in the older rows; ends / ovl / last2 / mid = how a 3-row walk makes r (v2 / v0, (v1 + v2) / (v0 +
        // v1), v2 / v1, v1 / v0)
        if (k_f == 1) {
            for (int k = 0; k <= L; ++k) {
                const int row = (rb + k) % ring;
                if (!(px[row][0] > 0)) break;
                v.push_back(q[row][0]);
            }
        } else if (k_f == 2) {
            const int rn = (rb + L) % ring;
            if (px[rn][0] > 0) {
                const double p = px[rn][0];
                std::vector<double> w{q[rn][0]};
                for (int k = 1; k <= L; ++k) {
                    const int row = (rn - k + ring) % ring;
                    int hit = -1;
                    for (int j = 0; j < 10; ++j)
                        if (std::fabs(p - px[row][j]) < 1e-5) {
                            hit = j;
                            break;
                        }
                    if (hit < 0) break;
                    w.push_back(q[row][hit]);
                }
                v.assign(w.rbegin(), w.rend());  // oldest first, as the coded walk
            }
        } else if (px[rb][0] > 0) {
            v.push_back(q[rb][0]);
            const double p = px[rb][0];
            for (int k = 1; k <= L; ++k) {
                // toward the newest snapshot (rb + k): V runs from row_b (oldest) to the latest row, so r = newer half / older
                // half is the queue's growth. PM's a loads +.52 on the change of the L1 imbalance since the previous row and
                // +.18 on the 5 s return (1204 fingerprint); walking further back from row_b the engine had -.19 / +.08.
                const int row = (rb + k) % ring;
                int hit = -1;
                for (int j = 0; j < 10; ++j)
                    if (std::fabs(p - px[row][j]) < 1e-5) {
                        hit = j;
                        break;
                    }
                if (hit < 0) {
                    if (k_skip) continue;
                    if (!k_zero) break;
                }
                v.push_back(hit < 0 ? 0.0 : q[row][hit]);
            }
        }
        const int n = static_cast<int>(v.size());
        if (n <= 1) {
            r = 1.0;
            ind = 0.0;
            return;
        }
        if (n == 3 && k_f >= 3) {
            const double a = v[0], b = v[1], c2 = v[2];
            r = k_f == 3 ? c2 / a : k_f == 4 ? (b + c2) / (a + b) : k_f == 5 ? c2 / b : b / a;
            ind = r >= thr ? 1.0 : 0.0;
            return;
        }
        const int m = k_ceil ? (n + 1) >> 1 : n >> 1;
        double s1 = 0, s2 = 0;
        for (int i = 0; i < m; ++i) s1 += v[static_cast<std::size_t>(i)];
        for (int i = m; i < n; ++i) s2 += v[static_cast<std::size_t>(i)];
        r = k_mean ? (s2 / (n - m)) / (s1 / m) : s2 / s1;  // the halves' means
        ind = r >= thr ? 1.0 : 0.0;
    }
    static double fin(double x) { return (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) ? 0.0 : x; }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        const char* nm[8] = {"a", "b", "c", "d", "e", "f", "g", "h"};
        for (int i = 0, n = count(); i < n && 2 * i + 1 < 8; ++i) {
            o.push_back(std::string("zzpz.") + nm[2 * i]);
            o.push_back(std::string("zzpz.") + nm[2 * i + 1]);
        }
        return o;
    }
    double* outputs(double* o, double t) const {
        for (std::size_t i = 0; i < ents.size(); ++i) {
            const auto& e = ents[i];
            double ra, ia, rbid, ib;
            side(e.lag, apx, aq, ra, ia);
            side(e.lag, bpx, bq, rbid, ib);
            if (i == 1 && (k_l1r > 0 || k_l1i > 0 || k_thr1 > 0)) {  // probes: entry 1's ratio lag / indicator lag / threshold
                double x, y;
                if (k_l1r > 0) side(k_l1r, apx, aq, ra, x), side(k_l1r, bpx, bq, rbid, y);
                const int li = k_l1i > 0 ? k_l1i : e.lag;
                const double th = k_thr1 > 0 ? k_thr1 : 2.0;
                side(li, apx, aq, x, ia, th), side(li, bpx, bq, y, ib, th);
            }
            e.b1.update(t, ib);  // bank1 <- the BID indicator, bank2 <- the ASK one (LEVELS.md)
            e.b2.update(t, ia);
            *o++ = fin((rbid - ra) / (rbid + ra));
            *o++ = fin(ema_decayed_sum(e.b1, t) - ema_decayed_sum(e.b2, t));
        }
        return o;
    }
};

template <>
struct variant_name<zzpz> {
    static constexpr const char* v = "zzpz";
};

}  // namespace eng
