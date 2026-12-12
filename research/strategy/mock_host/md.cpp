#include "md.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace mock_host {

void set_symbol(char (&dst)[16], const std::string& s) noexcept {
  std::memset(dst, 0, sizeof(dst));
  std::memcpy(dst, s.data(), std::min<std::size_t>(s.size(), sizeof(dst) - 1));
}

std::string symbol_of(const char (&src)[16]) { return std::string(src, ::strnlen(src, sizeof(src))); }

namespace {

template <class R>
int64_t key_of(const R& r) noexcept;
template <>
int64_t key_of<md_record>(const md_record& r) noexcept {
  return md_time(r);
}
template <>
int64_t key_of<sig_record>(const sig_record& r) noexcept {
  return r.recv_ns;
}

template <class R>
void write_file(const std::string& path, const char (&magic)[4], const std::vector<R>& v) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) throw std::runtime_error("cannot write " + path);
  file_header h{};
  std::memcpy(h.magic, magic, 4);
  h.version = format_version;
  h.record_size = sizeof(R);
  const bool ok = std::fwrite(&h, sizeof(h), 1, f) == 1 &&
                  (v.empty() || std::fwrite(v.data(), sizeof(R), v.size(), f) == v.size());
  std::fclose(f);
  if (!ok) throw std::runtime_error("short write to " + path);
}

