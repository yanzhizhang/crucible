// In-engine grading (engine --grade pm.bin --grade-out grade_<D>.tsv --grade-date D): every scored row is compared with
// PM's own input row as it is built, so no rows.bin / matrix parquet / Python pass is needed per round. The result is the
// same grade_<D>.tsv grade.py writes: PM rows LEFT JOIN engine rows on (sid, rint(src_epoch * 1e5)), many-to-many like the
// polars join; exact = bit-identical (float32(engine) when PM fed LightGBM float32), close within --grade-close of
// max(1, |PM|), max / median |diff| over finite pairs, Pearson / Spearman (average-rank ties) over the pairs where both are
// finite (engine value as graded: float32(engine) on a float32 capture).
// pm.bin (grade.py writes it next to its PM-side cache): "CRUPM001", n rows (u64), n cols (u32), float32 flag (u32), names
// length (u64), names (newline-joined), then per row: sid (i64), key (i64) = rint(src_epoch * 1e5), src_epoch (f64), values.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace eng {

struct inline_grader {
    std::uint64_t n = 0;
    std::uint32_t nc = 0;
    bool f32 = false;
    double close_tol = 1e-9;
    double base = 0;  // epoch seconds of 00:00 CST on the graded day
    std::vector<std::string> names;
    std::vector<std::int64_t> sid, key;
    std::vector<double> val;  // n * nc
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> at;  // (sid, key) hash -> PM rows

    struct col_acc {
        std::uint64_t exact = 0, close = 0, pm_nan_eng_fin = 0, pm_fin_eng_nan = 0, exact64 = 0;
    };
    struct acc {
        std::vector<col_acc> c;
        std::vector<std::uint8_t> hit;  // PM row matched by some engine row
        std::uint64_t pairs = 0;
        std::vector<std::uint32_t> pr;  // per matched pair: the PM row
        std::vector<double> pe;         // per matched pair: the nc engine values as graded (median / correlations at finish)
    };
    std::mutex mu;
    std::vector<std::unique_ptr<acc>> accs;

    static std::int64_t mix(std::int64_t s, std::int64_t k) { return k * 1000003 + s; }  // hash key; rows still compared exactly
    static double midnight_cst(int yyyymmdd) {  // days_from_civil (H. Hinnant), then 00:00 at UTC+8
        int y = yyyymmdd / 10000, m = yyyymmdd / 100 % 100, d = yyyymmdd % 100;
        y -= m <= 2;
        const int era = (y >= 0 ? y : y - 399) / 400;
        const int yoe = y - era * 400;
        const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        const long days = static_cast<long>(era) * 146097 + doe - 719468;
        return static_cast<double>(days) * 86400.0 - 8 * 3600.0;
    }

