// outs: model-column outputs (slot 7) of the classes decoded in docs/specs, each with the state its own slots keep.
// Per-term settings come from the private constants (runtime_consts); a term without its keys is skipped.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "base.hpp"
#include "decoded.hpp"

namespace eng {

// ZZVM (docs/specs/ZZVM.md): running VWAP since the open over its trade-clock average; out = V / E.
struct zzvm_term {
    std::string name;
    pm_ema e;
    double a = 0, q = 0;
    void trade(double t, double px, double qty) {
        a += px * qty;
        q += qty;
        if (q > 0) e.update(t, a / q);
    }
    double out(double t) const {
        if (!(t > 0) || !(q > 0) || !e.has_t || e.w == 0) return 0.0;
        return (a / q) / (e.s / e.w);
    }
};

// ZZHT (docs/specs/ZZHT.md): N-snapshot ring sums of the buy / sell notional traded since the previous snapshot (the
// accumulators reset after each push); out = (sumA - sumB) / (sumA + sumB).
struct zzht_term {
    std::string name;
    std::vector<double> ra, rb;
    std::size_t n = 0, cur = 0, fill = 0;
    double buy = 0, sell = 0, sa = 0, sb = 0;
    void trade(double px, double qty, double side) {
        if (side < 0) sell += px * qty;  // side byte 0xff
        else if (side > 0) buy += px * qty;
    }
    void snap() {
        if (n == 0) return;
        sa += buy - ra[cur];
        sb += sell - rb[cur];
        ra[cur] = buy;
        rb[cur] = sell;
        buy = sell = 0;
        cur = (cur + 1) % n;
        if (fill < n) ++fill;
    }
    double out(double t) const {
        if (!(t > 0) || fill < n || n == 0) return 0.0;
        double s = sa + sb;
        return std::fabs(s) <= 1e-5 ? 0.0 : (sa - sb) / s;
    }
};

// ZZEU (docs/specs/ZZEU.md): depth over the cfg level list, summed over the last N snapshots and scaled by the current
// best-level size, as a side imbalance. V1 = ASK qty, V2 = BID qty (bid first grades pearson -1.0000 on zzeu / zzeu2).
struct zzeu_term {
    std::string name;
    std::vector<int> lvl;
    std::vector<double> ra, rb;
    std::size_t n = 0, cur = 0, fill = 0;
    double sa = 0, sb = 0, top1 = 0, top2 = 0;
    void snap(const tape& tp) {
        if (n == 0) return;
        double a = 0, b = 0;
        for (int i : lvl) {
            double x = tp.lv_ask_q(i), y = tp.lv_bid_q(i);
            if (!std::isnan(x)) a += x;  // a missing level counts as absent (PM skips indices past the level count)
            if (!std::isnan(y)) b += y;
        }
        sa += a - ra[cur];
        sb += b - rb[cur];
        ra[cur] = a;
        rb[cur] = b;
        cur = (cur + 1) % n;
        if (fill < n) ++fill;
        double x1 = tp.lv_ask_q(0), y1 = tp.lv_bid_q(0);
        top1 = std::isnan(x1) ? 0.0 : x1;
        top2 = std::isnan(y1) ? 0.0 : y1;
    }
    double out(double t) const {
        if (!(t > 0) || n == 0 || top1 == 0 || top2 == 0) return 0.0;
        double a = sa / top1, b = sb / top2, s = a + b;
        if (s == 0 || std::isnan(s) || std::fabs(s) > 1.7976931348623157e308) return 0.0;
        return (a - b) / s;
    }
};

// ZZFE (docs/specs/ZZFE.md): minus the t-statistic of the last N snapshot mid returns; -0.0 when undefined.
struct zzfe_term {
    std::string name;
    std::vector<double> r;
    std::size_t n = 0, cur = 0, fill = 0;
    double s1 = 0, s2 = 0, prev = std::nan("");
    void snap(double p) {
        if (!(p > 0)) return;
        // the first snapshot pushes a 0 return (prev starts at p): 1203 sid 333, PM -t = 1/sqrt 2 at 09:30:03 and 2/sqrt 3 at
        // 09:30:06 are rings {0, x} / {0, x, x} (x = the two equal mid returns); without the 0 the second row is 2 equal values -> 25893
        if (std::isnan(prev)) prev = p;
        if (n > 0) {
            double x = p / prev - 1.0;
            if (std::isfinite(x)) {
                s1 += x - r[cur];
                s2 += x * x - r[cur] * r[cur];
                r[cur] = x;
                cur = (cur + 1) % n;
                if (fill < n) ++fill;
            }
        }
        prev = p;
    }
    double out(double t) const {
        if (!(t > 0)) return 0.0;
        double k = static_cast<double>(fill);
        if (fill < 2) return -0.0;
        double m = s1 / k, v = (s2 - k * m * m) / (k - 1), q = m / std::sqrt(v);
        return std::isfinite(q) ? -q : -0.0;
    }
};

// the shared Ema's value as the runtime reads it in slot 7: sum x decay since the last update, 0 past 20 half-lives; the
// factor's form exp(-(ln 2 * r)), r = dt / hl, won a vote over six other floating-point forms (2026-12-06)
// probe CRUCIBLE_DECAY_T = floor | ceil | round | max: the time the read-out decays to -- PM's slot 7 is handed a whole-second
// time (clock(x0) == floor of the row's clock) next to the fractional one, and the vote on the factor's form (DECAY_OUT)
// left the coded form best, so what is decayed TO is the open point. max = never before the Ema's own time (no negative dt).
inline int decay_t_form() {
    static const int f = [] {
        const char* e = std::getenv("CRUCIBLE_DECAY_T");
        const std::string v(e ? e : "");
        return v == "floor" ? 1 : v == "ceil" ? 2 : v == "round" ? 3 : v == "floor1" ? 4 : 0;
    }();
    return f;
}
inline double ema_decayed_sum(const pm_ema& e, double t) {
    if (!e.has_t) return 0.0;
    switch (decay_t_form()) {
        case 1: t = std::floor(t); break;
        case 2: t = std::ceil(t); break;
        case 3: t = std::round(t); break;
        case 4: t = std::floor(t) + 1.0; break;
        default: break;
    }
    double dt = t - e.t;
    if (dt <= 0) return e.s;
    double r = dt / e.half;
    if (r >= 20.0) return 0.0;
    return e.s * std::exp(-pm_ln2 * r);
}

// ZZAV (docs/specs/ZZAV.md + relay 2026-12-03): order-notional imbalance over the first fxs s of each minute; out = decayed sum.
struct zzav_term {
    std::string name;
    pm_ema e;
    double start = 60, buy = 0, sell = 0, lo = -3.0, hi = 3.0;  // start = fxs; clip constants 17af70 / 17af78
    void order(double t, double lsod, double px, double qty, double side) {  // slot 2 (confirmed 0xca5be..0xca790)
        if (std::fmod(lsod, 60.0) > start) {  // only the first fxs seconds of each minute (local time); later: clear, no push
            buy = sell = 0;
            return;
        }
        if (side > 0) buy += px * qty;
        else if (side < 0) sell += px * qty;
        double x = (buy - sell) / (sell + buy);
        if (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) x = 0;
        e.update(t, std::min(hi, std::max(lo, x)));
    }
    double out(double t) const { return t > 0 ? ema_decayed_sum(e, t) : 0.0; }
};

// ZZKP (docs/specs/ZZKP.md): per side an Ema pushed with each order's own notional px * qty; out = (A - B) / (A + B),
// A / B = cbrt of the decayed sums. 1204 pearson 1.0000 (the cumulative notional .58, the Ema mean .24).
struct zzkp_term {
    std::string name;
    pm_ema eb, es;
    void order(double t, double px, double qty, double side) {
        if (side > 0) eb.update(t, px * qty);
        else if (side < 0) es.update(t, px * qty);
    }
    double out(double t) const {
        if (!(t > 0)) return 0.0;
        double a = std::cbrt(ema_decayed_sum(eb, t)), b = std::cbrt(ema_decayed_sum(es, t)), s = a + b;
        return s == 0 ? 0.0 : (a - b) / s;
    }
};

struct outs : family {
    static constexpr const char* stem = "outs";
    static constexpr status st = status::guessed;
    std::vector<zzvm_term> vm;
    std::vector<zzht_term> ht;
    std::vector<zzeu_term> eu;
    std::vector<zzfe_term> fe;
    std::vector<zzav_term> av;
    std::vector<zzkp_term> kp;
    double t_max = rc("window.t_max");
    // terms named by "<name>.<key>" constants: zzvm* with .hl, zzht* with .bts (its cfg key)
    static std::vector<std::string> terms(const char* prefix, const char* key) {
        std::vector<std::string> out;
        const std::string suf = std::string(".") + key;
        for (const auto& [k, x] : runtime_consts())
            if (k.rfind(prefix, 0) == 0 && k.size() > suf.size() && k.compare(k.size() - suf.size(), suf.size(), suf) == 0)
                out.push_back(k.substr(0, k.size() - suf.size()));
        return out;
    }
    // PM's loadCp for a zzvm term (dumpCp keys <name>.c.v / .c.tpv / .c.re.*): the cumulative pair and the VWAP Ema carry into today.
    // 1204: zzvm exact .0001 -> .669, pearson .9992 (with a fresh Ema instead: pearson .106).
    void seed_vm(const std::vector<double>* row) {
        for (auto& v : vm) {
            const double q = seed_of(row, v.name + ".c.v"), a = seed_of(row, v.name + ".c.tpv");
            if (q > 0 && a > 0) v.q = q, v.a = a;
            const double es = seed_of(row, v.name + ".c.re.sum"), ew = seed_of(row, v.name + ".c.re.wgt"), et = seed_of(row, v.name + ".c.re.t");
            if (!std::isnan(es) && !std::isnan(ew) && !std::isnan(et)) {
                v.e.s = es;
                v.e.w = ew;
                carry_time(v.e, et);
                v.e.has_t = true;
            }
        }
    }
    outs() {
        for (const auto& nm : terms("zzvm", "hl")) {
            zzvm_term v;
            v.name = nm;
            v.e.half = rc((nm + ".hl").c_str());
            vm.push_back(v);
        }
        for (const auto& nm : terms("zzht", "bts")) {
            zzht_term h;
            h.name = nm;
            h.n = static_cast<std::size_t>(rc((nm + ".bts").c_str()));
            h.ra.assign(h.n, 0.0);
            h.rb.assign(h.n, 0.0);
            ht.push_back(h);
        }
        for (const auto& nm : terms("zzeu", "bts")) {  // <term>.bts = ring length, <term>.lvlIdxList.<j> = the cfg level indices (0-based)
            zzeu_term e;
            e.name = nm;
            e.n = static_cast<std::size_t>(rc((nm + ".bts").c_str()));
            for (int j = 0; j < 10; ++j) {
                double v = rc((nm + ".lvlIdxList." + std::to_string(j)).c_str());
                if (!std::isnan(v) && v >= 0 && v < 10) e.lvl.push_back(static_cast<int>(v));
            }
            e.ra.assign(e.n, 0.0);
            e.rb.assign(e.n, 0.0);
            eu.push_back(e);
        }
        for (const auto& nm : terms("zzfe", "bts")) {  // ring length under the cfg key bts (to confirm)
            zzfe_term f;
            f.name = nm;
            f.n = static_cast<std::size_t>(rc((nm + ".bts").c_str()));
            f.r.assign(f.n, 0.0);
            fe.push_back(f);
        }
        for (const auto& nm : terms("zzav", "hl")) {  // cfg keys hl, fxs (seconds into each minute); clip fixed at [-3, 3]
            zzav_term a;
            a.name = nm;
            a.e.half = rc((nm + ".hl").c_str());
            const double st0 = rc((nm + ".fxs").c_str());
            if (!std::isnan(st0)) a.start = st0;
            av.push_back(a);
        }
        for (const auto& nm : terms("zzkp", "hl")) {
            zzkp_term k;
            k.name = nm;
            k.eb.half = k.es.half = rc((nm + ".hl").c_str());
            kp.push_back(k);
        }
    }
    // the best-level mid, or the side that quotes (PM's snapshot price rule)
    static double mid_of(const tape& tp) {
        bool a = tp.ask >= 1e-10, b = tp.bid >= 1e-10;
        if (a && b) return (tp.ask + tp.bid) * 0.5;
        return a ? tp.ask : (b ? tp.bid : std::nan(""));
    }
    static bool in_window(double lsod) { return (34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150); }

