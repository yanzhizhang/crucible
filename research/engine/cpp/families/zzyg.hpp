// ZZYG (docs/specs/ZZYG.md formula-first 1826cdf) and ZZQO.e (docs/specs/ZZQO.md formula-first 880082c).
// ZZYG: NOT BUILT (both .a / .b NaN) -- the reading below is superseded by 44d0e42 (queue qty at the touch, lag list,
// NaN pushed as 0); kept only until the exact rebuild. Old reading: per snapshot best bid / ask are appended; for entry i (hl = hls.i, window = btsList.i), the last
// 3m of min(n, bts) entries (m = n / 3) are cut into three sums S1 < S2 < S3 -> up, S1 > S2 > S3 -> down, per side;
// bank1[i].push((bidUp - askUp) / (bidUp + askUp)) (neither rising: NaN, no push; 414b9d0). Out <term>.i.a = bank1[i] sum decayed to now; <term>.i.b = NaN (bank2's
// inputs H / A / B not read exactly: NOT BUILT, no guess). GUESSED: btsList bounds the window.
// ZZQO.e: per new order, notional q * p by side (sell = -1 side), e = buy - sell over the interval since the last output
// (reset after each output). GUESSED from the store survey (which entries, which reset) -- grade to confirm.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzyg : family {
    struct entry {
        std::string name;
        int idx = 0;
        int bts = 0;
        pm_ema b1;  // bank 1
    };
    std::vector<entry> ents;
    std::vector<double> vb, va;
    int maxbts = 0;
    bool qo = false;
    mutable double qb = 0, qs = 0;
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
        for (const auto& [n, i] : list()) {
            entry e;
            e.name = n;
            e.idx = i;
            const std::string s = std::to_string(i);
            e.b1.half = rc((n + ".hls." + s).c_str());
            e.bts = static_cast<int>(rc((n + ".btsList." + s).c_str()));
            if (e.bts > maxbts) maxbts = e.bts;
            ents.push_back(std::move(e));
        }
        qo = true;  // zzqo.e needs only the order stream
    }
    static void trend(const std::vector<double>& v, int bts, int& up, int& dn) {
        up = dn = 0;
        const int n = std::min(static_cast<int>(v.size()), bts), m = n / 3;
        if (m < 1) return;
        const std::size_t b = v.size() - static_cast<std::size_t>(3 * m);
        double s[3] = {0, 0, 0};
        for (int w = 0; w < 3; ++w)
            for (int j = 0; j < m; ++j) s[w] += v[b + static_cast<std::size_t>(w * m + j)];
        if (s[0] < s[1] && s[1] < s[2]) up = 1;
        else if (s[0] > s[1] && s[1] > s[2]) dn = 1;
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (ents.empty() || !outs::in_window(lsod) || !(t > 0)) return;
        vb.push_back(tp.bid);
        va.push_back(tp.ask);
        if (static_cast<int>(vb.size()) > 2 * maxbts + 16) {  // keep the tail only (bounded memory)
            vb.erase(vb.begin(), vb.end() - maxbts);
            va.erase(va.begin(), va.end() - maxbts);
        }
        for (auto& e : ents) {
            int ub, db, ua, da;
            trend(vb, e.bts, ub, db);
            trend(va, e.bts, ua, da);
            const double x = static_cast<double>(ub - ua) / static_cast<double>(ub + ua);  // x1 (414b9d0): (bidUp - askUp) / (bidUp + askUp)
            if (std::isfinite(x)) e.b1.update(t, x);
        }
        // bank 2 is not built: its inputs (H, A, B) are not read exactly yet -- .b stays NaN (no guesses)
    }
    void on_order(const tape& tp, double t, double, double price, double vol, double side) {
        if (!qo || tp.order_del || !(t > 0)) return;
        if (side < 0) qs += vol * price;
        else qb += vol * price;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& [n, i] : list()) {
            o.push_back(n + "." + std::to_string(i) + ".a");
            o.push_back(n + "." + std::to_string(i) + ".b");
        }
        o.emplace_back("zzqo.e");
        return o;
    }
    double* outputs(double* o, double t) const {
        for (std::size_t k = 0; k < ents.size(); ++k) {
            *o++ = std::nan("");  // NOT BUILT: 44d0e42 shows bank 1 reads queue qty at the touch over a lag list (the coded
            *o++ = std::nan("");  // price-window reading is wrong); both banks wait for the four UNREAD items
        }
        if (qo) {
            *o++ = t > 0 ? qb - qs : 0.0;
            qb = qs = 0;
        }
        return o;
    }
};

}  // namespace eng
