// ZZWJ (docs/specs/ZZWJ.md, slot 7 instruction-level 3c9ccc3; lookbacks = rodata 0x17e720): multi-level OFI vs L_k back.
// Slot 5: the 10-level book goes into a ring of N = max(lb) + 1 rows (row c, then c advances). Slot 7, per output k (lag
// L_k = zzwj.lb.k): now = (c + N - 1) % N, then = (now - L_k + N) % N; two 5-level Cont sums, side A (xA) and side B
// (xB): bid p_now > p_then -> +q_now, == -> q_now - q_then, < -> -q_then (ask mirrored); v = |xA| + |xB| pushed into the
// output's own ring (cap 60); M = max(0, ring); out = (xB - xA) / M, NaN / DBL_MAX -> 0. HELD: which matrix pair is bid
// (slot-5 copy order), the slot-5 gate and cursor, and the push-before-max order are UNREAD; CRUCIBLE_ZZWJ_A=ask flips A.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzwj : family {
    std::vector<int> lb;
    int n = 0;
    std::vector<std::vector<double>> bpx, apx, bq, aq;  // ring rows x 10 levels
    int c = 0, filled = 0;
    mutable std::vector<std::deque<double>> rings;
    bool a_is_bid = true;
    static std::vector<int> lags() {
        std::vector<int> o;
        for (int i = 0; i < 8; ++i) {
            const double v = rc(("zzwj.lb." + std::to_string(i)).c_str());
            if (std::isnan(v)) break;
            o.push_back(static_cast<int>(v));
        }
        return o;
    }
    zzwj() {
        lb = lags();
        if (lb.empty()) return;
        n = *std::max_element(lb.begin(), lb.end()) + 1;
        bpx.assign(n, std::vector<double>(10, std::nan("")));
        apx = bq = aq = bpx;
        rings.assign(lb.size(), {});
        const char* v = std::getenv("CRUCIBLE_ZZWJ_A");
        a_is_bid = !(v && std::string(v) == "ask");
    }
    void on_snap(const tape& tp, double, double, double lsod, double) {
        if (lb.empty() || !outs::in_window(lsod)) return;
        for (int j = 0; j < 10; ++j) {
            bpx[c][j] = tp.lv_bid_px(j);
            apx[c][j] = tp.lv_ask_px(j);
            bq[c][j] = tp.lv_bid_q(j);
            aq[c][j] = tp.lv_ask_q(j);
        }
        c = (c + 1) % n;
        if (filled < n) ++filled;
    }
    static double ofi(const std::vector<double>& pn, const std::vector<double>& qn, const std::vector<double>& pt,
                      const std::vector<double>& qt, bool bid) {
        double x = 0;
        for (int j = 0; j < 5; ++j) {
            const double a = pn[j], b = pt[j];
            if (a == b) x += qn[j] - qt[j];
            else if (bid ? a > b : a < b) x += qn[j];
            else x -= qt[j];
        }
        return x;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        const char* nm[8] = {"a", "b", "c", "d", "e", "f", "g", "h"};
        const auto l = lags();
        for (std::size_t k = 0; k < l.size(); ++k) o.push_back(std::string("zzwj.") + nm[k]);
        return o;
    }
    double* outputs(double* o, double t) const {
        for (std::size_t k = 0; k < lb.size(); ++k) {
            if (!(t > 0)) {
                *o++ = 0.0;
                continue;
            }
            const int now = (c + n - 1) % n, then = (now - lb[k] + n) % n;
            const double xb = ofi(bpx[now], bq[now], bpx[then], bq[then], true);
            const double xa = ofi(apx[now], aq[now], apx[then], aq[then], false);
            const double xA = a_is_bid ? xb : xa, xB = a_is_bid ? xa : xb;
            auto& r = rings[k];
            r.push_back(std::fabs(xA) + std::fabs(xB));
            if (r.size() > 60) r.pop_front();
            double M = 0.0;
            for (double v : r) M = std::max(M, v);
            const double x = (xB - xA) / M;
            *o++ = (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) ? 0.0 : x;
        }
        return o;
    }
};

}  // namespace eng
