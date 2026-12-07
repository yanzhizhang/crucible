// ZZFQ (docs/specs/ZZFQ.md): per-price-bucket EMAs of buy / sell traded qty against yesterday's ZZGW profile.
// Slots 2 / 3 / 4: a new order, a trade or a cancel at price p finds or creates bucket(p) and marks it touched; a trade also
// adds its qty (side 1 -> buy, side -1 -> sell). Slot 5 (session windows, once per new blen bin): every TOUCHED bucket pushes
// its Ema A / B (hl) with the bin's raw buy / sell qty (0 when only orders or cancels touched it), the raws reset and the
// touched set is cleared; an untouched bucket gets no push and keeps its mean (PM quirk, PM_QUIRKS.md #3). Slot 7: over all buckets (x = bucket price),
// a / b = Ema means, V = (sum a + b, sum a, sum b, sum (a + b) x, sum a x, sum b x); out_i = clip((V_i - F_i) / s, -10, 10),
// F = ZZGW qab qa qb nab na nb at t, s = day mean of ZZGW qab (i < 3) / nab (i >= 3). No open gate (PM: -F / s at 09:30:00).
// Bucket key = the EXACT price (0xded50, no tick). Open: the price a cancel touches (here the cancelled order's book price).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "variants.hpp"
#include "zzzl.hpp"

