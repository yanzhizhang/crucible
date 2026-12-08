// Variants: several parameter sets of one family in ONE engine run (a sweep costs one pass over the day, not one per value).
//   CRUCIBLE_VARIANTS="zzlf@m200:CRUCIBLE_ZZLF_MULT=200,CRUCIBLE_ZZLF_ABS=1;zzlf@lr1:CRUCIBLE_ZZLF_ABS=0,CRUCIBLE_ZZLF_MULT=1"
// adds, per entry, one more instance of the family named before '@', constructed with those knobs overriding the env; its
// columns are the family's out_names() suffixed "@<tag>" (zzlf@m200), appended after every other key and written to the
// matrix after the model columns. grade.py grades "<col>@<tag>" against PM's <col>. The base instance is untouched.
// A family can run as variants when (1) it reads every knob through knob() in its constructor into members (a function-level
// static would freeze the first instance's value for all of them) and (2) it has a variant_name<F> specialisation below.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "base.hpp"

namespace eng {

// the knobs of the instance being constructed (variants<F> sets it around each construction; thread-local: stocks are built
// on the worker threads)
inline thread_local const std::map<std::string, std::string>* g_knob_over = nullptr;

// a knob's value: the variant's override while one is being constructed, else the environment (nullptr = unset)
inline const char* knob(const char* k) {
    if (g_knob_over)
        if (auto it = g_knob_over->find(k); it != g_knob_over->end()) return it->second.c_str();
    return std::getenv(k);
}

// Improvements over PM's behaviour (docs/specs/PM_QUIRKS.md): CRUCIBLE_IMPROVE=<name,name,...> or "all" switches the named
// treatments on. Unset = PM's behaviour everywhere, the reproduction. Read through knob(), so an improved instance can run
// as a variant next to the reproduction in one pass (CRUCIBLE_VARIANTS="zzal@imp:CRUCIBLE_IMPROVE=zzal_one_side"). Call it
// from a constructor and keep the answer in a member. The names are listed in PM_QUIRKS.md, column "Switch".
inline bool improve(const char* name) {
    const char* e = knob("CRUCIBLE_IMPROVE");
    if (!e || !*e) return false;
    const std::string v = std::string(",") + e + ",", n = std::string(",") + name + ",";
    return v.find(",all,") != std::string::npos || v.find(n) != std::string::npos;
}

// Push trace for the diff against PM's runtime probes (research/pm_daily/pmtrace.c): CRUCIBLE_TRACE_OUT=<file> and
// CRUCIBLE_TRACE_SIDS=<sid,sid,...> write one line per Ema push of the traced families: "<family> <tag> <sid> <t> <x>",
// t = the clock handed to the Ema, x = the pushed value, both with 17 significant digits. Off (no cost beyond one branch)
// when the env is unset.
struct push_trace {
    std::FILE* f = nullptr;
    std::vector<std::int32_t> sids;
    push_trace() {
        const char* o = std::getenv("CRUCIBLE_TRACE_OUT");
        const char* s = std::getenv("CRUCIBLE_TRACE_SIDS");
        if (!o || !s) return;
        for (const auto& x : split_on_c(s, ',')) sids.push_back(static_cast<std::int32_t>(std::atol(x.c_str())));
        f = std::fopen(o, "w");
    }
    static std::vector<std::string> split_on_c(const std::string& s, char c) {
        std::vector<std::string> o;
        std::size_t a = 0;
        for (std::size_t b; (b = s.find(c, a)) != std::string::npos; a = b + 1) o.push_back(s.substr(a, b - a));
        o.push_back(s.substr(a));
        return o;
    }
    void operator()(const char* fam, const char* tag, std::int32_t sid, double t, double x) const {
        if (!f) return;
        for (std::int32_t k : sids)
            if (k == sid) {
                std::fprintf(f, "%s %s %d %.17g %.17g\n", fam, tag, sid, t, x);
                return;
            }
    }
    // a row of named internals: "<family> <tag> <sid> v0 v1 ..." (the order of the values is given at the call site)
    void row(const char* fam, const char* tag, std::int32_t sid, std::initializer_list<double> v) const {
        if (!f) return;
        bool hit = false;
        for (std::int32_t k : sids) hit = hit || k == sid;
        if (!hit) return;
        std::string s = std::string(fam) + " " + tag + " " + std::to_string(sid);
        char buf[40];
        for (double x : v) {
            std::snprintf(buf, sizeof buf, " %.17g", x);
            s += buf;
        }
        s += '\n';
        std::fwrite(s.data(), 1, s.size(), f);
    }
};
// Candidate CRUCIBLE_ONE_SIDE=1 (603893 1208, PM's rows across the moment the ask side empties at limit-up): PM keeps
// a..d at the values of the last row that had both sides -- nothing is pushed and the depth price stays. The engine
// pushed P and wrote 0. Shared by zzhk.d (same freeze) and zzal.f (PM's inf is not zeroed).
// = 1: zzro pushes nothing while one side is empty and keeps P and D of the last two-sided snapshot (equal to PM on every
// row of the 603893 locks of 1204 and 1208, but zzro.b / zzro2.b lose rows AFTER the 1204 lock ends). = 2: zzro's pushes
// go on as without the knob and only its six OUTPUTS are held at the last two-sided row's values. The other families'
// treatment is the same under both.
inline int one_side_mode() {
    static const int v = [] { const char* e = std::getenv("CRUCIBLE_ONE_SIDE"); return e && *e == '1' ? 1 : e && *e == '2' ? 2 : 0; }();
    return v;
}
inline bool one_side_pm() { return one_side_mode() != 0; }

inline const push_trace& ptrace_() {
    static const push_trace p;
    return p;
}

struct variant_spec {
    std::string fam, tag;
    std::map<std::string, std::string> kv;
};

inline std::vector<std::string> split_on(const std::string& s, char c) {
    std::vector<std::string> o;
    std::size_t a = 0;
    for (std::size_t b; (b = s.find(c, a)) != std::string::npos; a = b + 1) o.push_back(s.substr(a, b - a));
    o.push_back(s.substr(a));
    return o;
}

// K=V pairs split at a comma that starts a new NAME= (as grade_par.sh), so a value may hold commas: CRUCIBLE_ZZSO=ge,mid
inline std::vector<std::string> split_pairs(const std::string& s) {
    std::vector<std::string> o;
    std::size_t a = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != ',') continue;
        std::size_t j = i + 1;
        if (j >= s.size() || !(s[j] >= 'A' && s[j] <= 'Z')) continue;
        while (j < s.size() && ((s[j] >= 'A' && s[j] <= 'Z') || (s[j] >= '0' && s[j] <= '9') || s[j] == '_')) ++j;
        if (j < s.size() && s[j] == '=') o.push_back(s.substr(a, i - a)), a = i + 1;
    }
    o.push_back(s.substr(a));
    return o;
}

