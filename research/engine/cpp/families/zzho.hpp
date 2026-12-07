// ZZHO (docs/specs/ZZHO.md: slots 2 / 4 / 7 read). Per side object R (buy [0x120], sell [0x108]): Emas at +0x30 (new
// orders), +0x60 (cancels), +0x90 (trades, 1.0 each; not read by slot 7), hl = cfg zzho.hl.
// Slots 2 / 4 (read instruction by instruction): x = 1.0; the record walks its OWN side from the best -- a buy the BIDS
// while bid_px > p, a sell the ASKS while ask_px < p -- and per level x -= 0.1, x < 0.1 -> flag, which ends the walk;
// R.push(rec+0x18, x). Slot 7 (session windows): S_side = dec(orders)
// + dec(cancels) at clk = the trading clock (cached while clk is unchanged); out = (S_buy - S_sell) / (S_buy + S_sell).
// Flag cleared per walk; pushes stamped with the trading clock of rec+0x18 (local) -- all read.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"
#include "variants.hpp"

namespace eng {

struct zzho : family {
    struct term {
        std::string name;
        pm_ema bo, bc, so, sc;  // buy orders / cancels, sell orders / cancels
        mutable double cclk = std::nan(""), cout_ = 0;
    };
    std::vector<term> terms;
    bool k_post = false, k_ten = false;
    bool k_nocx = false, k_cxone = false, k_cxopp = false, k_cxhit = false;
    static std::vector<std::string> names() {
        std::vector<std::string> o;
        for (const char* nm : {"zzho", "zzho2"})
            if (!std::isnan(rc((std::string(nm) + ".hl").c_str()))) o.emplace_back(nm);
        return o;
    }
    zzho() {
        const char* km = knob("CRUCIBLE_ZZHO");
        const std::string kn(km ? km : "");
        auto has = [&](const char* f) { return kn.find(f) != std::string::npos; };
        k_nocx = has("nocx"), k_cxone = has("cxone"), k_cxopp = has("cxopp"), k_cxhit = has("cxhit"), k_post = has("post"), k_ten = has("ten");
        for (const auto& n : names()) {
            term t;
            t.name = n;
            t.bo.half = t.bc.half = t.so.half = t.sc.half = rc((n + ".hl").c_str());
            terms.push_back(std::move(t));
        }
    }
    static double walk(const tape& tp, double p, bool buy) {
        double x = 1.0;
        bool flag = false;  // [0x168]: cleared at the start of each walk (read)
        tp.book.levels(buy ? hob::ask : hob::bid, -1, [&](double px, double, int, const hob::level&) {
            if (flag) return;
            if (buy ? !(px < p) : !(p < px)) {
                flag = true;  // the walk's exit (no x change)
                return;
            }
            x -= 0.1;
            if (x < 0.1) flag = true;
        });
        return x;
    }
    void push(const tape& tp, double clk, double p, double side, bool cancel) {
        if (!(side > 0) && !(side < 0)) return;
        const bool buy = side > 0;
        // probes, CRUCIBLE_ZZHO = any of: nocx (cancels push nothing) cxone (a cancel pushes 1.0, no walk) cxopp (a cancel
        // counts on the other side) cxhit (only cancels that found their order push)
        if (cancel && (k_nocx || (k_cxhit && !tp.book.cx_hit))) return;
        // x = 1.0 less 0.1 per level of the record's OWN side priced strictly better than it, at most nine (never below 0.1),
        // counted on the book BEFORE the record is applied (hob::pre_k): 1.0 = at or through the best, 0.1 = nine or more
        // levels deep. PM's runtime, 1204 / 1203: cancels equal push for push; new orders under grade (the opposite-side count
        // was the complement: every 0.1 of ours was a 1.0 of PM's). CRUCIBLE_ZZHO=post probes the old walk on the applied book.
        double x = 1.0;
        if (k_post) x = cancel && k_cxone ? 1.0 : walk(tp, p, buy);
        else if (k_ten) {
            // probe CRUCIBLE_ZZHO=ten: the walk as the asm has it -- subtract, THEN test x < 0.1. Nine subtractions leave
            // 0.10000000000000014, which is not below 0.1, so a tenth level is taken and x ends at about 1.4e-16
            for (int i = 0; i < tp.book.pre_k; ++i) {
                x -= 0.1;
                if (x < 0.1) break;
            }
        } else
            for (int i = 0, k = std::min(tp.book.pre_k, 9); i < k; ++i) x -= 0.1;
        const bool sb = cancel && k_cxopp ? !buy : buy;
        for (auto& t : terms) {
            pm_ema& e = sb ? (cancel ? t.bc : t.bo) : (cancel ? t.sc : t.so);
            e.update(clk, x);
            ptrace_().row(t.name.c_str(), sb ? (cancel ? "bc" : "bo") : (cancel ? "sc" : "so"), tp.sid,
                          {clk, x, static_cast<double>(tp.book.pre_k), static_cast<double>(tp.book.pre_ko), static_cast<double>(tp.book.pre_kw)});  // t x k_own_better k_opp_inside k_own_worse
        }
    }
    void on_order(const tape& tp, double t, double, double price, double, double side) {
        // a delete / cancel is walked at the CANCELLED ORDER's price (the book annotates the record with it): an SZ cancel
        // record carries no price, and with p = 0 every sell cancel walked the whole bid side (x ~ 0) while every buy
        // cancel got x = 1 -- the +.06 level shift against PM on 1204
        const double p = tp.order_del && tp.book.cx_hit ? tp.book.last_cx.px : price;
        if (!terms.empty() && outs::in_window(tp.ev_lsod)) push(tp, t, p, side, tp.order_del);  // slot 2: session windows on rec+0x18  // the trading clock of rec+0x18 (0xedbc0, read)
    }
    void on_cancel(const tape& tp, double t, double, double, double side) {
        if (!terms.empty() && outs::in_window(tp.ev_lsod)) push(tp, t, tp.book.cx_hit ? tp.book.last_cx.px : 0.0, side, true);  // slot 4: session windows on rec+0x18  // rec+0x18 (0xed880, read); an SZ cancel carries no price
    }
    static std::vector<std::string> out_names() { return names(); }
    double* outputs(double* o, const tape& tp, double t) const {
        for (const auto& w : terms) {
            if (!outs::in_window(tp.ev_lsod)) {
                *o++ = 0.0;
                continue;
            }
            if (t != w.cclk) {
                w.cclk = t;
                const double sb = ema_decayed_sum(w.bo, t) + ema_decayed_sum(w.bc, t), ss = ema_decayed_sum(w.so, t) + ema_decayed_sum(w.sc, t);
                const double x = (sb - ss) / (sb + ss);
                // trace: t dec(buy orders) dec(buy cancels) dec(sell orders) dec(sell cancels) out
                ptrace_().row(w.name.c_str(), "out", tp.sid, {t, ema_decayed_sum(w.bo, t), ema_decayed_sum(w.bc, t), ema_decayed_sum(w.so, t), ema_decayed_sum(w.sc, t), x});
                w.cout_ = std::isfinite(x) ? x : 0.0;
            }
            *o++ = w.cout_;
        }
        return o;
    }
};

template <>
struct variant_name<zzho> {
    static constexpr const char* v = "zzho";
};

}  // namespace eng
