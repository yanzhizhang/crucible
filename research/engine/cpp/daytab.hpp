// Prior-day time tables (PM's hstats samplerS cubes: x[S, I, V], I = local 'HH:MM:SS' labels), loaded once from tab.bin
// (research/engine/sod.py) and read per stock at the current time: the LAST row whose label <= now (a repeated label
// resolves to its later copy), row 0 before the first label (PM's 0x136170, mode 0). A stock not in the file reads NaN.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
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
    // Seek by the table's own label convention (grade U, 1202): a table whose first label is after the 09:30:00 open is
    // END-labelled (ZZQI / ZZVC / ZZHL / ZZGW / ZZUG 09:31.., ZZAC 09:35..) and PM reads the bar containing now = the first
    // label >= now (a strict > gave the same rows on 1203 / 1204); START-labelled tables (ZZAL / ZZTS / ZZWA / ZZXC / ZZMS,
    // first label 09:30) keep the last label <= now.
    bool end_labelled() const { return lab.size() > 1 && lab.front() > 34200.0; }
    std::size_t row_at(double now) const {
        if (end_labelled()) {
            const auto it = std::lower_bound(lab.begin(), lab.end(), now);
            return it == lab.end() ? lab.size() - 1 : static_cast<std::size_t>(it - lab.begin());
        }
        const auto it = std::upper_bound(lab.begin(), lab.end(), now);  // labels ascend (a repeat stays adjacent)
        if (it == lab.begin()) return 0;
        return static_cast<std::size_t>(it - lab.begin() - 1);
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

// Slot 7 seeks the prior-day tables of zzwa, zzal, zzxc, zzqo and zzts on the row's EXCHANGE second (as zzie's ZZQI seek); an SH
// snapshot stamped xx:x4:59 arrives after the 5-minute edge in local time (601916 1209 09:34:59, 601698 1207 09:39:59, 601225
// 1208 09:59:59 exact). Graded 7 days (relay, 2026-12-12): each of the five better alone, no column worse, golden4 0 dropped
// and 40 newly exact. zzdw, zzhi, zzfq stay on the local second (exch breaks them on ~41.6k-850k rows a day); zzuc too (.39).
// CRUCIBLE_TABSEEK=local: every family on the local second (the old rule); =exch:fam,... (or :all) replaces the list (probe).
inline double tab_seek(const char* fam, double local_s, double exch_s) {
    static const std::vector<std::string> fams = [] {
        std::vector<std::string> o;
        const char* e = std::getenv("CRUCIBLE_TABSEEK");
        if (e && std::string(e) == "local") return o;
        const char* c = e && std::string(e).rfind("exch", 0) == 0 ? std::strchr(e, ':') : nullptr;
        std::string list = c ? std::string(c + 1) : std::string("zzwa,zzal,zzxc,zzqo,zzts");
        if (list == "all") list = "zzwa,zzal,zzxc,zzdw,zzqo,zzhi,zzfq,zzts";  // every slot-7 table seek but zzuc (exch refuted there)
        for (std::size_t a = 0, b; a <= list.size(); a = b + 1) {
            b = list.find(',', a);
            if (b == std::string::npos) b = list.size();
            if (b > a) o.push_back(list.substr(a, b - a));
        }
        return o;
    }();
    for (const auto& f : fams)
        if (f == fam) return exch_s;
    return local_s;
}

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
