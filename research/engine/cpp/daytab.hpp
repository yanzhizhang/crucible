// Prior-day time tables (PM's hstats samplerS cubes: x[S, I, V], I = local 'HH:MM:SS' labels), loaded once from tab.bin
// (research/engine/sod.py) and read per stock at the current time: the LAST row whose label <= now (a repeated label
// resolves to its later copy), row 0 before the first label (PM's 0x136170, mode 0). A stock not in the file reads NaN.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace eng {

struct day_table {
    std::string name;
    std::vector<double> lab;  // label seconds of day, file order
    std::vector<std::string> fields;
    std::unordered_map<std::int32_t, std::vector<double>> v;  // sid -> x[row][field]
    // PM's lookup by name: an exact label match (0x8cb60, unordered_map<string, int>::find). Values are doubles, as PM's
    // loader keeps them (NcVar::getVar(double*)).
    int field(const std::string& f) const {
        for (std::size_t i = 0; i < fields.size(); ++i)
            if (fields[i] == f) return static_cast<int>(i);
        return -1;
    }
    // probe CRUCIBLE_TAB_AHEAD=<name>[,<name>...]: read the row AFTER the last label <= now (capped at the last row; row 0 before the
    // first label stays). Grade P (ZZPP lvlId 0 = cbrt(ZZQI)): every PM value equals the engine's 0..60 s later (lag quantiles
    // 3 / 15 / 30 / 45 / 60 s on a one-minute table), i.e. PM reads the next minute's row.
    // probe CRUCIBLE_TAB_CEIL=<name>[,...]: the FIRST label >= now (end-labelled bars: the bar that contains now; the last row
    // after the last label). Differs from AHEAD only when now equals a label exactly.
    static std::string env_list(const char* var) {
        const char* x = std::getenv(var);
        return x ? std::string(",") + x + "," : std::string();
    }
    static bool listed(const std::string& l, const std::string& nm) {
        return !l.empty() && l.find("," + nm + ",") != std::string::npos;
    }
    bool ahead() const { static const std::string l = env_list("CRUCIBLE_TAB_AHEAD"); return listed(l, name); }
    // Default seek by the table's own label convention (grade U, 1202): a table whose first label is after the 09:30:00 open is
    // END-labelled (ZZQI / ZZVC / ZZHL / ZZGW / ZZUG 09:31.., ZZAC 09:35..) and PM reads the bar containing now = the first
    // label > now; START-labelled tables (ZZAL / ZZTS / ZZWA / ZZXC / ZZMS, first label 09:30) keep the last label <= now.
    // CRUCIBLE_TAB_CEIL / CRUCIBLE_TAB_FLOOR=<name>[,...] force either seek for a probe.
    bool end_labelled() const { return lab.size() > 1 && lab.front() > 34200.0; }
    bool ceil_() const {
        static const std::string c = env_list("CRUCIBLE_TAB_CEIL"), f = env_list("CRUCIBLE_TAB_FLOOR");
        return listed(c, name) || (end_labelled() && !listed(f, name));
    }
    std::size_t row_at(double now) const {
        if (ceil_()) {
            // the first label STRICTLY after now: a record stamped exactly on a label already reads the next bar (PM's
            // cursor is the last label <= now and the row read is the one after it). With >= a snapshot at ..:00.000 took
            // the label's own row and one wrong cell stayed in an Ema for the rest of the day (zzuc 002384 at 09:46:00.000,
            // zzfq 002422 at 09:37:00.000; exact until that row, wrong after). CRUCIBLE_TAB_GE=<name>[,...] restores >=.
            static const std::string ge = env_list("CRUCIBLE_TAB_GE");
            const auto it = listed(ge, name) ? std::lower_bound(lab.begin(), lab.end(), now) : std::upper_bound(lab.begin(), lab.end(), now);
            return it == lab.end() ? lab.size() - 1 : static_cast<std::size_t>(it - lab.begin());
        }
        const auto it = std::upper_bound(lab.begin(), lab.end(), now);  // labels ascend (a repeat stays adjacent)
        if (it == lab.begin()) return 0;
        const auto r = static_cast<std::size_t>(it - lab.begin() - 1);
        return ahead() && r + 1 < lab.size() ? r + 1 : r;
    }
    double at_row(std::int32_t sid, int f, long row) const {  // by row index (minute tables: row = minute from 09:15)
        const auto it = v.find(sid);
        if (f < 0 || row < 0 || it == v.end() || static_cast<std::size_t>(row) >= lab.size()) return std::nan("");
        return it->second[static_cast<std::size_t>(row) * fields.size() + static_cast<std::size_t>(f)];
    }
    double at(std::int32_t sid, int f, double now) const {
        const auto it = v.find(sid);
        if (f < 0 || it == v.end() || lab.empty()) return std::nan("");
        return it->second[row_at(now) * fields.size() + static_cast<std::size_t>(f)];
    }
};

// Yesterday's carried values (run_cpp --prev -> seed.bin): one global key list, a vector per stock.
inline std::vector<std::string>& seed_keys() {
    static std::vector<std::string> k;
    return k;
}
inline const std::unordered_map<std::string, std::size_t>& seed_index() {  // built on first use, after seed.bin is read
    static const std::unordered_map<std::string, std::size_t> m = [] {
        std::unordered_map<std::string, std::size_t> o;
        for (std::size_t i = 0; i < seed_keys().size(); ++i) o.emplace(seed_keys()[i], i);
        return o;
    }();
    return m;
}
inline double seed_of(const std::vector<double>* row, const std::string& key) {
    if (!row) return std::nan("");
    const auto it = seed_index().find(key);
    return it == seed_index().end() ? std::nan("") : (*row)[it->second];
}

// Start-of-day constants (sod.bin): the key list, set once by main before any stock runs; values per stock on the tape.
inline std::vector<std::string>& sod_key_list() {
    static std::vector<std::string> k;
    return k;
}
inline int sod_index(const std::string& key) {
    const auto& k = sod_key_list();
    for (std::size_t i = 0; i < k.size(); ++i)
        if (k[i] == key) return static_cast<int>(i);
    return -1;
}

inline std::vector<day_table>& tables_mut() {
    static std::vector<day_table> t;
    return t;
}
inline const std::vector<day_table>& tables() { return tables_mut(); }
inline const day_table* find_table(const std::string& name) {
    for (const auto& t : tables())
        if (t.name == name) return &t;
    return nullptr;
}

}  // namespace eng
