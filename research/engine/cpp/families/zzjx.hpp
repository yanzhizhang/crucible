// ZZJX (docs/specs/ZZJX.md, complete) and ZZSF (docs/specs/ZZSF.md, complete).
// ZZJX: a blen-second binned mid series; each newly seen bin freezes log(bin price) - log(current price) into a history;
// outputs = the mean frozen value of the price cell (qbt cells over the bins' price range) nearest to / farthest from the
// current price. PM appends to the history inside its output call; here that happens on every snapshot of the scored-row
// window (the same moments, as long as PM scores exactly those snapshots).
// ZZSF: EMAs of how far cancelled orders rested from the touch (sell: above the best ask, buy: below the best bid); c / d.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "variants.hpp"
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
        // probe CRUCIBLE_ZZJX_BINV: first = a bin keeps its FIRST value; hfirst = the bin's price is its last value but the
        // frozen history entry is taken from its first; (default) the last value pushed in the bin
        if (k > last) firsts[static_cast<std::size_t>(k)] = v;
        if (!(binv == 1 && k == last)) bins[static_cast<std::size_t>(k)] = v;
        if (k > last) last = k;
    }
    int binv = 0;
    // gate = 2: nothing is output until two bins are in the list (1203 / 1204: with it and the last-price bins all four
    // columns are at pearson 1.00000, exact .9999; a bin keeps its LAST value and P is the last price too)
    long lag = 0, skip0 = 0, gate = 2;
    std::vector<double> firsts;
    bool done = true;  // only completed bins count (1204: all four columns up, level offset 1e-4 -> 2e-5); CRUCIBLE_ZZJX_BINS=all is the probe
    bool done_only() const { return done; }
    void filled_into(std::vector<double>& o) const {  // the valid bins, oldest first, into a reused buffer
        o.clear();
        // probes: CRUCIBLE_ZZJX_LAG = N more bins held back at the end (PM's first non-zero output comes exactly one bin later
        // than with the completed-bins rule alone); CRUCIBLE_ZZJX_SKIP0 = 1 the day's first bin never enters
        for (long j = skip0; j <= last - (done_only() ? 1 : 0) - lag; ++j)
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
        if (binv == 2) {
            std::size_t n = 0;
            for (long j = skip0; j <= last - (done_only() ? 1 : 0) - lag; ++j) {
                if (!ok(bins[static_cast<std::size_t>(j)])) continue;
                if (n++ >= hist.size()) hist.push_back(std::log(ok(firsts[static_cast<std::size_t>(j)]) ? firsts[static_cast<std::size_t>(j)] : bins[static_cast<std::size_t>(j)]) - lx);
            }
            return;
        }
        for (std::size_t i = hist.size(); i < v1.size(); ++i) hist.push_back(std::log(v1[i]) - lx);
    }
    void out(double*& o, double t, std::int32_t sid = -1) const {
        thread_local std::vector<double> v1, sum, cnt;  // reused per thread: same values, no per-row allocation
        thread_local std::vector<int> cell;
        filled_into(v1);
        // probe CRUCIBLE_ZZJX_GATE = N: no output until N bins are in the list (PM's first non-zero comes one bin after ours
        // while its level then is nearer the unlagged list's)
        if (!(t > 0) || v1.empty() || static_cast<long>(v1.size()) < gate || lx == 0 || std::isnan(lx)) {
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
        // trace: t n lo hi P near far v1[near] v1[far] cell[near] cell[far] a b
        ptrace_().row(name.c_str(), "out", sid, {t, static_cast<double>(n), lo, hi, p, static_cast<double>(near), static_cast<double>(far),
                                                 v1[near], v1[far], static_cast<double>(cell[near]), static_cast<double>(cell[far]), D(near), D(far)});
        {   // trace: t n, then the first 8 bin prices (V1) and the first 8 history entries (V2), NaN-padded
            auto g = [&](const std::vector<double>& v, std::size_t i) { return i < n && i < v.size() ? v[i] : std::nan(""); };
            ptrace_().row(name.c_str(), "bins", sid, {t, static_cast<double>(n), lx,
                                                      g(v1, 0), g(v1, 1), g(v1, 2), g(v1, 3), g(v1, 4), g(v1, 5), g(v1, 6), g(v1, 7),
                                                      g(hist, 0), g(hist, 1), g(hist, 2), g(hist, 3), g(hist, 4), g(hist, 5), g(hist, 6), g(hist, 7)});
        }
        *o++ = D(near);
        *o++ = D(far);
    }
};

