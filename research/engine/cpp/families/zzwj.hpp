// ZZWJ (docs/specs/ZZWJ.md every branch read; lookbacks rodata 0x17e720; sides LEVELS.md): multi-level step OFI.
// Slot 5 (session windows on rec+0x20): the 10-level book (zero past the count) goes into ring row c of N = max(lb) + 1,
// then c advances. Slot 7, per output k: now = (c + N - 1) % N, then = (now - L_k + N) % N; xA / xB = the ask / bid step
// case splits summed over the L_k consecutive steps then -> now (levels 0..4); v = |xA| + |xB| pushed into the output's
// ring (cap 60) BEFORE M = max(0, ring); out = (xB - xA) / M = (bid - ask) / M, NaN / DBL_MAX -> 0. Nothing unread left
// except rec+0x20's stamp (CRUCIBLE_REC20).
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
        bpx.assign(n, std::vector<double>(10, 0.0));
        apx = bq = aq = bpx;
        rings.assign(lb.size(), {});
    }
    static double z(double v) { return std::isnan(v) ? 0.0 : v; }  // the copy zero-fills past the level count
    void on_snap(const tape& tp, double, double s_ex, double lsod, double) {
        if (lb.empty() || !outs::in_window(outs::rec20_tod(lsod, s_ex))) return;  // slot 5 gate on rec+0x20 (read)
        for (int j = 0; j < 10; ++j) {
            bpx[c][j] = z(tp.lv_bid_px(j));
            apx[c][j] = z(tp.lv_ask_px(j));
            bq[c][j] = z(tp.lv_bid_q(j));
            aq[c][j] = z(tp.lv_ask_q(j));
        }
        c = (c + 1) % n;
        if (filled < n) ++filled;
    }
    // one step old -> new over levels 0..4 (ZZWJ.md, every branch read): ask ladder ascending, bid descending
    static double step_ask(const std::vector<double>& po, const std::vector<double>& qo, const std::vector<double>& pn,
                           const std::vector<double>& qn) {
        double x = 0;
        if (pn[0] == po[0]) return qn[0] - qo[0];
        if (po[0] > pn[0]) {  // the ask improved: new levels below the old best add, the level at the old best nets
            for (int j = 0; j < 5; ++j) {
                if (pn[j] < po[0]) x += qn[j];
                else if (pn[j] == po[0]) x += qn[j] - qo[0];
            }
        } else {  // the ask retreated: old levels below the new best leave, the level at the new best nets
            for (int j = 0; j < 5; ++j) {
                if (po[j] < pn[0]) x -= qo[j];
                else if (po[j] == pn[0]) x += qn[0] - qo[j];
            }
        }
        return x;
    }
    static double step_bid(const std::vector<double>& po, const std::vector<double>& qo, const std::vector<double>& pn,
                           const std::vector<double>& qn) {
        double x = 0;
        if (pn[0] == po[0]) return qn[0] - qo[0];
        if (pn[0] > po[0]) {
            for (int j = 0; j < 5; ++j) {
                if (pn[j] > po[0]) x += qn[j];
                else if (pn[j] == po[0]) x += qn[j] - qo[0];
            }
        } else {
            for (int j = 0; j < 5; ++j) {
                if (po[j] > pn[0]) x -= qo[j];
                else if (po[j] == pn[0]) x += qn[0] - qo[j];
            }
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
    double* outputs(double* o, const tape& tp, double) const {
        const bool in = outs::in_window(tp.ev_lsod);  // slot 7: outputs 0 and no ring push outside the tod windows (read)
        for (std::size_t k = 0; k < lb.size(); ++k) {
            if (!in) {
                *o++ = 0.0;
                continue;
            }
            const int now = (c + n - 1) % n, then = (now - lb[k] + n) % n;
            double xa = 0, xb = 0;  // the sums over the last L_k consecutive steps (then -> ... -> now)
            for (int e = then; e < then + lb[k]; ++e) {
                const int r0 = e % n, r1 = (e + 1) % n;
                xa += step_ask(apx[r0], aq[r0], apx[r1], aq[r1]);
                xb += step_bid(bpx[r0], bq[r0], bpx[r1], bq[r1]);
            }
            const double xA = xa, xB = xb;  // xmm4 = ask, xmm0 = bid (LEVELS.md)
            auto& r = rings[k];
            r.push_back(std::fabs(xA) + std::fabs(xB));  // pushed before the max (0x129843 < 0x129900)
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