// CRUCIBLE_VARIANTS, parsed once; a malformed entry is an error, not a skipped variant
inline const std::vector<variant_spec>& variant_specs() {
    static const std::vector<variant_spec> v = [] {
        std::vector<variant_spec> o;
        const char* e = std::getenv("CRUCIBLE_VARIANTS");
        if (!e || !*e) return o;
        for (const auto& ent : split_on(e, ';')) {
            if (ent.empty()) continue;
            const auto at = ent.find('@'), co = ent.find(':');
            if (at == std::string::npos || co == std::string::npos || co < at)
                throw std::runtime_error("CRUCIBLE_VARIANTS: entry '" + ent + "' is not fam@tag:K=V[,K=V]");
            variant_spec s{ent.substr(0, at), ent.substr(at + 1, co - at - 1), {}};
            for (const auto& kv : split_pairs(ent.substr(co + 1))) {
                const auto eq = kv.find('=');
                if (eq == std::string::npos) throw std::runtime_error("CRUCIBLE_VARIANTS: '" + kv + "' is not K=V");
                s.kv[kv.substr(0, eq)] = kv.substr(eq + 1);
            }
            for (const auto& p : o)
                if (p.fam == s.fam && p.tag == s.tag) throw std::runtime_error("CRUCIBLE_VARIANTS: duplicate " + s.fam + "@" + s.tag);
            o.push_back(std::move(s));
        }
        return o;
    }();
    return v;
}

template <class F>
struct variant_name;  // static constexpr const char* v = the family's name in CRUCIBLE_VARIANTS

template <class F>
struct variants : family {
    std::vector<F> v;
    variants() {
        for (const auto& s : variant_specs()) {
            if (s.fam != variant_name<F>::v) continue;
            g_knob_over = &s.kv;
            try {
                v.emplace_back();
            } catch (...) {
                g_knob_over = nullptr;
                throw;
            }
            g_knob_over = nullptr;
        }
    }
    static std::vector<std::string> out_names() {
        std::vector<std::string> o;
        for (const auto& s : variant_specs())
            if (s.fam == variant_name<F>::v)
                for (const auto& n : F::out_names()) o.push_back(n + "@" + s.tag);
        return o;
    }
    void on_snap(const tape& tp, double t, double s, double lsod, double amount) {
        for (auto& f : v) f.on_snap(tp, t, s, lsod, amount);
    }
    void on_trade(const tape& tp, double t, double s, double amt, double side) {
        for (auto& f : v) f.on_trade(tp, t, s, amt, side);
    }
    void on_order(const tape& tp, double t, double s, double price, double vol, double side) {
        for (auto& f : v) f.on_order(tp, t, s, price, vol, side);
    }
    void on_index(const tape& tp, double t, double s, double level) {
        for (auto& f : v) f.on_index(tp, t, s, level);
    }
    void on_cancel(const tape& tp, double t, double s, double vol, double side) {
        for (auto& f : v) f.on_cancel(tp, t, s, vol, side);
    }
    double* outputs(double* o, const tape& tp, double t) const {
        for (const auto& f : v) {
            if constexpr (requires { f.outputs(o, tp, t); }) o = f.outputs(o, tp, t);
            else o = f.outputs(o, t);
        }
        return o;
    }
};

}  // namespace eng
