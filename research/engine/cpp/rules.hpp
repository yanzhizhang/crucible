// The update rules, a port of research/engine/rules.py; the EMAS table itself arrives as rules.tsv.
#pragma once

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "families/all.hpp"

namespace eng {

inline double plog(double x) { return x > 0 ? std::log(x) : qnan; }

// Python max(a, b) / min(a, b): the first argument stays unless the second compares strictly better.
inline double pymax(double a, double b) { return b > a ? b : a; }
inline double pymin(double a, double b) { return b < a ? b : a; }

enum class what : int { price, mid, logp, hl, hl0, hl_valid, tr_open, logret, one, snap_px, hl_snap, rvwap, hl_trade, tro, price0, price_pc,
                        last_px, span, mh_dd2, tr_pc, tr_ratio, trade_ratio, hl_sp, hl_spall, hl_cont, r_sp, r_spall, r_cont, ema_tr, r_ema_dema, hl_mix };
enum class clock_mod : int { none, wall, exch, o930 };

inline double tc(double s) { return s <= 41400 ? s - 34200 : (s < 46800 ? 7200.0 : s - 46800 + 7200); }

// The time an ema sees: t (local trading clock), t without lunch removal, or the exchange stamp's clock.
inline double clock_time(clock_mod m, double t, double s) {
    if (m == clock_mod::wall) return t > 7200 ? t + 5400.0 : t;
    if (m == clock_mod::exch) return tc(s);
    if (m == clock_mod::o930) return s >= 34200 ? t : qnan;  // NaN = this event does not update
    return t > 0 ? t : qnan;  // PM pushes no Ema before 09:30 (cut dumps: snapshot Emas 1 push by 09:30:03, no call-auction trades)
}

inline what parse_what(const std::string& w) {
    if (w == "price") return what::price;
    if (w == "mid") return what::mid;
    if (w == "logp") return what::logp;
    if (w == "hl") return what::hl;
    if (w == "hl0") return what::hl0;
    if (w == "hl_valid") return what::hl_valid;
    if (w == "tr_open") return what::tr_open;
    if (w == "logret") return what::logret;
    if (w == "one") return what::one;
    if (w == "snap_px") return what::snap_px;
    if (w == "hl_snap") return what::hl_snap;
    if (w == "rvwap") return what::rvwap;
    if (w == "hl_trade") return what::hl_trade;
    if (w == "hl_mix") return what::hl_mix;
    if (w == "tro") return what::tro;
    if (w == "price0") return what::price0;
    if (w == "price_pc") return what::price_pc;
    if (w == "last_px") return what::last_px;
    if (w == "span") return what::span;
    if (w == "mh_dd2") return what::mh_dd2;
    if (w == "tr_pc") return what::tr_pc;
    if (w == "tr_ratio") return what::tr_ratio;
    if (w == "trade_ratio") return what::trade_ratio;
    if (w == "hl_sp") return what::hl_sp;
    if (w == "hl_spall") return what::hl_spall;
    if (w == "hl_cont") return what::hl_cont;
    if (w == "r_sp") return what::r_sp;
    if (w == "r_spall") return what::r_spall;
    if (w == "r_cont") return what::r_cont;
    if (w == "ema_tr") return what::ema_tr;
    if (w == "r_ema_dema") return what::r_ema_dema;
    throw std::runtime_error("unknown value kind " + w);
}

inline clock_mod parse_mod(const std::string& m) {
    if (m.empty()) return clock_mod::none;
    if (m == "wall") return clock_mod::wall;
    if (m == "exch") return clock_mod::exch;
    if (m == "o930") return clock_mod::o930;
    throw std::runtime_error("unknown clock modifier " + m);
}

inline double snap_value(const tape& st, what w) {
    switch (w) {
    case what::price: return st.snap_px;
    case what::mid: return st.mid;
    case what::logp: return plog(st.snap_px);
    case what::hl: return st.hi_f - st.lo_f;
    case what::hl0: { double v = st.hi_f - st.lo_f; return std::isnan(v) ? 0.0 : v; }
    case what::hl_valid: return std::isnan(st.hi_f - st.lo_f) ? 0.0 : 1.0;
    case what::tr_open: return pymax(st.hi_f, st.op) - pymin(st.lo_f, st.op);
    case what::logret: return (!std::isnan(st.snap_prev) && st.snap_prev > 0) ? plog(st.snap_px / st.snap_prev) : qnan;
    case what::one: return 1.0;
    case what::hl_trade: return st.high - st.low;
    case what::hl_mix: return pymax(st.hi_f, st.high) - pymin(st.lo_f, st.low);  // the snapshot's high / low widened by the trades (zzba.r)
    case what::tro: return pymax(st.high, st.op) - pymin(st.low, st.op);
    case what::snap_px: return st.snap_px;
    case what::price0: return std::isnan(st.snap_px) ? 0.0 : st.snap_px;
    case what::price_pc: return std::isnan(st.snap_px) ? st.pc : st.snap_px;
    case what::rvwap: return st.vol > 0 ? st.amt / st.vol : qnan;
    case what::last_px: return st.last;
    case what::span: return chan_span(st);
    case what::mh_dd2: {  // zzmh.r: (s x drawdown from zzmh.hm)^2, s = cfg zzmh.s (2 when the private file lacks it)
        static const double k = [] { double v = rc("zzmh.s"); return std::isnan(v) ? 2.0 : v; }();
        double d = k * (st.hm - st.snap_px) / st.hm;
        return d * d;
    }
    case what::hl_sp: return st.hm - st.lm;
    case what::hl_spall: return st.sp_hi - st.sp_lo;
    case what::hl_cont: return st.c_high - st.c_low;
    case what::r_sp: { double v = st.hm - st.lm; return v > 0 ? (st.hi_f - st.lo_f) / v : qnan; }
    case what::r_spall: { double v = st.sp_hi - st.sp_lo; return v > 0 ? (st.hi_f - st.lo_f) / v : qnan; }
    case what::r_cont: { double v = st.c_high - st.c_low; return v > 0 ? (st.hi_f - st.lo_f) / v : qnan; }
    case what::ema_tr: return st.ema_value(st.ix_vx_tr);  // zzvx: the range average itself as an input (double smoothing)
    case what::r_ema_dema: { double d = st.ema_value(st.ix_vx_dema); return d > 0 ? st.ema_value(st.ix_vx_tr) / d : qnan; }
    case what::tr_pc: return pymax(st.hi_f, st.pc) - pymin(st.lo_f, st.pc);  // true range against the previous close
    case what::tr_ratio: return st.hi_f - st.lo_f > 0 ? (pymax(st.hi_f, st.pc) - pymin(st.lo_f, st.pc)) / (st.hi_f - st.lo_f) : qnan;
    case what::trade_ratio: return st.hi_f - st.lo_f > 0 ? (st.high - st.low) / (st.hi_f - st.lo_f) : qnan;
    default: throw std::runtime_error("value kind not on the snapshot clock");
    }
}

inline double trade_value(const tape& st, what w) {
    switch (w) {
    case what::price: return st.trade_px;
    case what::hl: case what::hl_trade: return st.high - st.low;
    case what::hl_mix: return pymax(st.hi_f, st.high) - pymin(st.lo_f, st.low);
    case what::tro: return pymax(st.high, st.op) - pymin(st.low, st.op);
    case what::mid: return st.mid;
    case what::snap_px: return st.snap_px;
    case what::hl_snap: return st.hi_f - st.lo_f;
    case what::logp: return plog(st.trade_px);
    case what::logret: return (!std::isnan(st.trade_prev) && st.trade_prev > 0) ? plog(st.trade_px / st.trade_prev) : qnan;
    case what::rvwap: return st.vol > 0 ? st.amt / st.vol : qnan;
    case what::last_px: return st.last;
    case what::price0: return std::isnan(st.snap_px) ? 0.0 : st.snap_px;
    default: throw std::runtime_error("value kind not on the trade clock");
    }
}

// Rules resolved once: clock and value kind per ema, table order.
struct compiled_rules {
    std::vector<int> clock;
    std::vector<clock_mod> mod;
    std::vector<what> kind;
    explicit compiled_rules(const std::vector<rule>& r) {
        for (const auto& x : r) {
            clock.push_back(x.clock);
            mod.push_back(parse_mod(x.mod));
            kind.push_back(parse_what(x.what));
        }
    }
};

inline void on_snap(stock& st, const compiled_rules& cr, double t, double s, double lsod, double price, double b1, double a1,
                    double hi, double lo, double op, double pc, double amount, double bq = qnan, double aq = qnan) {
    st.snap_prev = st.snap_px;
    st.bid_q = bq;
    st.ask_q = aq;
    st.snap_px = price > 0 ? price : qnan;
    st.bid = b1 > 0 ? b1 : qnan;
    st.ask = a1 > 0 ? a1 : qnan;
    st.mid = (b1 > 0 && a1 > 0) ? (b1 + a1) / 2 : st.snap_px;
    st.hi_f = hi > 0 ? hi : qnan;
    st.lo_f = lo > 0 ? lo : qnan;
    st.raw_hi = hi;
    st.raw_px = price;
    st.raw_lo = lo;
    st.raw_op = op;
    if (op > 0) st.op = op;
    if (pc > 0) st.pc = pc;
    if (s >= 34200 && price > 0 && !(st.hm >= price)) st.hm = price;  // no end: the SH closing snapshot counts (R193)
    if (34200 <= s && s < 53820 && price > 0 && !(st.lm <= price)) st.lm = price;
    if (price > 0) {
        if (!(st.sp_hi >= price)) st.sp_hi = price;
        if (!(st.sp_lo <= price)) st.sp_lo = price;
    }
    // snapshot pushes only inside the session windows (local time 09:30-11:32:30, 13:00-15:02:30): PM makes ~2 pushes after
    // 11:29:57 and 1 by 13:00:03 on zzbd / zzeb / zzup / zzba, none over lunch (lunch cut dumps)
    const bool in_sess = (34199.99999 <= lsod && lsod <= 41550) || (46799.99999 <= lsod && lsod <= 54150);
    if (in_sess) st.sess_snap = true;
    for (std::size_t i = 0; in_sess && i < st.emas.size(); ++i)
        if (cr.clock[i] != 1) {
            double tt = clock_time(cr.mod[i], t, s);
            if (!std::isnan(tt)) st.emas[i].update(tt, snap_value(st, cr.kind[i]));
        }
    st.fams_snap(t, s, lsod, amount);
}

// An order event: the all-event averages (clock 4) move on the state as it stands; the order-flow imbalances count it.
inline void on_order(stock& st, const compiled_rules& cr, double t, double s, double price, double vol, double side) {
    if (34200 <= s && s < 53820 && price > 0) {
        double amt = vol * price, b = side > 0 ? 1.0 : 0.0, sl = side < 0 ? 1.0 : 0.0;
        st.nb_ord[0] += amt * b;
        st.nb_ord[1] += amt * sl;
        st.nb_ordvol[0] += vol * b;
        st.nb_ordvol[1] += vol * sl;
    }
    for (std::size_t i = 0; i < st.emas.size(); ++i)
        if (cr.clock[i] == 4) {
            double tt = clock_time(cr.mod[i], t, s);
            if (!std::isnan(tt)) st.emas[i].update(tt, snap_value(st, cr.kind[i]));
        }
    st.fams_order(t, s, price, vol, side);
}

// A cancel record of the transaction stream: the bothc (5), tradec (6) and all (4) averages move, on the state as it stands.
inline void on_cancel(stock& st, const compiled_rules& cr, double t, double s) {
    for (std::size_t i = 0; i < st.emas.size(); ++i)
        if (cr.clock[i] == 4 || cr.clock[i] == 5 || cr.clock[i] == 6) {
            double tt = clock_time(cr.mod[i], t, s);
            if (!std::isnan(tt)) st.emas[i].update(tt, cr.clock[i] == 6 ? trade_value(st, cr.kind[i]) : snap_value(st, cr.kind[i]));
        }
}

inline void on_trade(stock& st, const compiled_rules& cr, double t, double s, double price, double vol, double side) {
    st.trade_prev = st.trade_px;
    st.trade_px = price > 0 ? price : qnan;
    st.trade_vol = vol;
    if (price > 0) {
        if (!(st.high >= price)) st.high = price;
        if (!(st.low <= price)) st.low = price;
        if (std::isnan(st.open)) st.open = price;
        st.last = price;
        if (34200 <= s && s < 53820) {
            if (!(st.c_high >= price)) st.c_high = price;
            if (!(st.c_low <= price)) st.c_low = price;
        }
    }
    double amt = vol * price;
    double b = side > 0 ? 1.0 : 0.0, sl = side < 0 ? 1.0 : 0.0;
    if (34200 <= s && s < 53820) {  // zzgh.nb variants: trade count, amount at the last snapshot price
        st.nb_cnt[0] += b;
        st.nb_cnt[1] += sl;
        double px = std::isnan(st.snap_px) ? price : st.snap_px;
        st.nb_snappx[0] += vol * px * b;
        st.nb_snappx[1] += vol * px * sl;
    }
    st.vol_all += vol;  // zzqj.v / tpv variants: the whole day, the day without the close auction, the local-clock session
    st.amt_all += amt;
    if (34200 <= s && s < 54000) {
        st.vol_o += vol;
        st.amt_o += amt;
    }
    if (0 <= t && t < session) {
        st.vol_loc += vol;
        st.amt_loc += amt;
    }
    if (s >= 34200) {
        st.vol += vol;
        st.amt += amt;
        if (s < 53820) {
            if (side > 0) st.buy += amt;
            else if (side < 0) st.sell += amt;
            st.nb_vol[0] += vol * b;
            st.nb_vol[1] += vol * sl;
        }
    }
    st.fams_trade(t, s, amt, side);
    // the "both" clock (zzba) takes trades only after the stock's first in-session snapshot; the trade clocks take them from
    // 09:30 (1204 cuts 09:30:03 / 09:31: zzba wgt ours - PM = 0..11+ whole pushes before, 0 on 299 / 300 and 300 / 300 after;
    // the same gate on zzbd.pEmaT / zzqj.r / zzvm.c.re wgt: 1.000 -> .11)
    for (std::size_t i = 0; i < st.emas.size(); ++i)
        if (cr.clock[i] != 0 && !(cr.clock[i] == 2 && !st.sess_snap)) {
            double tt = clock_time(cr.mod[i], t, s);
            if (!std::isnan(tt))
                st.emas[i].update(tt, (cr.clock[i] == 1 || cr.clock[i] == 3 || cr.clock[i] == 6) ? trade_value(st, cr.kind[i]) : snap_value(st, cr.kind[i]));
        }
}

}  // namespace eng
