// ZZYG (docs/specs/ZZYG.md, instruction-level 44d0e42 + ec31608): per snapshot (session windows) the 10-level book goes into
// row c of a 50-row ring; for entry i (lag L = btsList.i, hl = hls.i), V = the queue qty at the CURRENT touch price in rows
// k = 0..L back (k = 0 = the current snapshot; first level within 1e-5; stops at no match), newest first; n > 2: m = n / 3, S1 /
// S2 / S3 = sums of v[0..m) / [m..2m) / [2m..n); up = S1 < S2 && v[2m-1] + S3 > S2 (slot 5's second up sum starts one element
// early), down = !(S1 < S2) && !(S3 > S2); x1 = (askUp - bidUp) / (askUp + bidUp), x2 = (bidDown - askDown) / (bidDown + askDown)
// (sides by member offset, LEVELS.md), NaN -> 0 and still pushed; bank1 / bank2 push at clk; c advances last. Out <term>.i.a / .b
// = the decayed sums.
// ZZQO.e: per new order, notional q * p by side (sell = -1 side), e = buy - sell over the interval since the last output
// (reset after each output). GUESSED from the store survey (which entries, which reset) -- grade to confirm.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzyg : family {
    struct entry {
        std::string name;
        int idx = 0;
        int lag = 0;      // L_i = btsList.i ([0x190])
        pm_ema b1, b2;    // bank1 [0x1a8] / bank2 [0x1c0], hl = hls.i
    };
    std::vector<entry> ents;
    static constexpr int ring = 50;
    double bpx[ring][10], apx[ring][10], bq[ring][10], aq[ring][10];  // [0xf8] / [0x110] / [0x128] / [0x140]
    int c = 0;                                                        // DWORD [0x188]
    bool qo = false;
    // ZZQO (docs/specs/ZZQO.md slot 7): per-interval counts / qty / notional of buy (o) vs sell (f) orders, reset at every
    // output; the day counts behind c are never reset. Fed from the book's lists of the orders an order record touched
    // (hob::aff).
    mutable double qb = 0, qs = 0, cnb = 0, cns = 0, vb = 0, vs = 0;
    double dayb = 0, days = 0;
    const day_table* tqo = nullptr;
    int fqo = -1;
    static std::vector<std::pair<std::string, int>> list() {
        std::vector<std::pair<std::string, int>> o;
        for (const char* nm : {"zzyg", "zzyg2"})
            for (int i = 0; i < 8; ++i) {
                const std::string n(nm), s = std::to_string(i);
                if (std::isnan(rc((n + ".hls." + s).c_str())) || std::isnan(rc((n + ".btsList." + s).c_str()))) break;
                o.emplace_back(n, i);
            }
        return o;
    }
    zzyg() {
        for (int r = 0; r < ring; ++r)
            for (int j = 0; j < 10; ++j) bpx[r][j] = apx[r][j] = bq[r][j] = aq[r][j] = std::nan("");
        for (const auto& [n, i] : list()) {
            entry e;
            e.name = n;
            e.idx = i;
            const std::string s = std::to_string(i);
            e.b1.half = e.b2.half = rc((n + ".hls." + s).c_str());
            e.lag = static_cast<int>(rc((n + ".btsList." + s).c_str()));
            ents.push_back(std::move(e));
        }
        qo = true;  // ZZQO needs only the order stream
        if ((tqo = find_table("ZZQO"))) fqo = tqo->field("q");
    }
    // the queue qty at price p over rows k = 1 .. L back (k = 1 = the previous snapshot), newest first; stops at no match
    void walk(double p, int L, const double (*px)[10], const double (*q)[10], std::vector<double>& v) const {
        v.clear();
        if (!(p > 0) || L <= 0) return;
        for (int k = 0; k <= L; ++k) {  // k = 0 is the current snapshot (row c, just written): 1204 zzyg2.0.b exact .000 -> 1.000
            const int row = (c + ring - k) % ring;
            int hit = -1;
            for (int j = 0; j < 10; ++j)
                if (std::fabs(p - px[row][j]) < 1e-5) {  // K 176b00
                    hit = j;
                    break;
                }
            if (hit < 0) break;
            v.push_back(q[row][hit]);
        }
    }
    static void updown(const std::vector<double>& v, int& up, int& dn) {  // S3 runs to the end (leftovers in S3)
        up = dn = 0;
        const int n = static_cast<int>(v.size());
        if (n <= 2) return;
        const int m = n / 3;
        double s1 = 0, s2 = 0, s3 = 0;
        for (int i = 0; i < m; ++i) s1 += v[static_cast<std::size_t>(i)];
        for (int i = m; i < 2 * m; ++i) s2 += v[static_cast<std::size_t>(i)];
        for (int i = 2 * m; i < n; ++i) s3 += v[static_cast<std::size_t>(i)];
        // up: the second sum starts at v[2m-1], not v[2m] (0x131ccf / 0x131ebf: begin + 2m - 1, both sides); for m = 1 that test is
        // v[1] + S3 > v[1], always true. 1204: zzyg.0.a / 1.a / zzyg2.0.b exact .9998 / .9996 / .9998, pearson 1.0000 (S1 < S2 alone
        // .989 / .966; S1 < S2 < S3 .846 / .962)
        up = (s1 < s2 && v[static_cast<std::size_t>(2 * m - 1)] + s3 > s2) ? 1 : 0;
        dn = (!(s1 < s2) && !(s3 > s2)) ? 1 : 0;
    }
    static double fin(double x) { return (std::isnan(x) || std::fabs(x) > 1.7976931348623157e308) ? 0.0 : x; }
    void on_snap(const tape& tp, double t, double s_ex, double lsod, double) {
        if (ents.empty() || !outs::ring_gate(lsod, s_ex, "zzyg")) return;  // slot-5 gate on rec+0x20 (0x130fc3)
        for (int j = 0; j < 10; ++j) {  // row c = the current snapshot (0x1310d0)
            bpx[c][j] = tp.lv_bid_px(j);
            apx[c][j] = tp.lv_ask_px(j);
            bq[c][j] = tp.lv_bid_q(j);
            aq[c][j] = tp.lv_ask_q(j);
        }
        const double pb = bpx[c][0], pa = apx[c][0];
        std::vector<double> vb, va;
        for (auto& e : ents) {
            walk(pb, e.lag, bpx, bq, vb);
            walk(pa, e.lag, apx, aq, va);
            int bu, bd, au, ad;
            updown(vb, bu, bd);
            updown(va, au, ad);
            const double x1 = fin(static_cast<double>(au - bu) / static_cast<double>(au + bu));  // (askUp - bidUp) / (...) (LEVELS.md)
            const double x2 = fin(static_cast<double>(bd - ad) / static_cast<double>(bd + ad));  // (bidDown - askDown) / (...)
            e.b1.update(t, x1);
            e.b2.update(t, x2);
        }
        c = (c + 1) % ring;  // 0x1321a0, after both walks and all pushes
    }
    void on_order(const tape& tp, double t, double, double price, double vol, double side) {
        if (!qo || tp.order_del || !(t > 0)) return;
        // An order record adds only its remainder that comes to rest after the book's cross, on its own side (hob::aff).
        // 1204 grade: a / c / d pearson 1.0000, e .9999, b / f .996, exact .988-.997. Every other form graded lower: the full
        // order size (.91-.97), also counting the consumed resting orders (.81-.94), a two-sided-book gate (e .915).
        for (const auto& e : tp.book.aff) {
            if (e.buy) qb += e.q * e.px, cnb += 1, vb += e.q, dayb += 1;
            else qs += e.q * e.px, cns += 1, vs += e.q, days += 1;
        }
        // probe CRUCIBLE_ZZQO_TRACE=<sid>:<lsod0>:<lsod1>: one stderr line per order record of that stock in the local window
        // (price, qty, side, what rested, the day counts after it)
        static const double zt[3] = {[] { const char* e = std::getenv("CRUCIBLE_ZZQO_TRACE"); return e ? std::atof(e) : -1.0; }(),
                                     [] { const char* e = std::getenv("CRUCIBLE_ZZQO_TRACE"); const char* c = e ? std::strchr(e, ':') : nullptr; return c ? std::atof(c + 1) : 0.0; }(),
                                     [] { const char* e = std::getenv("CRUCIBLE_ZZQO_TRACE"); const char* c = e ? std::strchr(e, ':') : nullptr; c = c ? std::strchr(c + 1, ':') : nullptr; return c ? std::atof(c + 1) : 0.0; }()};
        if (zt[0] > 0 && tp.sid == static_cast<std::int32_t>(zt[0]) && tp.ev_lsod >= zt[1] && tp.ev_lsod <= zt[2]) {
            double rb = 0, rs = 0;
            for (const auto& e : tp.book.aff) (e.buy ? rb : rs) += e.q;
            std::fprintf(stderr, "ZZQOTRACE sid=%d lsod=%.6f t=%.6f px=%.4f vol=%g side=%g type=%d n_aff=%zu rested_b=%g rested_s=%g dayb=%g days=%g c=%g\n",
                         tp.sid, tp.ev_lsod, t, price, vol, side, tp.order_type, tp.book.aff.size(), rb, rs, dayb, days, dayb - days);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& [n, i] : list()) {
            o.push_back(n + "." + std::to_string(i) + ".a");
            o.push_back(n + "." + std::to_string(i) + ".b");
        }
        for (const char* x : {"zzqo.a", "zzqo.b", "zzqo.c", "zzqo.d", "zzqo.e", "zzqo.f"}) o.emplace_back(x);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        for (const auto& e : ents) {  // slot 7: the decayed SUM of each bank entry, NaN / DBL_MAX -> 0
            *o++ = fin(ema_decayed_sum(e.b1, t));
            *o++ = fin(ema_decayed_sum(e.b2, t));
        }
        if (qo) {
            const bool on = t > 0;
            auto dv = [](double a, double b) { return b == 0 ? 0.0 : a / b; };
            // CRUCIBLE_ZZQO_DUMP=1: PM's dump branch (BYTE [0x190]), out a = [0x148] = both sides' rested qty, b..f = 0
            static const bool dump = [] { const char* e = std::getenv("CRUCIBLE_ZZQO_DUMP"); return e && *e == '1'; }();
            if (dump) {
                *o++ = on ? vb + vs : 0.0;
                for (int k = 0; k < 5; ++k) *o++ = 0.0;
                qb = qs = cnb = cns = vb = vs = 0;
                return o;
            }
            const double f = tqo ? tqo->at(tp.sid, fqo, tab_seek("zzqo", tp.ev_lsod, tp.book.now_s)) : std::nan("");  // yesterday's ZZQO 'q' at the exchange second (daytab.hpp tab_seek)
            *o++ = on ? cnb - cns : 0.0;
            *o++ = on ? dv(cnb - cns, cnb + cns) : 0.0;
            *o++ = on ? dayb - days : 0.0;
            *o++ = on ? (std::isnan(f) ? vb - vs : dv(vb - vs, f)) : 0.0;  // without the table: the raw net qty
            *o++ = on ? qb - qs : 0.0;
            *o++ = on ? dv(qb - qs, qb + qs) : 0.0;
            qb = qs = cnb = cns = vb = vs = 0;
        }
        return o;
    }
};

}  // namespace eng