    void load(const char* path, const std::vector<std::string>& cols, int date, double tol) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error(std::string("cannot open ") + path);
        char magic[8];
        f.read(magic, 8);
        if (std::memcmp(magic, "CRUPM001", 8) != 0) throw std::runtime_error("bad pm.bin header");
        std::uint32_t flag = 0;
        std::uint64_t kl = 0;
        f.read(reinterpret_cast<char*>(&n), 8);
        f.read(reinterpret_cast<char*>(&nc), 4);
        f.read(reinterpret_cast<char*>(&flag), 4);
        f.read(reinterpret_cast<char*>(&kl), 8);
        std::string ks(kl, '\0');
        f.read(ks.data(), static_cast<std::streamsize>(kl));
        std::istringstream ss(ks);
        for (std::string x; std::getline(ss, x);) names.push_back(x);
        if (names.size() != nc) throw std::runtime_error("pm.bin name count");
        // --cols holds the engine keys after run_cpp's --alias mapping, pm.bin the featFile names: same order, same count
        if (names.size() != cols.size()) throw std::runtime_error("pm.bin column count differs from --cols (both: the featFile order)");
        f32 = flag != 0;
        close_tol = tol;
        base = midnight_cst(date);
        sid.resize(n);
        key.resize(n);
        val.resize(n * nc);
        std::vector<double> rec(3 + nc);
        for (std::uint64_t i = 0; i < n; ++i) {
            f.read(reinterpret_cast<char*>(rec.data()), static_cast<std::streamsize>(8 * rec.size()));
            if (!f) throw std::runtime_error("pm.bin truncated");
            std::memcpy(&sid[i], &rec[0], 8);
            std::memcpy(&key[i], &rec[1], 8);
            std::memcpy(&val[i * nc], &rec[3], 8 * nc);
            at[mix(sid[i], key[i])].push_back(static_cast<std::uint32_t>(i));
        }
        std::printf("grade: %llu PM rows x %u columns from %s (%s)\n", static_cast<unsigned long long>(n), nc, path,
                    f32 ? "float32 capture: exact = float32(engine) == PM" : "float64 capture");
    }

    acc& local() {  // one accumulator per thread, registered once
        thread_local acc* mine = nullptr;
        thread_local const inline_grader* owner = nullptr;
        if (!mine || owner != this) {
            auto a = std::make_unique<acc>();
            a->c.resize(nc);
            a->hit.assign(n, 0);
            mine = a.get();
            owner = this;
            std::lock_guard<std::mutex> g(mu);
            accs.push_back(std::move(a));
        }
        return *mine;
    }

    double graded(double e_dbl) const { return f32 ? static_cast<double>(static_cast<float>(e_dbl)) : e_dbl; }

    void one(col_acc& c, double p, double e_dbl) const {
        const double e = graded(e_dbl);
        const bool pn = std::isnan(p), en = std::isnan(e);
        const bool exact = p == e || (pn && en);
        const bool fin = std::isfinite(p) && std::isfinite(e);
        const double d = std::fabs(p - e);
        c.exact += exact;
        c.close += exact || (fin && d <= close_tol * std::max(1.0, std::fabs(p)));
        c.pm_nan_eng_fin += pn && std::isfinite(e);
        c.pm_fin_eng_nan += std::isfinite(p) && en;
        c.exact64 += p == e_dbl || (pn && std::isnan(e_dbl));
    }

    // One engine row (values in --cols order, NaN where the engine has no key); built[i] = the engine knows column i.
    void row(std::int64_t s_id, double s, const double* v, const std::vector<int>& col_at) {
        const double src = base + s;
        const auto k = static_cast<std::int64_t>(std::nearbyint(src * 1e5));
        auto it = at.find(mix(s_id, k));
        if (it == at.end()) return;
        acc& a = local();
        for (std::uint32_t r : it->second) {
            if (sid[r] != s_id || key[r] != k) continue;  // a hash collision, not a match
            a.hit[r] = 1;
            ++a.pairs;
            const double* p = &val[static_cast<std::size_t>(r) * nc];
            for (std::uint32_t c = 0; c < nc; ++c) one(a.c[c], p[c], v[c]);  // an unbuilt column is NaN: graded as grade.py does
            a.pr.push_back(r);
            for (std::uint32_t c = 0; c < nc; ++c) a.pe.push_back(graded(v[c]));
        }
    }

    static std::string f6(double x) {  // Python's f"{x:.6f}" (glibc would print a negative NaN as -nan)
        if (std::isnan(x)) return "nan";
        char b[64];
        std::snprintf(b, sizeof b, "%.6f", x);
        return b;
    }

    static double pearson(const std::vector<double>& x, const std::vector<double>& y) {  // two-pass; NaN below 2 pairs or on zero variance
        const std::size_t n = x.size();
        if (n < 2) return std::nan("");
        double mx = 0, my = 0;
        for (std::size_t i = 0; i < n; ++i) mx += x[i], my += y[i];
        mx /= static_cast<double>(n), my /= static_cast<double>(n);
        double sxy = 0, sxx = 0, syy = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const double dx = x[i] - mx, dy = y[i] - my;
            sxy += dx * dy, sxx += dx * dx, syy += dy * dy;
        }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt(sxx * syy) : std::nan("");
    }

    static std::vector<double> ranks(const std::vector<double>& x) {  // 1-based, ties get their average rank
        const std::size_t n = x.size();
        std::vector<std::size_t> o(n);
        for (std::size_t i = 0; i < n; ++i) o[i] = i;
        std::stable_sort(o.begin(), o.end(), [&](std::size_t a, std::size_t b) { return x[a] < x[b]; });
        std::vector<double> r(n);
        for (std::size_t i = 0; i < n;) {
            std::size_t j = i + 1;
            while (j < n && x[o[j]] == x[o[i]]) ++j;
            const double avg = (static_cast<double>(i) + static_cast<double>(j) + 1.0) / 2.0;
            for (std::size_t k = i; k < j; ++k) r[o[k]] = avg;
            i = j;
        }
        return r;
    }

    static std::string g3(double x) {  // Python's f"{x:.3g}" for the values that occur here
        if (std::isnan(x)) return "nan";
        if (std::isinf(x)) return x > 0 ? "inf" : "-inf";
        char b[64];
        std::snprintf(b, sizeof b, "%.3g", x);
        return b;
    }

    void finish(const char* out_path, const std::vector<int>& col_at) {
        std::vector<std::uint8_t> hit(n, 0);
        std::uint64_t pairs = 0;
        for (auto& a : accs) {
            pairs += a->pairs;
            for (std::uint64_t i = 0; i < n; ++i) hit[i] |= a->hit[i];
        }
        std::uint64_t unmatched = 0;
        for (std::uint64_t i = 0; i < n; ++i) unmatched += !hit[i];
        const std::uint64_t rows = pairs + unmatched;  // the left join's height
        // every matched pair in PM row order (the left join's order; ties by thread, which only reorders float sums)
        struct ref { std::uint32_t r, a; std::uint64_t k; };
        std::vector<ref> ord;
        ord.reserve(pairs);
        for (std::uint32_t ai = 0; ai < accs.size(); ++ai)
            for (std::uint64_t k = 0; k < accs[ai]->pr.size(); ++k) ord.push_back({accs[ai]->pr[k], ai, k});
        std::stable_sort(ord.begin(), ord.end(), [](const ref& x, const ref& y) { return x.r < y.r; });
        std::FILE* f = std::fopen(out_path, "w");
        if (!f) throw std::runtime_error(std::string("cannot write ") + out_path);
        std::fprintf(f, "col\tname\tgrade\tn\texact_share\tclose_share\tmax_abs\tmed_abs\tpm_nan_eng_finite\tpm_finite_eng_nan\texact_f64"
                        "\tpearson\tspearman\n");
        std::uint64_t n_exact = 0, n_close = 0, n_diff = 0, n_nb = 0;
        std::vector<double> xp, xe, d;
        for (std::uint32_t c = 0; c < nc; ++c) {
            n_nb += col_at[c] < 0;  // the matrix always holds every column (NaN when unbuilt), so grade.py grades it too
            col_acc t;
            for (auto& a : accs) {
                const col_acc& x = a->c[c];
                t.exact += x.exact, t.close += x.close, t.pm_nan_eng_fin += x.pm_nan_eng_fin, t.pm_fin_eng_nan += x.pm_fin_eng_nan;
                t.exact64 += x.exact64;
            }
            for (std::uint64_t i = 0; i < n; ++i)  // PM rows no engine row matched: engine value null (NaN)
                if (!hit[i]) one(t, val[i * nc + c], std::nan(""));
            xp.clear(), xe.clear(), d.clear();  // the finite pairs (an unmatched row's engine side is NaN: never one)
            for (const ref& q : ord) {
                const double p = val[static_cast<std::size_t>(q.r) * nc + c], e = accs[q.a]->pe[q.k * nc + c];
                if (std::isfinite(p) && std::isfinite(e)) xp.push_back(p), xe.push_back(e), d.push_back(std::fabs(p - e));
            }
            double mx = std::nan(""), med = std::nan("");
            if (!d.empty()) {
                mx = *std::max_element(d.begin(), d.end());
                auto kth = [&](std::size_t k) {
                    std::nth_element(d.begin(), d.begin() + static_cast<std::ptrdiff_t>(k), d.end());
                    return d[k];
                };
                const std::size_t m = d.size();
                med = m % 2 ? kth(m / 2) : (kth(m / 2 - 1) + kth(m / 2)) / 2.0;
            }
            const double pr = pearson(xp, xe), sr = pearson(ranks(xp), ranks(xe));
            const double ex = rows ? static_cast<double>(t.exact) / static_cast<double>(rows) : std::nan("");
            const double cl = rows ? static_cast<double>(t.close) / static_cast<double>(rows) : std::nan("");
            const char* gr = ex == 1.0 ? "exact" : cl == 1.0 ? "close" : "differs";
            (ex == 1.0 ? n_exact : cl == 1.0 ? n_close : n_diff)++;
            std::fprintf(f, "Column_%u\t%s\t%s\t%llu\t%.6f\t%.6f\t%s\t%s\t%llu\t%llu\t%.6f\t%s\t%s\n", c, names[c].c_str(), gr,
                         static_cast<unsigned long long>(rows), ex, cl, g3(mx).c_str(), g3(med).c_str(),
                         static_cast<unsigned long long>(t.pm_nan_eng_fin), static_cast<unsigned long long>(t.pm_fin_eng_nan),
                         rows ? static_cast<double>(t.exact64) / static_cast<double>(rows) : std::nan(""), f6(pr).c_str(), f6(sr).c_str());
        }
        std::fclose(f);
        std::printf("grade: %llu PM rows, %llu matched by an engine row; joined %llu -> %s\n", static_cast<unsigned long long>(n),
                    static_cast<unsigned long long>(n - unmatched), static_cast<unsigned long long>(rows), out_path);
        std::printf("grade: exact %llu, close %llu, differs %llu (%llu of them not built by the engine)\n", static_cast<unsigned long long>(n_exact),
                    static_cast<unsigned long long>(n_close), static_cast<unsigned long long>(n_diff), static_cast<unsigned long long>(n_nb));
    }
};

}  // namespace eng
