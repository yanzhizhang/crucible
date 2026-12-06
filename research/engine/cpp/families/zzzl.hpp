// ZZZL (docs/specs/ZZZL.md, complete): beta-hedged log return vs reference points of the last 3 days.
// f(Pr, Rr) = log(P / Pr) - beta log(R / Rr), 0 if any input is 0 or a log is NaN. P = the stock's last px, R = the index
// level (event kind 4). Outputs a..i: a = the current blen block of the stock / index samplers (last value per bin,
// forward-filled), b = open D-1, c / d / e = minute m = floor(t / 60) + 15 of lags 1..3 (stock midPriceLastValid, index
// lastTradePrice), f = close D-2, g = open D-2, h = close D-3, i = open D-3. Inputs: sod keys zzzl.beta, zzzl.{x,u,y,v}{1..3}
// (stock open / close adjusted, index open / close raw) and the minute table ZZZLM (s1..s3, i1..i3), all from sod.py.
#pragma once

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "outs.hpp"

namespace eng {

struct zzzl_bins {  // 0x133d50: k = floor(t / w), the last value per bin, skipped bins forward-filled
    double w = 0;
    std::vector<double> v;
    long last = -1;
    double lastx = std::nan("");
    void init(double width) {
        w = width;
        v.assign(static_cast<std::size_t>(std::ceil(14400.0 / w)), std::nan(""));
    }
    void push(double t, double x) {
        const long k = static_cast<long>(std::floor(t / w));
        if (k < 0 || k >= static_cast<long>(v.size())) return;
        for (long j = last + 1; j < k; ++j) v[static_cast<std::size_t>(j)] = lastx;
        v[static_cast<std::size_t>(k)] = x;
        if (k > last) last = k;
        lastx = x;
    }
};

struct zzzl : family {
    struct term {
        std::string name;
        double blen;
        zzzl_bins sp, si;
        double r = 0;        // this term's latest index level
        bool gated = false;  // cfg forH: index records must be in the session (0x1336f0) before they count
    };
    std::vector<term> terms;
    const day_table* tm = nullptr;
    int f_s[3] = {-1, -1, -1}, f_i[3] = {-1, -1, -1};
    int k_beta = -1, k_x[3], k_u[3], k_y[3], k_v[3];
    double p = 0;
    mutable double r = 0;  // the level of the term being output (set per term in outputs)
    static std::vector<std::pair<std::string, double>> cfg() {
        std::vector<std::pair<std::string, double>> o;
        for (const char* nm : {"zzzl", "zzzl2"}) {
            const double b = rc((std::string(nm) + ".blen").c_str());
            if (!std::isnan(b) && b > 0) o.emplace_back(nm, b);
        }
        return o;
    }
    zzzl() {
        for (const auto& [nm, b] : cfg()) {
            term t{nm, b, {}, {}};
            const double fh = rc((nm + ".forH").c_str());
            t.gated = !std::isnan(fh) && fh != 0;
            t.sp.init(b);
            t.si.init(b);
            terms.push_back(std::move(t));
        }
        tm = find_table("ZZZLM");
        for (int j = 0; j < 3; ++j) {
            const std::string d = std::to_string(j + 1);
            if (tm) {
                f_s[j] = tm->field("s" + d);
                f_i[j] = tm->field("i" + d);
            }
            k_x[j] = sod_index("zzzl.x" + d);
            k_u[j] = sod_index("zzzl.u" + d);
            k_y[j] = sod_index("zzzl.y" + d);
            k_v[j] = sod_index("zzzl.v" + d);
        }
        k_beta = sod_index("zzzl.beta");
    }
    void on_snap(const tape& tp, double t, double, double lsod, double) {
        if (terms.empty() || !outs::in_window(lsod) || !(t >= 0)) return;
        double px;
        const bool a = tp.ask >= 1e-10, b = tp.bid >= 1e-10;
        if (tp.snap_px > 0) px = tp.snap_px;
        else if (a && b && tp.ask >= tp.bid) px = (tp.ask + tp.bid) * 0.5;
        else if (a) px = tp.ask;
        else if (b) px = tp.bid;
        else px = tp.pc;
        for (auto& x : terms) x.sp.push(t, px);
        p = px;
    }
    // The latest index level per term: with cfg forH set only index records of the session count; without it every record
    // does, the pre-open ones included. 1204: zzzl2 (no forH) has values on the first scored row of all 300 stocks, where no
    // session index record has arrived yet; zzzl (forH) is 0 there. The binned series starts at clock 0 either way.
    void on_index(const tape&, double t, double, double level) {
        if (terms.empty() || !(level > 0)) return;
        for (auto& x : terms) {
            if (t >= 0) x.si.push(t, level);
            if (t >= 0 || !x.gated) x.r = level;
        }
    }
    double f(double beta, double pr, double rr) const {
        if (p == 0 || r == 0 || pr == 0 || rr == 0) return 0.0;
        const double l1 = std::log(p / pr), l2 = std::log(r / rr);
        if (std::isnan(l1) || std::isnan(l2)) return 0.0;
        return l1 - beta * l2;
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& [nm, b] : cfg())
            for (const char* c : {"a", "b", "c", "d", "e", "f", "g", "h", "i"}) o.push_back(nm + "." + c);
        return o;
    }
    double* outputs(double* o, const tape& tp, double t) const {
        const double beta = tp.sod_at(k_beta);
        const long m = static_cast<long>(std::floor(t / 60.0)) + 15;
        for (const auto& x : terms) {
            const long k = static_cast<long>(std::floor(t / x.blen));
            r = x.r;
            if (!(t >= 0) || k < 0 || k >= static_cast<long>(x.sp.v.size())) {
                for (int i = 0; i < 9; ++i) *o++ = 0.0;
                continue;
            }
            *o++ = f(beta, x.sp.v[static_cast<std::size_t>(k)], x.si.v[static_cast<std::size_t>(k)]);
            *o++ = f(beta, tp.sod_at(k_x[0]), tp.sod_at(k_y[0]));
            for (int j = 0; j < 3; ++j)
                *o++ = tm ? f(beta, tm->at_row(tp.sid, f_s[j], m), tm->at_row(tp.sid, f_i[j], m)) : 0.0;
            *o++ = f(beta, tp.sod_at(k_u[1]), tp.sod_at(k_v[1]));
            *o++ = f(beta, tp.sod_at(k_x[1]), tp.sod_at(k_y[1]));
            *o++ = f(beta, tp.sod_at(k_u[2]), tp.sod_at(k_v[2]));
            *o++ = f(beta, tp.sod_at(k_x[2]), tp.sod_at(k_y[2]));
        }
        return o;
    }
};

}  // namespace eng