struct zzjx : family {
    std::vector<zzjx_term> ts;
    pm_ema sf_c, sf_d;  // ZZSF Ema@0x168 (sell), Ema@0x198 (buy)
    bool sf_on = false;
    // With x = log of every pushed mid a bin is frozen against its own first value: every history entry is 0 and so is every
    // output (1204: ours all 0; PM's .a is a log ratio within +-.1, 0 on the first row, drifting with the day, the three
    // terms' .a alike at .999). x is set once per day: the history is each bin's log return on the pre close.
    int x_src = 0;
    int px_src = 0;  // 0 = the snapshot's last price (bins and P), 1 = the mid for both, 2 = last in the bins, mid as P
    std::int32_t tsid = -1;  // the stock (for the trace rows)
    zzjx() {
        if (const char* e = knob("CRUCIBLE_ZZJX_PX")) px_src = std::string(e) == "mid" ? 1 : std::string(e) == "pmid" ? 2 : 0;
        for (const auto& nm : outs::terms("zzjx", "blen")) {
            zzjx_term z;
            z.name = nm;
            z.w = rc((nm + ".blen").c_str());
            const double q = rc((nm + ".qbt").c_str());
            const char* db = knob("CRUCIBLE_ZZJX_BINS");
            z.done = !(db && std::string(db) == "all");
            z.nb = std::isnan(q) || q < 1 ? 1 : static_cast<int>(q);
            const std::size_t nbins = z.w > 0 ? static_cast<std::size_t>(std::ceil(14400.0 / z.w)) : 0;
            z.bins.assign(nbins, qnan);
            z.firsts.assign(nbins, qnan);
            if (const char* e = knob("CRUCIBLE_ZZJX_LAG")) z.lag = std::atol(e);
            if (const char* e = knob("CRUCIBLE_ZZJX_SKIP0")) z.skip0 = std::atol(e);
            if (const char* e = knob("CRUCIBLE_ZZJX_GATE")) z.gate = std::atol(e);
            if (const char* bv = knob("CRUCIBLE_ZZJX_BINV")) z.binv = std::string(bv) == "first" ? 1 : std::string(bv) == "hfirst" ? 2 : 0;
            ts.push_back(z);
        }
        if (const char* m = knob("CRUCIBLE_ZZJX")) x_src = std::string(m) == "bid" ? 1 : std::string(m) == "ask" ? 2 : std::string(m) == "live" ? 3 : std::string(m) == "mid" ? 4 : 0;
        const double hl = rc("zzsf.hl");
        sf_on = !std::isnan(hl);
        sf_c.half = sf_d.half = hl;
    }
    // slot 5 (in session, clock > 0); the history update stands in for slot 7's faba0 on scored-window snapshots
    void on_snap(const tape& tp, double t, double s, double lsod, double) {
        if (ts.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        // The price binned (and kept as P) is the SNAPSHOT's last price, not the mid: PM's bin prices sit on the tick grid
        // (002074 1204: 22.13, 22.07, 21.97, 22.02 ... where the mids are 22.15, 22.055, 21.975, 22.025) and its history
        // entries are log(bin / pre close) of exactly those. CRUCIBLE_ZZJX_PX = mid restores the mid for both, pmid keeps
        // the last price in the bins and the mid as P.
        const double mid = outs::mid_of(tp);
        const double last = tp.snap_px > 0 ? tp.snap_px : mid;
        const double pm = px_src == 1 ? mid : last;
        const double pp = px_src == 0 ? last : mid;
        tsid = tp.sid;
        for (auto& z : ts) {
            z.push(t, pm);
            if (zzjx_term::ok(pp)) {
                z.p = pp;
            }
            // x = log(rec+0x58) = log(pre close), stored once while x is still 0 (0xfb058..0xfb281, read).
            // CRUCIBLE_ZZJX probes: bid | ask | mid (the first snapshot's) | live (the mid at every push: all outputs 0)
            const double xv = x_src == 1 ? tp.bid : x_src == 2 ? tp.ask : x_src == 0 ? tp.pc : pm;
            if (zzjx_term::ok(xv) && (x_src == 3 || z.lx == 0)) {
                z.lx = std::log(xv);
            }
            if (s >= 34200 && s < 53820 && !(s > 41400 && s < 46800)) z.freeze();
        }
    }
    // ZZSF slot 4: a cancel that hit a live order (hob::cancel). The distance is measured from the OPPOSITE best: a cancelled buy
    // from the best ask, (ask - px) / ask, a cancelled sell from the best bid, (px - bid) / bid, floored at 0. 1204 pearson:
    // 1.0000 / 1.0000 (from the mid .996; from the own touch .985).
    void on_cancel_hit(const tape& tp, double t, double lsod) {
        if (!sf_on || !outs::in_window(lsod) || !(t > 0)) return;
        const auto& c = tp.book.last_cx;
        const double r = hob::yuan(tp.book.best(c.buy ? hob::ask : hob::bid));
        if (r > 0) (c.buy ? sf_d : sf_c).update(t, std::max(0.0, c.buy ? (r - c.px) / r : (c.px - r) / r));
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
        for (const auto& z : ts) z.out(o, t, tsid);
        if (sf_on) {
            const bool on = t > 0;
            *o++ = on && sf_c.w != 0 ? sf_c.s / sf_c.w : 0.0;
            *o++ = on && sf_d.w != 0 ? sf_d.s / sf_d.w : 0.0;
        }
        return o;
    }
};

template <>
struct variant_name<zzjx> {
    static constexpr const char* v = "zzjx";
};

}  // namespace eng
