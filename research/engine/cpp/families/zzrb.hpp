// ZZRB (docs/specs/ZZRB.md, slot 3 + formula-first exact 1381000): +-1 once per aggressive order reaching mlc fills.
// Per trade (local session windows): key = the bid order (s = +1) if it is > the ask order, else the ask order (s = -1);
// entry count += 1, last = clk (new entries: flag -1, appended to a FIFO). Then evict from the FIFO front while clk - last
// >= 1.0 s (stop at the first younger node). If count >= mlc and flag < 0: flag = 0, Ema.push(clk, s). Out = the decayed
// Ema sum clipped to [-5, 5], 0 before the open. cfg zzrb.hl, zzrb.mlc. Same order-number mapping as ZZWF (rec+0x30 = bid).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzrb : family {
    struct ent {
        std::int32_t count = 0;
        double last = 0;
        int flag = -1;
    };
    bool on = false;
    int mlc = 0;
    pm_ema e;
    std::unordered_map<std::int64_t, ent> m;
    std::deque<std::int64_t> fifo;
    zzrb() {
        const double h = rc("zzrb.hl"), c = rc("zzrb.mlc");
        on = !std::isnan(h) && !std::isnan(c);
        if (!on) return;
        e.half = h;
        mlc = static_cast<int>(c);
    }
    void on_trade(const tape& tp, double t_loc, double s_ex, double, double) {
        if (!on || !outs::in_window(tp.ev_lsod)) return;
        const double t = outs::rec20_clk(t_loc, s_ex);  // clk = trading clock of rec+0x20
        const bool buy = tp.tr_bno > tp.tr_ano;
        const std::int64_t key = static_cast<std::int64_t>(buy ? tp.tr_bno : tp.tr_ano);
        auto it = m.find(key);
        if (it == m.end()) {
            it = m.emplace(key, ent{}).first;
            fifo.push_back(key);
        }
        it->second.count += 1;
        it->second.last = t;
        while (!fifo.empty()) {
            auto f = m.find(fifo.front());
            if (f == m.end()) {
                fifo.pop_front();
                continue;
            }
            if (t - f->second.last >= 1.0) {
                m.erase(f);
                fifo.pop_front();
            } else {
                break;
            }
        }
        auto cur = m.find(key);
        if (cur != m.end() && cur->second.count >= mlc && cur->second.flag < 0) {
            cur->second.flag = 0;
            e.update(t, buy ? 1.0 : -1.0);
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        if (!std::isnan(rc("zzrb.hl")) && !std::isnan(rc("zzrb.mlc"))) o.emplace_back("zzrb");
        return o;
    }
    double* outputs(double* o, double t) const {
        if (on) *o++ = t > 0 ? std::min(5.0, std::max(-5.0, ema_decayed_sum(e, t))) : 0.0;
        return o;
    }
};

}  // namespace eng
