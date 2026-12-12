// ZZPZ (docs/specs/ZZPZ.md): touch-queue growth ratios over a 10-snapshot ring.
// Slot 5: the 10-level book goes into ring row c, c advances. Slot 7, per entry i (lag L_i, hl_i): prev = (c + 9) % 10,
// row_b = (prev - L_i + 10) % 10; V_side = level-0 qty of row_b (needs level-0 px > 0), then for each later row up to the
// newest the qty of the level priced at row_b's level-0 price (1e-5; a row with no match ends the walk); n > 1: r = last /
// first of V, ind = r >= 2.0; n <= 1: r = 1, ind = 0. bank1[i].push(clk, ind_bid), bank2[i].push(clk, ind_ask); out[2i] =
// (r_b - r_a) / (r_b + r_a), out[2i+1] = bank1 decayed sum - bank2 decayed sum; NaN / DBL_MAX -> 0.
// zzpz.a..d = entry 0 (a, b), entry 1 (c, d). The lag / hl values have no cfg key: private constants zzpz.lag.<i> /
// zzpz.hl.<i>. Slot 5 gate: session windows on rec+0x20 (the exchange second, outs::rec20_tod).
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
    static int count() {
        int n = 0;
        while (n < 8 && !std::isnan(rc(("zzpz.lag." + std::to_string(n)).c_str())) && !std::isnan(rc(("zzpz.hl." + std::to_string(n)).c_str()))) ++n;
        return n;
    }
    zzpz() {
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
        if (ents.empty() || !outs::ring_gate(lsod, s_ex, "zzpz")) return;  // slot 5 gate on rec+0x20
        for (int j = 0; j < 10; ++j) {
            bpx[c][j] = tp.lv_bid_px(j);
            apx[c][j] = tp.lv_ask_px(j);
            bq[c][j] = tp.lv_bid_q(j);
            aq[c][j] = tp.lv_ask_q(j);
        }
        c = (c + 1) % ring;
    }
    void side(int L, const double (*px)[10], const double (*q)[10], double& r, double& ind) const {
        // V runs from row_b (oldest) toward the newest snapshot: row_b's level-0 qty, then in each later row the qty of the level
        // priced at row_b's level-0 price; a row without that price ends the walk. r = last / first of V (1204: c exact on every
        // row, also where the walk is short; sums or means of the two halves agree with it only for two rows).
        double first = 0, last = 0;
        int n = 0;
        const int prev = (c + 9) % ring, rb = (prev - L + 10) % ring;
        if (px[rb][0] > 0) {
            first = last = q[rb][0];
            n = 1;
            const double p = px[rb][0];
            for (int k = 1; k <= L; ++k) {
                const int row = (rb + k) % ring;
                int hit = -1;
                for (int j = 0; j < 10; ++j)
                    if (std::fabs(p - px[row][j]) < 1e-5) {
                        hit = j;
                        break;
                    }
                if (hit < 0) break;
                last = q[row][hit];
                ++n;
            }
        }
        if (n <= 1) {
            r = 1.0;
            ind = 0.0;
            return;
        }
        r = last / first;
        ind = r >= 2.0 ? 1.0 : 0.0;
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
        for (const auto& e : ents) {
            double ra, ia, rbid, ib;
            side(e.lag, apx, aq, ra, ia);
            side(e.lag, bpx, bq, rbid, ib);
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
