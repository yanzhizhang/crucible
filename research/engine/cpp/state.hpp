// Per-stock tape of PM's intraday engine (raw running values + the averages), a port of research/engine/state.py.
// The per-family state and keys live in families/*.hpp; stock = tape + one object per family (families/all.hpp).
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "daytab.hpp"
#include "hob.hpp"

namespace eng {

constexpr double session = 14220.0;  // 09:30-11:30 + 13:00-14:57 on the trading clock
constexpr double jb_drop = 0.0304;   // zzjb: 0 when the slot's price is this far below the previous close
constexpr double gh_edges[4] = {-0.6, -0.2, 0.2, 0.6};
constexpr int gh_empty = 2;
constexpr int n_hj = 16;
constexpr int n_gh = 948;
inline const double qnan = std::nan("");

// zzhj sample k: 30 s before each quarter-hour end, the last at 14:56:30.
inline double hj_sample(int k) { double v = k * 900.0 + 870.0; return v < 14190.0 ? v : 14190.0; }

// One decayed average: sum, weight, time of the last update (has_t false = never updated).
// PM's Ema decay constant: the decimal literal 0.6931472 (8 bytes at 0x17afa0 = 0x3FE62E43096A0C0D), +2.8e-8 relative to ln 2.
inline constexpr double pm_ln2 = 0.6931472;

struct ema {
    double k = 0, half = 0, s = 0, w = 0, t = 0;  // k = pm_ln2 / half, for the tagged seed variants only
    bool has_t = false;
    void update(double now, double x) {
        if (std::isnan(x)) return;
        // PM's shared update 0x1329d0: t_new = max(t_last, now); no decay while now <= t_last; a gap over 20 half-lives drops the state
        const double nl = has_t && t > now ? t : now;
        // operation order as PM's (and pm_ema's): (dt / hl) first, then times the constant; (dt * (c / hl)) differs by 1 ulp
        const double g = has_t ? (nl - t) / half : 0.0;
        const double d = has_t ? (g > 20.0 ? 0.0 : std::exp(-g * pm_ln2)) : 1.0;
        s = s * d + x;
        w = w * d + 1.0;
        if (std::fabs(s) < 1e-10) s = 0.0;
        t = nl;
        has_t = true;
    }
};

// Grid of n slots: slot i = the last value fed strictly before its end (i + 1) * step.
struct last_before {
    double step, cur = std::nan("");
    std::vector<double> vals;
    std::size_t nxt = 0;
    last_before(int n, double fill) : step(session / n), vals(n, fill) {}
    void feed(double t, double v) {
        while (nxt < vals.size() && (nxt + 1) * step <= t) {
            if (!std::isnan(cur)) vals[nxt] = cur;
            ++nxt;
        }
        cur = v;
    }
    const std::vector<double>& close() {
        while (nxt < vals.size()) {
            if (!std::isnan(cur)) vals[nxt] = cur;
            ++nxt;
        }
        return vals;
    }
};

// One line of rules.tsv: clock 0 snap / 1 trade / 2 both / 3 bothn / 4 all / 5 bothc / 6 tradec, clock modifier, half-life s, value kind,
// seed ("-" none, "c<N>" sum + wgt, "w<N>" wgt only, "wt<N>" wgt only with t = 0; N = decay seconds).
struct rule {
    std::string name;
    int clock;
    std::string mod;
    double half;
    std::string what;
    std::string seed;
};

// "snap" / "trade" / "both" ... [+ "_wall" / "_exch" / "_o930"] -> clock code and modifier.
inline rule make_rule(const std::string& name, const std::string& clock, double half, const std::string& what, const std::string& seed) {
    rule r;
    r.name = name;
    r.half = half;
    r.what = what;
    r.seed = seed;
    std::string base = clock.substr(0, clock.find('_'));
    r.mod = clock.find('_') == std::string::npos ? "" : clock.substr(clock.find('_') + 1);
    r.clock = base == "trade" ? 1 : base == "both" ? 2 : base == "bothn" ? 3 : base == "all" ? 4 : base == "bothc" ? 5 : base == "tradec" ? 6 : 0;
    return r;
}

// A family's built-in rule: the seed is the name's "|c<N>" / "|w<N>" / "|wt<N>" tag, "-" without one (export.seed_tag).
inline rule family_rule(const std::string& name, const std::string& clock, double half, const std::string& what) {
    std::string seed = "-";
    std::size_t bar = name.find('|');
    if (bar != std::string::npos) {
        std::string tag = name.substr(bar + 1);
        std::size_t k = tag.find_first_of("0123456789");
        std::string kind = k == std::string::npos ? "" : tag.substr(0, k);
        if ((kind == "c" || kind == "w" || kind == "wt") && tag.find_first_not_of("0123456789", k) == std::string::npos) seed = tag;
    }
    return make_rule(name, clock, half, what, seed);
}

// %.17g round-trips every double exactly; NaN becomes JSON null.
inline void put(std::string& o, const char* key, double v) {
    o += '"';
    o += key;
    o += "\":";
    if (std::isnan(v)) o += "null";
    else {
        char b[32];
        std::snprintf(b, sizeof b, "%.17g", v);
        o += b;
    }
    o += ',';
}
inline void put(std::string& o, const std::string& key, double v) { put(o, key.c_str(), v); }

// CRUCIBLE_LVL_LAG=1 (candidate, default off): the families read the book at snapshot and row time through PM's level view,
// which is refreshed only by ORDER records (hob_lag.hpp): after a run of trades / cancels with no order record it still
// holds the orders they took. CRUCIBLE_LVL_LAG_NOT=<family stems> keeps the live book for those families (runner.hpp).
inline const bool lvl_lag = [] { const char* e = std::getenv("CRUCIBLE_LVL_LAG"); return e && *e == '1'; }();

struct tape {
    std::vector<ema> emas;  // one per rule, table order
    double high = qnan, low = qnan, open = qnan, last = qnan;
    double vol = 0, amt = 0, buy = 0, sell = 0;
    double nb_vol[2] = {0, 0}, nb_cnt[2] = {0, 0}, nb_snappx[2] = {0, 0}, nb_ord[2] = {0, 0}, nb_ordvol[2] = {0, 0};  // zzgh.nb variants
    double vol_all = 0, amt_all = 0, vol_o = 0, amt_o = 0, vol_loc = 0, amt_loc = 0;  // zzqj.v / tpv variants
    double hm = qnan, pc = qnan, op = qnan;
    double lm = qnan, sp_hi = qnan, sp_lo = qnan, c_high = qnan, c_low = qnan;  // narrower ranges: snapshot prices (session / day), session trades
    double ch_h = qnan, ch_l = qnan;  // zzeg.c: the channel start (the seed's zzeg.c.high / low; chan.bin when the seed has none)
    double ch0_h = qnan, ch0_l = qnan;  // chan.bin itself: the previous trading days' snapshot high / low (term zzeg2)
    double snap_px = qnan, snap_prev = qnan, trade_px = qnan, trade_prev = qnan;
    bool sess_snap = false;  // a snapshot inside the session windows has been seen today (gates the "both" clock's trades)
    double trade_vol = qnan;
    double tr_bno = 0, tr_ano = 0;  // the last trade's bid / ask order numbers (rec+0x30 / +0x28)  // the last trade's qty as recorded (rec+0x40), not amt / px
    double tr_b_os = std::nan(""), tr_a_os = std::nan("");  // exchange second of the trade's bid / ask order before the book applies the fill (nan = not in the book's order table)
    double op_prior[3] = {std::nan(""), std::nan(""), std::nan("")};  // ZZOP priors ab / a / b (sod keys zzop.h / i / j)
    double bid = qnan, ask = qnan, mid = qnan, hi_f = qnan, lo_f = qnan;
    double raw_hi = 0, raw_lo = 0, raw_op = 0, raw_px = 0;  // the last snapshot's high / low / open exactly as recorded (0 kept)
    double bid_q = qnan, ask_q = qnan;  // level-1 sizes of the last snapshot (NaN = the source has none)
    std::int32_t sid = 0;  // the stock this tape belongs to (prior-day table lookups)
    int order_type = 0;      // the current order event's type: 1 market, 2 limit, 3 best-own (SZ); 0 on SH (limit)
    bool order_del = false;  // the current order event is an SH delete (kind 2, f3 == 2); set before the order hooks
    double idx_last = qnan, idx_s = qnan;  // the latest index snapshot (event kind 4): level, exchange second
    hob book;  // the order-level book from the tick-by-tick streams (empty when the events carry no order numbers)
    mutable double zzeg_span = qnan;  // the span ZZEG last pushed (its member [0x138]): what the state key zzeg.c.span holds
    mutable book_flat flat;  // book's resting orders for the current scored row (mark_values builds it; valid only inside)
    // The level view (CRUCIBLE_LVL_LAG). lagf = the book as the latest order record left it, built at most once per event
    // (lag_built) and only while the journal holds something; lag_use = the family running now reads it (set per family
    // around its snapshot hook and its row block; false in every order / trade / cancel hook: those read the live book).
    mutable book_flat lagf;
    mutable bool lag_built = false, lag_use = false;
    void lag_build() const {
        if (lag_built) return;
        lagf.build_lag(book);
        lag_built = true;
    }
    // hob::levels for a family: the first nlvl levels (nlvl < 0 = all) of one side, best first, f(price, qty, count, level);
    // no caller reads the level argument (the level view passes an empty one)
    template <class F>
    void levels(hob::side_t sd, int nlvl, F&& f) const {
        if (!lag_use) {
            book.levels(sd, nlvl, f);
            return;
        }
        static const hob::level none{};
        const auto& L = lagf.l[sd];
        for (std::size_t i = 0, n = lagf.nlev(sd, nlvl); i < n; ++i) f(L[i].px, L[i].qty, L[i].cnt, none);
    }
    bool side_empty(hob::side_t sd) const { return lag_use ? lagf.l[sd].empty() : (sd == hob::bid ? book.bids.empty() : book.asks.empty()); }
    // the flat copy a family reads: the level view, the row's copy (inside mark_values), or own, built here when need
    const book_flat& row_flat() const { return lag_use ? lagf : flat; }
    const book_flat& row_flat(book_flat& own, bool need) const {
        if (lag_use) return lagf;
        if (flat.valid) return flat;
        if (need) own.build(book);
        return own;
    }
    const double* lv = nullptr;  // the last snapshot's levels.bin row: ask px[10], bid px[10], ask qty[10], bid qty[10]; null = no depth
    double lv_ask_px(int i) const { return lv ? lv[i] : qnan; }
    double lv_bid_px(int i) const { return lv ? lv[10 + i] : qnan; }
    double lv_ask_q(int i) const { return lv ? lv[20 + i] : qnan; }
    double lv_bid_q(int i) const { return lv ? lv[30 + i] : qnan; }
    int lv_w = 40;
    int ev_kind = -1;
    double ev_lsod = qnan;  // the current event's local second of day  // the current event's kind (0 snap, 1 trade, 2 order, 3 cancel, 4 index)
    double wa_fs = qnan;  // ZZWA FS [0x140] = freeshare (sod key zzwa.fs)
    const std::vector<double>* sod = nullptr;  // this stock's sod.bin row (sod_key_list order), null = not in the file
    double sod_at(int i) const { return (sod && i >= 0) ? (*sod)[static_cast<std::size_t>(i)] : qnan; }
    double lv_cum_q() const { return lv && lv_w >= 42 ? lv[40] : qnan; }  // snapshot cumulative qty (rec+0x28)
    double lv_cum_a() const { return lv && lv_w >= 42 ? lv[41] : qnan; }  // snapshot cumulative amount (rec+0x30)

