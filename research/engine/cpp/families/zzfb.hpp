// zzfb: the snapshot's total amount on a 711-slot grid (last value before each slot's end).
#pragma once

#include <cmath>

#include "base.hpp"

namespace eng {

struct zzfb : family {
    static constexpr const char* stem = "zzfb";
    static constexpr status st = status::guessed;
    last_before c{711, 0.0};
    void on_snap(const tape&, double t, double, double, double amount) { c.feed(t, amount); }
    void dump(std::string& o, const tape&) {
        const auto& v = c.close();
        // PM writes each slot as a whole yuan, round-half-away (seed 1203 vs PM intrading: integer on 100 % of keys, .56 / .6 / .92 up)
        for (std::size_t k = 0; k < v.size(); ++k) put(o, "zzfb.c." + std::to_string(k), std::isnan(v[k]) ? v[k] : std::round(v[k]));
    }
};

}  // namespace eng
