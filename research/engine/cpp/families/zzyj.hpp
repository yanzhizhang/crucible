// ZZYJ (docs/specs/ZZYJ.md) and ZZLK (docs/specs/ZZLK.md): resting orders of the first lvlId book levels bucketed by price
// against yesterday's ZZUG band (ZZUG/<D>/samplerSS.nc, cube ZZUGSS: hi = m, lo = s). Computed at output time (slot 7).
// ZZYJ: age sums per bucket (age = now - order record time, exchange seconds; spec open: the clock), imbalance ask - bid.
// ZZLK: order counts inside [lo, hi], bid - ask, with lo = [0x108] = yesterday's day mean of 'm' and hi = [0x110] = day mean
// of 's' (asm-confirmed, the reverse of ZZYJ's orientation; samplerSS has one row, so the day mean is that row). Guessed:
// side A = bids.
// A stock missing from the table keeps its outputs at 0 (PM: slot 7 returns without writing). Without the table: 0 (the
// EMA band of ZZYJ slot 2 is not built).
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzyj : family {
    struct term {
        std::string name;
        int nlvl = -1;
    };
    std::vector<term> yj, lk;
    const day_table* tug = nullptr;
    int f_m = -1, f_s = -1;
    zzyj() {
        if ((tug = find_table("ZZUGSS"))) {
            f_m = tug->field("m");
            f_s = tug->field("s");
        }
        for (const auto& nm : outs::terms("zzyj", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str());
            yj.push_back({nm, std::isnan(l) || l < 0 ? -1 : static_cast<int>(l)});  // ZZYJ: < 0 = all levels
        }
        for (const auto& nm : outs::terms("zzlk", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str());
            lk.push_back({nm, std::isnan(l) || l <= 0 ? -1 : static_cast<int>(l)});  // ZZLK: 0 = all levels
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzyj", "lvlId"))
            for (const char* x : {".a", ".b", ".c", ".d"}) o.push_back(nm + x);
        for (const auto& nm : outs::terms("zzlk", "lvlId")) o.push_back(nm);
        return o;
    }
    static double imb(double x, double y) { return (x + y) == 0 ? 0.0 : (x - y) / (x + y); }
    double* outputs(double* o, const tape& tp, double t) const {
        const double hi = tug ? tug->at(tp.sid, f_m, 0) : qnan, lo = tug ? tug->at(tp.sid, f_s, 0) : qnan;
        const bool band = !std::isnan(hi) && !std::isnan(lo) && t > 0;
        // probe CRUCIBLE_ZZYJ_AGE = <now><order>, each x (exchange) or l (local), all on the lunch-free trading clock;
        // default ll: graded 2026-12-03 (ZZYJ.md)
        static const std::string agek = [] { const char* e = std::getenv("CRUCIBLE_ZZYJ_AGE"); return std::string(e ? e : "ww"); }();
        auto tcx = [](double s) { return s <= 41400 ? s - 34200 : (s < 46800 ? 7200.0 : s - 46800 + 7200); };
        // 'w' = local wall clock (lunch included), back from the lunch-free clock: ZZAG grade J samples (same field o+0x10)
        auto wall = [](double x) { return x <= 7200 ? x : x + 5400; };
        const double now = agek[0] == 'w' ? wall(t) : (agek[0] == 'l' ? t : tcx(tp.book.now_s));
        thread_local book_flat own;  // the row's flat book (hob.hpp), built here only when called outside mark_values
        if (!tp.flat.valid && band && !yj.empty()) own.build(tp.book);
        const book_flat& F = tp.flat.valid ? tp.flat : own;
        for (const auto& z : yj) {
            if (!band) {
                for (int i = 0; i < 4; ++i) *o++ = 0.0;
                continue;
            }
            double all[2] = {0, 0}, below[2] = {0, 0}, in[2] = {0, 0}, above[2] = {0, 0};  // [0] asks, [1] bids
            for (int sd = 0; sd < 2; ++sd) {
                const hob::side_t side = sd == 0 ? hob::ask : hob::bid;
                const auto& O = F.o[side];
                const auto& L = F.l[side];
                for (std::size_t k = 0, nk = F.nlev(side, z.nlvl); k < nk; ++k) {
                    const double px = L[k].px;
                    for (std::uint32_t i = L[k].b; i < L[k].e; ++i) {
                        const auto& od = O[i];
                        const double age = now - (agek[1] == 'w' ? wall(od.t) : (agek[1] == 'l' ? od.t : tcx(od.s)));
                        all[sd] += age;
                        if (px > hi) above[sd] += age;
                        else if (px < lo) below[sd] += age;
                        else in[sd] += age;
                    }
                }
            }
            // grade F samples (2026-12-03): PM = -engine at equal magnitude with (ask - bid) -> the imbalance is bid - ask
            *o++ = imb(all[1], all[0]);
            *o++ = imb(below[1], below[0]);
            *o++ = imb(in[1], in[0]);
            *o++ = imb(above[1], above[0]);
        }
        for (const auto& z : lk) {
            if (!band) {
                *o++ = 0.0;
                continue;
            }
            double c[2] = {0, 0};  // [0] bids (side A), [1] asks
            const double klo = hi, khi = lo;  // ZZLK: lo = m (ZZYJ's hi), hi = s (ZZYJ's lo)
            for (int sd = 0; sd < 2; ++sd)
                tp.book.levels(sd == 0 ? hob::bid : hob::ask, z.nlvl, [&](double px, double, int cnt, const hob::level&) {
                    if (klo <= px && px <= khi) c[sd] += cnt;
                });
            *o++ = imb(c[0], c[1]);
        }
        return o;
    }
};

}  // namespace eng
