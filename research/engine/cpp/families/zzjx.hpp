// ZZJX (docs/specs/ZZJX.md, complete) and ZZSF (docs/specs/ZZSF.md, complete).
// ZZJX: a blen-second binned mid series; each newly seen bin freezes log(bin price) - log(current price) into a history;
// outputs = the mean frozen value of the price cell (qbt cells over the bins' price range) nearest to / farthest from the
// current price. PM appends to the history inside its output call; here that happens on every snapshot of the scored-row
// window (the same moments, as long as PM scores exactly those snapshots).
// ZZSF: EMAs of how far cancelled orders rested from the touch (sell: above the best ask, buy: below the best bid); c / d.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzjx_term {
    std::string name;
    double w = 0;  // bin width (trading-clock seconds)
    int nb = 1;    // grid cells
    std::vector<double> bins;
    long last = -1;
    double p = 0, lx = 0;          // [0x150] last valid mid, [0x158] log of the last valid pushed value
    std::vector<double> hist;      // frozen log ratios, one per valid bin seen
    static bool ok(double v) { return std::isfinite(v) && v > 0 && v < 1e20; }
    void push(double t, double v) {
        if (!(w > 0)) return;
        const long k = static_cast<long>(std::floor(t / w));
        if (k < 0 || k >= static_cast<long>(bins.size())) return;
        if (k > last && last >= 0)
            for (long j = last + 1; j < k; ++j) bins[static_cast<std::size_t>(j)] = bins[static_cast<std::size_t>(last)];  // forward fill
        bins[static_cast<std::size_t>(k)] = v;
        if (k > last) last = k;
    }
    void filled_into(std::vector<double>& o) const {  // the valid bins, oldest first, into a reused buffer
        o.clear();
        for (long j = 0; j <= last; ++j)
            if (ok(bins[static_cast<std::size_t>(j)])) o.push_back(bins[static_cast<std::size_t>(j)]);
    }
    std::vector<double> filled() const {
        std::vector<double> o;
        filled_into(o);
        return o;
    }
    void freeze() {  // faba0: every valid bin not yet in the history gets log(bin) - x
        if (lx == 0 || std::isnan(lx)) return;
        const auto v1 = filled();
        for (std::size_t i = hist.size(); i < v1.size(); ++i) hist.push_back(std::log(v1[i]) - lx);
    }
    void out(double*& o, double t) const {
        thread_local std::vector<double> v1, sum, cnt;  // reused per thread: same values, no per-row allocation
        thread_local std::vector<int> cell;
        filled_into(v1);
        if (!(t > 0) || v1.empty() || lx == 0 || std::isnan(lx)) {
            *o++ = 0.0;
            *o++ = 0.0;
            return;
        }
        const std::size_t n = std::min(v1.size(), hist.size());
        if (n == 0) {
            *o++ = 0.0;
            *o++ = 0.0;
            return;
        }
        double lo = v1[0], hi = v1[0];
        for (std::size_t i = 0; i < n; ++i) {
            lo = std::min(lo, v1[i]);
            hi = std::max(hi, v1[i]);
        }
        cell.assign(n, 0);
        sum.assign(static_cast<std::size_t>(nb), 0.0);
        cnt.assign(static_cast<std::size_t>(nb), 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            int c = hi == lo ? 1 : std::min(static_cast<int>(std::floor((v1[i] - lo) / (hi - lo) * nb)) + 1, nb);
            cell[i] = c;
            sum[static_cast<std::size_t>(c - 1)] += hist[i];
            cnt[static_cast<std::size_t>(c - 1)] += 1;
        }
        std::size_t near = 0, far = 0;
        double dn = INFINITY, df = -INFINITY;
        for (std::size_t i = 0; i < n; ++i) {
            const double d = std::fabs(v1[i] - p);
            if (std::isnan(d)) continue;
            if (d < dn) dn = d, near = i;
            if (d > df) df = d, far = i;
        }
        auto D = [&](std::size_t i) {
            const auto c = static_cast<std::size_t>(cell[i] - 1);
            return cnt[c] > 0 ? sum[c] / cnt[c] : 0.0;
        };
        *o++ = D(near);
        *o++ = D(far);
    }
};