namespace eng {

struct zzfq : family {
    struct bucket {
        double buy = 0, sell = 0;
        pm_ema a, b;
        bool hit = false;  // in the touched set since the last bin
    };
    bool on = false;
    double hl = 0;
    zzzl_bins bin;
    long kl = -1;
    bool imp_decay = false;  // improvement zzfq_decay: at a bin change an untouched bucket is pushed 0 instead of keeping its mean
    int nl = 0;    // CRUCIBLE_ZZFQ_NL probe: 1 = non-limit orders touch too, 2 = only best-own does not
    int mode = 0;  // CRUCIBLE_ZZFQ probe: trade = only trades touch, nocx = orders + trades, rawcx = cancels at the record price
    std::map<double, bucket> bk;
    const day_table* tg = nullptr;
    int f[6] = {-1, -1, -1, -1, -1, -1};
    mutable double s0 = std::nan(""), s1 = std::nan("");
    mutable bool have_s = false;
    zzfq() {
        const double h = rc("zzfq.hl"), b = rc("zzfq.blen");
        tg = find_table("ZZGW");
        on = !std::isnan(h) && !std::isnan(b) && b > 0 && tg;
        if (!on) return;
        hl = h;
        imp_decay = improve("zzfq_decay");
        if (const char* m = knob("CRUCIBLE_ZZFQ_NL")) nl = std::string(m) == "touch" ? 1 : std::string(m) == "mkt" ? 2 : 0;
        if (const char* m = knob("CRUCIBLE_ZZFQ")) mode = std::string(m) == "trade" ? 1 : std::string(m) == "nocx" ? 2 : std::string(m) == "rawcx" ? 3 : 0;
        bin.init(b);
        const char* nm[6] = {"qab", "qa", "qb", "nab", "na", "nb"};
        for (int i = 0; i < 6; ++i) f[i] = tg->field(nm[i]);
    }
    bucket* touch(double px) {
        auto it = bk.find(px);
        if (it == bk.end()) {
            it = bk.emplace(px, bucket{}).first;
            it->second.a.half = it->second.b.half = hl;
        }
        it->second.hit = true;
        return &it->second;
    }
    void on_trade(const tape& tp, double t, double, double, double side) {
        if (!on || !(t > 0) || !(tp.trade_px > 0)) return;
        if (!(side > 0) && !(side < 0)) return;
        (side > 0 ? touch(tp.trade_px)->buy : touch(tp.trade_px)->sell) += tp.trade_vol;
    }
    void on_order(const tape& tp, double t, double, double price, double, double) {
        if (!on || !(t > 0) || mode == 1) return;
        if (tp.order_del) return cancel(tp, price);
        // only a LIMIT order touches its bucket. A market or best-own order's record price is not its limit (002422 1204: a
        // best-own sell recorded at 44.11 traded at 44.18 five seconds later), and PM pushes nothing for that bucket at the
        // next bin: with it untouched PM's zzfq.b at 09:37:00 is reproduced (dV1 +363.4157 against +363.41 needed).
        // CRUCIBLE_ZZFQ_NL=touch restores the touch; =mkt lets a market order touch and only best-own not.
        const bool nonlimit = tp.order_type == 3 || (tp.order_type == 1 && nl != 2);
        if (nonlimit && nl != 1) return;
        if (std::isfinite(price)) touch(price);
    }
    void on_cancel(const tape& tp, double t, double, double, double) {
        if (on && t > 0 && mode != 1) cancel(tp, 0.0);
    }
    void cancel(const tape& tp, double rec_px) {
        if (mode == 2) return;                                       // probe: cancels touch nothing
        if (mode == 3) return void(std::isfinite(rec_px) ? touch(rec_px) : nullptr);                 // probe: the record's own price (0 on an SZ cancel)
        if (tp.book.cx_hit) touch(tp.book.last_cx.px);
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (!on || !outs::in_window(lsod) || !(t > 0)) return;
        bin.push(t, 0.0);
        if (bin.last <= kl) return;
        kl = bin.last;
        // slot 5: the Emas are pushed only when the new bin index is > 0; in the day's first bin the touched buckets are just
        // cleared (PM's first scored row is exactly -F / s: its bucket sums are still 0 there)
        const bool push = kl > 0;
        {
            // trace: t local bin push touched buckets sum_buy sum_sell (the raws this bin change pushes)
            double nh = 0, sb = 0, ss = 0;
            for (const auto& [x, e] : bk)
                if (e.hit) nh += 1, sb += e.buy, ss += e.sell;
            ptrace_().row("zzfq", "bin", tp.sid, {t, lsod, tp.book.now_s, static_cast<double>(kl), push ? 1.0 : 0.0, nh, static_cast<double>(bk.size()), sb, ss});
        }
        for (auto& [x, e] : bk) {
            // trace, one row per touched bucket at a bin change: t bin price buy sell, then the buy / sell Ema sum, wgt before
            if (e.hit) ptrace_().row("zzfq", "bk", tp.sid, {t, static_cast<double>(kl), x, e.buy, e.sell, e.a.s, e.a.w, e.b.s, e.b.w});
            if (!e.hit && !(imp_decay && push)) continue;
            if (push) {
                e.a.update(t, e.buy);
                e.b.update(t, e.sell);
            }
            e.buy = e.sell = 0;
            e.hit = false;
        }
    }
    void divisors(const tape& tp) const {  // [0x140] / [0x148]: the day means of ZZGW qab / nab (relay, 1202: exact)
        have_s = true;
        const std::size_t nr = tg->lab.size();
        double q = 0, n = 0;
        for (std::size_t r = 0; r < nr; ++r) {
            q += tg->at_row(tp.sid, f[0], static_cast<long>(r));
            n += tg->at_row(tp.sid, f[3], static_cast<long>(r));
        }
        s0 = nr ? q / static_cast<double>(nr) : std::nan("");
        s1 = nr ? n / static_cast<double>(nr) : std::nan("");
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        const double b = rc("zzfq.blen");
        if (!std::isnan(rc("zzfq.hl")) && !std::isnan(b) && b > 0 && find_table("ZZGW"))
            for (const char* c : {"a", "b", "c", "d", "e", "f"}) o.push_back(std::string("zzfq.") + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double) const {
        if (!on) return o;
        if (!have_s) divisors(tp);
        double V[6] = {0, 0, 0, 0, 0, 0};
        for (const auto& [x, e] : bk) {
            const double a = e.a.w != 0 ? e.a.s / e.a.w : 0.0, b = e.b.w != 0 ? e.b.s / e.b.w : 0.0;
            V[0] += a + b;
            V[1] += a;
            V[2] += b;
            V[3] += (a + b) * x;
            V[4] += a * x;
            V[5] += b * x;
        }
        // probe CRUCIBLE_ZZFQ_SEEK = exch | exchfloor: the table is sought on the EXCHANGE second of the row (slot 7's time
        // argument is a whole second that is sometimes one below the local stamp's) instead of the local stamp: a snapshot
        // stamped 09:37:00.000 by the exchange arrives a few ms after the label locally and reads the next bar
        static const int seek = [] { const char* e = std::getenv("CRUCIBLE_ZZFQ_SEEK"); const std::string v(e ? e : ""); return v == "exch" ? 1 : v == "exchfloor" ? 2 : 0; }();
        const double st = seek == 1 ? tp.book.now_s : seek == 2 ? std::floor(tp.book.now_s) : tp.ev_lsod;
        const long r = static_cast<long>(tg->row_at(st));
        // trace, tags out0..out5 (the six outputs): local exch row F(row-1) F(row) F(row+1) V divisor buckets
        static const char* tg6[6] = {"out0", "out1", "out2", "out3", "out4", "out5"};
        for (int i = 0; i < 6; ++i)
            ptrace_().row("zzfq", tg6[i], tp.sid, {tp.ev_lsod, tp.book.now_s, static_cast<double>(r), r > 0 ? tg->at_row(tp.sid, f[i], r - 1) : std::nan(""),
                                                   tg->at_row(tp.sid, f[i], r), r + 1 < static_cast<long>(tg->lab.size()) ? tg->at_row(tp.sid, f[i], r + 1) : std::nan(""),
                                                   V[i], i < 3 ? s0 : s1, static_cast<double>(bk.size())});
        for (int i = 0; i < 6; ++i) {
            const double F = tg->at_row(tp.sid, f[i], r), v = (V[i] - F) / (i < 3 ? s0 : s1);
            *o++ = std::isnan(v) ? v : std::min(10.0, std::max(-10.0, v));
        }
        return o;
    }
};

template <>
struct variant_name<zzfq> {
    static constexpr const char* v = "zzfq";
};

}  // namespace eng