// splitmix64: the only randomness in the synthetic day
struct rng {
  uint64_t s;
  uint64_t next() noexcept {
    uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
  }
  double uniform() noexcept { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
  int64_t below(int64_t n) noexcept { return static_cast<int64_t>(next() % static_cast<uint64_t>(n)); }
};

// days since 1970-01-01 of a civil date (Howard Hinnant's algorithm)
int64_t days_from_civil(int64_t y, int64_t m, int64_t d) noexcept {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

}  // namespace

template <class R>
file_reader<R>::file_reader(const std::string& path, const char (&magic)[4]) : path_(path) {
  f_ = std::fopen(path.c_str(), "rb");
  if (!f_) throw std::runtime_error("cannot open " + path);
  file_header h{};
  if (std::fread(&h, sizeof(h), 1, f_) != 1 || std::memcmp(h.magic, magic, 4) != 0)
    throw std::runtime_error(path + ": not a mock_host file of this kind (bad magic)");
  if (h.version != format_version || h.record_size != sizeof(R))
    throw std::runtime_error(path + ": version " + std::to_string(h.version) + " record size " +
                             std::to_string(h.record_size) + ", expected " + std::to_string(format_version) + " / " +
                             std::to_string(sizeof(R)));
}

template <class R>
file_reader<R>::~file_reader() {
  if (f_) std::fclose(f_);
}

template <class R>
bool file_reader<R>::read(R& out) {
  if (std::fread(&out, sizeof(R), 1, f_) != 1) return false;
  const int64_t k = key_of(out);
  if (k < last_) throw std::runtime_error(path_ + ": records not sorted by time (" + std::to_string(k) + " after " +
                                          std::to_string(last_) + ")");
  last_ = k;
  return true;
}

template class file_reader<md_record>;
template class file_reader<sig_record>;

void write_md_file(const std::string& path, const std::vector<md_record>& v) { write_file(path, md_magic, v); }
void write_sig_file(const std::string& path, const std::vector<sig_record>& v) { write_file(path, sig_magic, v); }

int64_t beijing_epoch_ns(const std::string& yyyymmdd, int64_t hhmmss, int64_t ms) {
  if (yyyymmdd.size() != 8) throw std::runtime_error("date must be YYYYMMDD: " + yyyymmdd);
  const int64_t y = std::stoll(yyyymmdd.substr(0, 4)), m = std::stoll(yyyymmdd.substr(4, 2)),
                d = std::stoll(yyyymmdd.substr(6, 2));
  const int64_t sec = days_from_civil(y, m, d) * 86400 + (hhmmss / 10000) * 3600 + ((hhmmss / 100) % 100) * 60 +
                      hhmmss % 100 - 8 * 3600;
  return sec * 1'000'000'000 + ms * 1'000'000;
}

void synthetic_day(const synthetic_config& c, std::vector<md_record>& md, std::vector<sig_record>& sig) {
  md.clear();
  sig.clear();
  const std::size_t n = c.symbols.size();
  if (n == 0 || c.interval_ms <= 0) return;
  rng r{c.seed};
  struct sym_state {
    int64_t px;        // bid1 in ticks of 0.01
    int64_t pre;       // pre_close in ticks
    int64_t vol = 0;
    double amount = 0;
    int64_t open = 0, high = 0, low = 0;
    int next_step = 0; // the step the next snapshot will take (the signal leans toward it)
  };
  std::vector<sym_state> st(n);
  for (std::size_t k = 0; k < n; ++k) {
    const double p0 = k < c.start_px.size() ? c.start_px[k] : 10.0;
    st[k].pre = std::llround(p0 * 100.0);
    st[k].px = st[k].pre;
    st[k].next_step = static_cast<int>(r.below(3)) - 1;
  }
  const int64_t ns_ms = 1'000'000;
  const int64_t t0 = beijing_epoch_ns(c.date, c.start_hhmmss), t1 = beijing_epoch_ns(c.date, c.end_hhmmss);
  const int64_t lunch0 = beijing_epoch_ns(c.date, 113000), lunch1 = beijing_epoch_ns(c.date, 130000);
  const int64_t step_ns = c.interval_ms * ns_ms;
  for (int64_t t = t0; t < t1; t += step_ns) {
    if (c.lunch_break && t >= lunch0 && t < lunch1) continue;
    for (std::size_t k = 0; k < n; ++k) {
      sym_state& s = st[k];
      const int64_t exch = t + static_cast<int64_t>(k) * step_ns / static_cast<int64_t>(n);
      const int64_t up = c.limit_pct > 0 ? std::llround(static_cast<double>(s.pre) * (1.0 + c.limit_pct)) : 0;
      const int64_t dn = c.limit_pct > 0 ? std::llround(static_cast<double>(s.pre) * (1.0 - c.limit_pct)) : 0;
      s.px += s.next_step;
      const int64_t spread = 1 + r.below(2);
      if (up > 0) s.px = std::min(s.px, up - spread);
      if (dn > 0) s.px = std::max(s.px, dn);
      s.next_step = static_cast<int>(r.below(3)) - 1;
      const int64_t dvol = 100 * (1 + r.below(2 * c.touch_qty_lots));
      const int64_t last = r.below(2) ? s.px : s.px + spread;
      s.vol += dvol;
      s.amount += static_cast<double>(dvol) * static_cast<double>(last) / 100.0;
      if (s.open == 0) s.open = s.high = s.low = last;
      s.high = std::max(s.high, last);
      s.low = std::min(s.low, last);

      md_record m{};
      m.exch_ns = exch;
      m.local_ns = exch + c.local_lag_us * 1000;
      set_symbol(m.symbol, c.symbols[k]);
      m.last = static_cast<double>(last) / 100.0;
      m.pre_close = static_cast<double>(s.pre) / 100.0;
      m.up_limit = static_cast<double>(up) / 100.0;
      m.down_limit = static_cast<double>(dn) / 100.0;
      m.open = static_cast<double>(s.open) / 100.0;
      m.high = static_cast<double>(s.high) / 100.0;
      m.low = static_cast<double>(s.low) / 100.0;
      m.amount = s.amount;
      m.volume = s.vol;
      for (int l = 0; l < levels; ++l) {
        m.bid_px[l] = static_cast<double>(s.px - l) / 100.0;
        m.ask_px[l] = static_cast<double>(s.px + spread + l) / 100.0;
        m.bid_qty[l] = 100 * (1 + r.below(2 * c.touch_qty_lots));
        m.ask_qty[l] = 100 * (1 + r.below(2 * c.touch_qty_lots));
      }
      md.push_back(m);

      if (r.uniform() < c.signal_prob) {
        sig_record g{};
        g.md_ts_ns = m.exch_ns;
        g.md_recv_ts_ns = m.local_ns;
        g.recv_ns = m.local_ns + c.signal_lag_us * 1000;
        set_symbol(g.symbol, c.symbols[k]);
        g.prediction = c.alpha_scale * (static_cast<double>(s.next_step) + (r.uniform() - 0.5));
        set_symbol(g.name, c.signal_name);
        sig.push_back(g);
      }
    }
  }
  std::stable_sort(md.begin(), md.end(), [](const md_record& a, const md_record& b) { return md_time(a) < md_time(b); });
  std::stable_sort(sig.begin(), sig.end(), [](const sig_record& a, const sig_record& b) { return a.recv_ns < b.recv_ns; });
}

}  // namespace mock_host
