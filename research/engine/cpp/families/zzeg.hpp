// zzeg: the 4-day channel (previous 3 days + today's snapshot high / low) and the 300 s average of its mid, carried overnight.
#pragma once

#include <cstdlib>
#include <string>

#include "base.hpp"

namespace eng {

// NaN-skipping max / min (NaN only when both are).
inline double nmax(double a, double b) { return std::isnan(a) ? b : (std::isnan(b) ? a : (b > a ? b : a)); }
inline double nmin(double a, double b) { return std::isnan(a) ? b : (std::isnan(b) ? a : (b < a ? b : a)); }
// Today's high / low as the channel sees them: the snapshot's own fields widened by the TRADES received so far. PM's low is
// ahead of the snapshot's field (300502 1204: 210.38 at the 10:45:00 cut from a trade at 10:44:59.05; the snapshot carrying
// that low arrives 1.5 s after the cut), and the spans pushed meanwhile stay in the average. CRUCIBLE_ZZEG_HL=snap = the
// snapshot's fields alone.
inline bool zzeg_hl_snap() {
    static const bool v = [] { const char* e = std::getenv("CRUCIBLE_ZZEG_HL"); return e && std::string(e) == "snap"; }();
    return v;
}
inline double day_high(const tape& t) { return zzeg_hl_snap() ? t.hi_f : nmax(t.hi_f, t.high); }
inline double day_low(const tape& t) { return zzeg_hl_snap() ? t.lo_f : nmin(t.lo_f, t.low); }
inline double chan_high(const tape& t) { return nmax(t.ch_h, day_high(t)); }
inline double chan_low(const tape& t) { return nmin(t.ch_l, day_low(t)); }
inline double chan_span(const tape& t) {
    double h = chan_high(t), l = chan_low(t);
    return (std::isnan(h) || std::isnan(l)) ? qnan : (h + l) / 2;
}

struct zzeg : family {
    static constexpr const char* stem = "zzeg";
    static constexpr status st = status::pinned;
    static void rules(std::vector<rule>& o) { o.push_back(family_rule("zzeg.c.rEma|c0", "snap", 300, "span")); }
    void dump(std::string& o, const tape& t) {
        put(o, "zzeg.c.high", chan_high(t));
        put(o, "zzeg.c.low", chan_low(t));
        // PM's span is the value of the last snapshot's push, not the channel's mid at dump time (300502 1204, the 10:45:00
        // cut: high / low already hold a trade's new low, span is still the one pushed at the last snapshot)
        put(o, "zzeg.c.span", std::isnan(t.zzeg_span) ? chan_span(t) : t.zzeg_span);
    }
};

}  // namespace eng