    int ix_zzxu_a = -1, ix_zzxu_ac = -1, ix_zzxu_ac1 = -1;  // "zzxu.a" and its carried twins "zzxu.a|c0" / "|c1" (the zzxu band's width)
    double band_seed[3] = {qnan, qnan, qnan};  // yesterday's zzxu.upper / lower / dir (band.bin), for the carried-band variants
    int ix_vx_tr = -1, ix_vx_dema = -1, ix_zzxu_p = -1;  // "zzvx.trEmaD", "zzvx.trDEmaD", "zzxu.p": averages read as inputs elsewhere

    explicit tape(const std::vector<rule>& rules) : emas(rules.size()) {
        for (std::size_t i = 0; i < rules.size(); ++i) {
            emas[i].k = pm_ln2 / rules[i].half;
            emas[i].half = rules[i].half;
            if (rules[i].name == "zzxu.a") ix_zzxu_a = static_cast<int>(i);
            if (rules[i].name == "zzxu.a|c0") ix_zzxu_ac = static_cast<int>(i);
            if (rules[i].name == "zzxu.a|c1") ix_zzxu_ac1 = static_cast<int>(i);
            if (rules[i].name == "zzvx.trEmaD") ix_vx_tr = static_cast<int>(i);
            if (rules[i].name == "zzvx.trDEmaD") ix_vx_dema = static_cast<int>(i);
            if (rules[i].name == "zzxu.p") ix_zzxu_p = static_cast<int>(i);
        }
    }
    double ema_value(int i) const { return (i >= 0 && emas[i].w != 0) ? emas[i].s / emas[i].w : qnan; }
    // Seed rule i from yesterday's sum / wgt per its seed tag (Python Stock.__init__).
    void seed(std::size_t i, const std::string& tag, double sum, double wgt) {
        if (wgt == 0 || tag == "-") return;
        std::size_t k = tag.find_first_of("0123456789");
        std::string kind = tag.substr(0, k);
        double n = std::stod(tag.substr(k));
        double d = std::exp(-n * emas[i].k);
        emas[i].s = kind == "c" ? sum * d : 0.0;
        emas[i].w = wgt * d;
        if (kind == "wt") {
            emas[i].t = 0.0;
            emas[i].has_t = true;
        }
    }
};

}  // namespace eng
