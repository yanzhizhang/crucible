// param_check: config keys the engine does NOT read because it has their value as a literal (or has no code for them).
// Run once when the engine context is built (engine_ctx::load): a key that is present in the constants file and disagrees
// with what the engine implements is reported and the run stops. The config value itself is never printed.
//   CRUCIBLE_PARAM_CHECK=warn  print the lines and go on;  =off  skip the check;  anything else / unset = stop.
// Deliberately ignored (output / housekeeping flags, no factor value depends on them): dump, dumpCp, useOb, forOut.
// Not checked: dir (a string; PM reads it, the engine fixes it per term name), forH (read by PM; only zzzl.forH is applied here), mlc and zzjx hl (PM_QUIRKS.md #16), m / s (ZZMH: undecided). See docs/specs/PARAMS.md.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "families/all.hpp"

namespace eng {

// chan.bin holds the high / low of this many previous trading days. The engine only reads the file (runner.hpp read_chan);
// the count is the exporter's: run_cpp.py prev_channel and lake.py prev_channel both stop at 3 days.
constexpr int chan_prev_days = 3;

// The slot count of a zzgh_t<N> / zzjb_t<N> term, taken from the class itself.
template <int N>
constexpr int slots_of(const zzgh_t<N>*) { return N; }
template <int N>
constexpr int slots_of(const zzjb_t<N>*) { return N; }
template <typename T>
constexpr double bin_width_of() { return session / slots_of(static_cast<const T*>(nullptr)); }

enum class param_kind {
    fixed,        // the engine implements exactly `value`: present and different = mismatch
    unsupported,  // the engine has no code for the key: present and non-zero = mismatch
    no_reader,    // the same, where the key's off value is not known: present at all = mismatch
    always_on,    // a flag the engine treats as set: present and exactly 0 = mismatch
    report_only,  // the key belongs to an output the engine does not produce: never a mismatch, a note under =warn
};

struct param_entry {
    std::string term, key;
    param_kind kind;
    double value;      // fixed only
    const char* what;  // what the engine does
    const char* file;
};

// The table. Term names come from the constants file itself (outs::terms: every "<prefix>*.<key>" that is present), so a
// term added to the config later is covered without a change here.
inline std::vector<param_entry> param_table() {
    std::vector<param_entry> t;
    auto each = [&](const char* prefix, const char* key, param_kind k, double v, const char* what, const char* file) {
        for (const auto& nm : outs::terms(prefix, key)) t.push_back({nm, key, k, v, what, file});
    };
    auto one = [&](const char* term, const char* key, param_kind k, double v, const char* what, const char* file) {
        t.push_back({term, key, k, v, what, file});
    };
    const double nan = std::nan("");
    // the number of reference days: zzzl's lag arrays have a fixed length
    each("zzzl", "prevDays", param_kind::fixed, static_cast<double>(sizeof(zzzl::f_s) / sizeof(int)), "3 reference days, the length of the lag arrays",
         "families/zzzl.hpp");
    // slot grids: the slot count is a template argument, the bin width follows from it
    one("zzgh", "blen", param_kind::fixed, bin_width_of<zzgh>(), "bin width = 14220 / 948 slots", "families/zzgh.hpp");
    one("zzgh2", "blen", param_kind::fixed, bin_width_of<zzgh2>(), "bin width = 14220 / 1422 slots", "families/zzgh.hpp");
    one("zzjb", "blen", param_kind::fixed, bin_width_of<zzjb>(), "bin width = 14220 / 948 slots", "families/zzjb.hpp");
    one("zzjb2", "blen", param_kind::fixed, bin_width_of<zzjb2>(), "bin width = 14220 / 1422 slots", "families/zzjb.hpp");
    // the channel input (zzeg, zzeg2)
    each("zzeg", "prevDays", param_kind::fixed, chan_prev_days, "chan.bin is exported over the previous 3 trading days", "run_cpp.py prev_channel");
    // keys with no code behind them
    one("zzlf", "high", param_kind::unsupported, nan, "no upper size bound, only the lower one (low)", "families/zzlf.hpp");
    each("zzow", "ls", param_kind::no_reader, nan, "the engine does not implement ls", "families/zzko.hpp");
    each("zzxt", "ls", param_kind::no_reader, nan, "the engine does not implement ls", "families/zzxt.hpp");
    // zzhx: hlr and factor only enter output a; the engine produces zzhx.d alone, which uses neither
    one("zzhx", "hlr", param_kind::report_only, nan, "output a (the |RSI - EMA| Emas) is not produced, zzhx.d does not use it", "families/zzuc.hpp");
    one("zzhx", "factor", param_kind::report_only, nan, "output a (its scale) is not produced, zzhx.d does not use it", "families/zzuc.hpp");
    // loadCp: yesterday's state is always loaded, whatever the flag says
    const char* on = "yesterday's state is always loaded";
    each("zzgh", "loadCp", param_kind::always_on, nan, on, "families/zzgh.hpp");
    one("zzhx", "loadCp", param_kind::always_on, nan, on, "families/zzuc.hpp");
    one("zzmh", "loadCp", param_kind::always_on, nan, on, "families/zzxu_pm.hpp");
    one("zzxu", "loadCp", param_kind::always_on, nan, on, "families/zzxu_pm.hpp");
    one("zzzs", "loadCp", param_kind::always_on, nan, on, "families/zzrg.hpp");
    one("zzpk", "loadCp", param_kind::always_on, nan, on, "families/zzpk_pm.hpp");
    one("zzvx", "loadCp", param_kind::always_on, nan, on, "families/zzvx_pm.hpp");
    return t;
}

// 0, or the exit status (3) with every mismatch line in err. Under =warn the lines go to stderr and the result is 0.
inline int param_check(std::string& err) {
    const char* m = std::getenv("CRUCIBLE_PARAM_CHECK");
    const std::string mode = m ? m : "";
    if (mode == "off") return 0;
    const bool warn = mode == "warn";
    std::string lines, notes;
    int n_bad = 0;
    for (const auto& e : param_table()) {
        const std::string name = e.term + "." + e.key;
        const double v = rc(name.c_str());
        if (std::isnan(v)) continue;  // absent: nothing to compare
        bool bad = false;
        switch (e.kind) {
            case param_kind::fixed: bad = std::fabs(v - e.value) > 1e-9; break;
            case param_kind::unsupported: bad = v != 0; break;
            case param_kind::no_reader: bad = true; break;
            case param_kind::always_on: bad = v == 0; break;
            case param_kind::report_only: break;
        }
        if (bad) {
            lines += "param check: " + name + " is set to a value the engine does not implement (" + e.what + ", " + e.file + ")\n";
            ++n_bad;
        } else if (e.kind == param_kind::report_only) {
            notes += "param check: note: " + name + " is set and not read (" + e.what + ", " + e.file + ")\n";
        }
    }
    if (warn) {
        std::fputs((lines + notes).c_str(), stderr);
        return 0;
    }
    if (!n_bad) return 0;
    err = lines + "param check: " + std::to_string(n_bad) + " key(s) disagree with the engine; CRUCIBLE_PARAM_CHECK=warn runs anyway";
    return 3;
}

}  // namespace eng