    // PM's rec+0x20 (epoch s; the clock of ZZSO / ZZOE / ZZRB and the slot-5 gate of ZZPZ / ZZYG / ZZWJ) = the EXCHANGE
    // stamp (1202 grade, exchange vs local: zzrb .048 -> .498, zzwj up on all four).
    static double rec20_tod(double, double s) { return s; }
    // the slot-5 ring gate of ZZPZ / ZZYG / ZZWJ (0x1052a0..0x105564, read): tod = (int)rec+0x20 + 8 h mod 1 day (whole
    // seconds), 34199.99999 <= tod < 41551 (first read as < 41550; the output says inclusive) or 46799.99999 <= tod <= 54150
    // probe CRUCIBLE_RING_END=<exch sod>[:fam,...]: the morning bound of ring_gate (default 41551) for the named families (zzyg, zzpz,
    // zzwj; all when no list). Morning bound inclusive at 41550 (tod < 41551): both the 11:31:30 and 11:32:30 lunch heartbeats enter
    // the ring (PM_QUIRKS 36; 002415 1203 offline replica 404 / 404 at 13:00-13:05; 7 days 52,217 -> 40,971)
    static double ring_end(const char* fam) {
        static const std::string spec = [] { const char* e = std::getenv("CRUCIBLE_RING_END"); return std::string(e ? e : ""); }();
        if (spec.empty()) return 41551.0;
        const std::size_t c = spec.find(':');
        if (c != std::string::npos && spec.find(fam, c) == std::string::npos) return 41551.0;
        return std::atof(spec.c_str());
    }
    static bool ring_gate(double lsod, double s, const char* fam) {
        const double tod = std::floor(rec20_tod(lsod, s));
        return (34199.99999 <= tod && tod < ring_end(fam)) || (46799.99999 <= tod && tod <= 54150);
    }
    static double rec20_clk(double, double s) { return s < 46800.0 ? s - 34200.0 : s - 39600.0; }
    // The zzht / zzeu / zzfe rings admit a snapshot by its EXCHANGE second against the session window (PM_QUIRKS 32): 600011 1208
    // replica exact on 11 rows after 13:00; 7 days (relay, 2026-12-12): zzeu / zzeu2 / zzfe2 to 0 on every day, zzfe and zzht down,
    // nothing worse, golden5 kept. CRUCIBLE_SNAPGATE=local restores the local gate; =exch:eu,ht,fe picks rings (probe).
    static int snap_gate_mask() {  // bit 1 ht, 2 eu, 4 fe
        static const int m = [] {
            const char* e = std::getenv("CRUCIBLE_SNAPGATE");
            if (e && std::string(e) == "local") return 0;
            const char* c = e && std::string(e).rfind("exch", 0) == 0 ? std::strchr(e, ':') : nullptr;
            if (!c) return 7;
            const std::string l(c + 1);
            return (l.find("ht") != std::string::npos ? 1 : 0) | (l.find("eu") != std::string::npos ? 2 : 0) | (l.find("fe") != std::string::npos ? 4 : 0);
        }();
        return m;
    }
    void on_snap(const tape& tp, double t, double s, double lsod, double) {
        if (!(t > 0)) return;
        const int m = snap_gate_mask();
        const bool in_l = in_window(lsod), in_x = in_window(s);
        if ((m & 1) ? in_x : in_l)
            for (auto& h : ht) h.snap();
        if ((m & 2) ? in_x : in_l)
            for (auto& e : eu) e.snap(tp);
        if (!fe.empty() && ((m & 4) ? in_x : in_l)) {
            double p = mid_of(tp);
            for (auto& f : fe) f.snap(p);
        }
    }
    void on_trade(const tape& tp, double t, double, double amt, double side) {
        if (!(t > 0) || !(t <= t_max) || !(tp.trade_px > 0)) return;  // session gate (the trade hook has no local time)
        double qty = amt / tp.trade_px;
        for (auto& v : vm) v.trade(t, tp.trade_px, qty);
        for (auto& h : ht) h.trade(tp.trade_px, qty, side);
    }
    void on_order(const tape& tp, double t, double, double price, double vol, double side) {
        // ZZAV takes orders with price <= 0 too (SZ market / best-own orders): px * qty = 0 adds no notional, but the Ema push and
        // the minute-window clear happen (1204 grade: zzav exact .410 -> .564, zzav2 .386 -> .585 vs the price > 0 gate).
        if (!(t > 0) || !(t <= t_max)) return;
        if (!tp.order_del)
            for (auto& a : av) a.order(t, tp.ev_lsod, price, vol, side);
        if (!(price > 0) || tp.order_del) return;  // an SH delete is not a new order: it added its notional to ZZKP's cumulative side sums
        for (auto& k : kp) k.order(t, price, vol, side);
    }
    // the model columns this family emits, in a fixed order (mark_keys / mark_values)
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : terms("zzvm", "hl")) o.push_back(nm);
        for (const auto& nm : terms("zzht", "bts")) o.push_back(nm);
        for (const auto& nm : terms("zzeu", "bts")) o.push_back(nm);
        for (const auto& nm : terms("zzfe", "bts")) o.push_back(nm);
        for (const auto& nm : terms("zzav", "hl")) o.push_back(nm);
        for (const auto& nm : terms("zzkp", "hl")) o.push_back(nm);
        return o;
    }
    double* outputs(double* o, double t) const {  // returns the slot after the last value written
        for (const auto& v : vm) *o++ = v.out(t);
        for (const auto& h : ht) *o++ = h.out(t);
        for (const auto& e : eu) *o++ = e.out(t);
        for (const auto& f : fe) *o++ = f.out(t);
        for (const auto& a : av) *o++ = a.out(t);
        for (const auto& k : kp) *o++ = k.out(t);
        return o;
    }
    void dump(std::string& o, const tape&) {
        for (const auto& v : vm) put(o, v.name + ".out", v.out(1.0));
        for (const auto& h : ht) put(o, h.name + ".out", h.out(1.0));
        for (const auto& e : eu) put(o, e.name + ".out", e.out(1.0));
        for (const auto& f : fe) put(o, f.name + ".out", f.out(1.0));
        for (const auto& a : av) {  // the parameters each term actually runs with (to check the constants are per term)
            put(o, a.name + ".p_hl", a.e.half);
            put(o, a.name + ".p_fxs", a.start);
            put(o, a.name + ".out", a.out(14400.0));
        }
    }
};

}  // namespace eng