struct zzjx : family {
    std::vector<zzjx_term> ts;
    pm_ema sf_c, sf_d;  // ZZSF Ema@0x168 (sell), Ema@0x198 (buy)
    bool sf_on = false;
    zzjx() {
        for (const auto& nm : outs::terms("zzjx", "blen")) {
            zzjx_term z;
            z.name = nm;
            z.w = rc((nm + ".blen").c_str());
            const double q = rc((nm + ".qbt").c_str());
            z.nb = std::isnan(q) || q < 1 ? 1 : static_cast<int>(q);
            const std::size_t nbins = z.w > 0 ? static_cast<std::size_t>(std::ceil(14400.0 / z.w)) : 0;
            z.bins.assign(nbins, qnan);
            ts.push_back(z);
        }
        const double hl = rc("zzsf.hl");
        sf_on = !std::isnan(hl);
        sf_c.half = sf_d.half = hl;
    }
    // slot 5 (in session, clock > 0); the history update stands in for slot 7's faba0 on scored-window snapshots
    void on_snap(const tape& tp, double t, double s, double lsod, double) {
        if (ts.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        const double pm = outs::mid_of(tp);
        for (auto& z : ts) {
            z.push(t, pm);
            if (zzjx_term::ok(pm)) {
                z.p = pm;
                z.lx = std::log(pm);
            }
            if (s >= 34200 && s < 53820 && !(s > 41400 && s < 46800)) z.freeze();
        }
    }
    // ZZSF slot 4: a cancel that hit a live order (hob::cancel). The distance is measured from the touch BEFORE the order leaves
    // (PM's columns never go below 0, the engine's did when the cancelled order was the best one)
    void on_cancel_hit(const tape& tp, double t, double lsod) {
        if (!sf_on || !outs::in_window(lsod) || !(t > 0)) return;
        const auto& c = tp.book.last_cx;
        // probe CRUCIBLE_ZZSF = mid / opp: the distance measured from the mid or from the opposite best instead of the own
        // touch (PM's level is ~1.2x the engine's at the median and ~1.06x at q95: an added half spread would do that)
        static const int ref = [] { const char* e = std::getenv("CRUCIBLE_ZZSF"); return !e ? 0 : std::string(e) == "mid" ? 1 : std::string(e) == "opp" ? 2 : 0; }();
        if (ref) {
            const double bb = hob::yuan(tp.book.best(hob::bid)), ba = hob::yuan(tp.book.best(hob::ask));
            const double r = ref == 1 ? ((bb > 0 && ba > 0) ? 0.5 * (bb + ba) : 0.0) : (c.buy ? ba : bb);
            if (r > 0) (c.buy ? sf_d : sf_c).update(t, std::max(0.0, c.buy ? (r - c.px) / r : (c.px - r) / r));
            return;
        }
        if (c.buy) {
            const double best = std::max(hob::yuan(tp.book.best(hob::bid)), c.px);  // the touch with the cancelled order still in
            if (best > 0) sf_d.update(t, (best - c.px) / best);
        } else {
            const double now = hob::yuan(tp.book.best(hob::ask)), best = now > 0 ? std::min(now, c.px) : c.px;
            if (best > 0) sf_c.update(t, (c.px - best) / best);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzjx", "blen")) {
            o.push_back(nm + ".a");
            o.push_back(nm + ".b");
        }
        if (!std::isnan(rc("zzsf.hl"))) {
            o.emplace_back("zzsf.c");
            o.emplace_back("zzsf.d");
        }
        return o;
    }
    double* outputs(double* o, double t) const {
        for (const auto& z : ts) z.out(o, t);
        if (sf_on) {
            const bool on = t > 0;
            *o++ = on && sf_c.w != 0 ? sf_c.s / sf_c.w : 0.0;
            *o++ = on && sf_d.w != 0 ? sf_d.s / sf_d.w : 0.0;
        }
        return o;
    }
};

}  // namespace eng
