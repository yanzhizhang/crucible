// ZZOR (docs/specs/ZZOR.md, complete): running mean / sd of today's order prices (slot 2, per order record in session, price
// > 0; 0x135ec0: mean += (p - mean) / n, population var = sum p^2 / n - mean^2), then per book side the resting orders of the
// first lvlId levels counted by zone (p < lo strict, lo <= p <= hi, p > hi; lo / hi = mean -+ sd); outputs (asks - bids) /
// (asks + bids): a = above hi, b = inside, c = below. Zero before the open.
// To check against PM's captured columns: the order hook here also sees SH delete records (whether PM's slot 2 counts them is
// unread), and var <= 0 collapses the band to the mean (the spec's sd fallback rows were not paged).
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzor : family {
    struct term {
        std::string name;
        int nlvl = -1;
    };
    std::vector<term> ts;
    double n = 0, mean = 0, ssq = 0;
    zzor() {
        for (const auto& nm : outs::terms("zzor", "lvlId")) {
            const double l = rc((nm + ".lvlId").c_str());
            ts.push_back({nm, std::isnan(l) || l < 0 ? -1 : static_cast<int>(l)});
        }
    }
    void on_order(const tape&, double t, double, double price, double, double) {
        static const double t_max = rc("window.t_max");
        if (ts.empty() || !(t > 0) || !(t <= t_max) || !(price > 0)) return;  // session gate (the order hook has no local time)
        n += 1;
        mean += (price - mean) / n;
        ssq += price * price;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& nm : outs::terms("zzor", "lvlId"))
            for (const char* x : {".a", ".b", ".c"}) o.push_back(nm + x);
        return o;
    }
    static double imb(double a, double b) { return (a + b) == 0 ? 0.0 : (b - a) / (a + b); }
    double* outputs(double* o, const tape& tp, double t) const {
        const double var = n > 0 ? ssq / n - mean * mean : 0.0, sd = var > 0 ? std::sqrt(var) : 0.0;
        const double lo = mean - sd, hi = mean + sd;
        for (const auto& z : ts) {
            if (!(t > 0) || n == 0) {
                for (int i = 0; i < 3; ++i) *o++ = 0.0;
                continue;
            }
            double above[2] = {0, 0}, in[2] = {0, 0}, below[2] = {0, 0};  // [0] A = bids, [1] B = asks
            for (int sd2 = 0; sd2 < 2; ++sd2)
                tp.book.levels(sd2 == 0 ? hob::bid : hob::ask, z.nlvl, [&](double px, double, int cnt, const hob::level&) {
                    if (px < lo) below[sd2] += cnt;
                    else if (px > hi) above[sd2] += cnt;
                    else in[sd2] += cnt;
                });
            *o++ = imb(above[0], above[1]);
            *o++ = imb(in[0], in[1]);
            *o++ = imb(below[0], below[1]);
        }
        return o;
    }
};

}  // namespace eng
