// Market-data and alpha-signal input of the mock host: two fixed-size record types, their file format, the reader
// interface the host consumes, and a deterministic synthetic generator for tests.
//
// File format (both kinds): a 16-byte header {magic[4], version u32, record_size u32, reserved u32} then records,
// little-endian, each file sorted by its own time key (md: local_ns, signals: recv_ns). lake_to_md.py writes the same
// layout from tickaudit's lake; the numpy dtypes there mirror these structs field for field.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mock_host {

inline constexpr uint32_t format_version = 1;
inline constexpr char md_magic[4] = {'C', 'M', 'H', 'D'};
inline constexpr char sig_magic[4] = {'C', 'M', 'H', 'S'};
inline constexpr int levels = 10;

struct file_header {
  char magic[4];
  uint32_t version;
  uint32_t record_size;
  uint32_t reserved;
};
static_assert(sizeof(file_header) == 16);

// One 10-level snapshot. Prices in yuan, quantities in shares, times epoch ns (UTC). up/down_limit 0 = no band.
struct md_record {
  int64_t local_ns;  // our receive time (lake localNs; the exchange time when the source has none)
  int64_t exch_ns;   // exchange time
  char symbol[16];   // "600000.SH" / "000001.SZ", NUL-padded
  double last;
  double pre_close;
  double up_limit;
  double down_limit;
  double open;
  double high;
  double low;
  double amount;     // cumulative turnover, yuan
  int64_t volume;    // cumulative volume, shares
  double bid_px[levels];
  double ask_px[levels];
  int64_t bid_qty[levels];
  int64_t ask_qty[levels];
};
static_assert(sizeof(md_record) == 424);

// One alpha signal, built as chrono's signal_source hands it to a plugin (chrono::signal).
struct sig_record {
  int64_t recv_ns;        // when the host delivers it (chrono: signal::recv_ts_ns)
  int64_t md_ts_ns;       // exchange time of the book the alpha was built on
  int64_t md_recv_ts_ns;  // receive time of that book (run_s pm pairs it with the book's local_ts)
  char symbol[16];
  double prediction;      // decimal return, + buy / - sell
  char name[16];          // signal name, NUL-padded
};
static_assert(sizeof(sig_record) == 64);

// Time key the host orders md by: local time, the exchange time when there is none.
inline int64_t md_time(const md_record& r) noexcept { return r.local_ns != 0 ? r.local_ns : r.exch_ns; }

void set_symbol(char (&dst)[16], const std::string& s) noexcept;
std::string symbol_of(const char (&src)[16]);

class md_source {
 public:
  virtual ~md_source() = default;
  virtual bool next(md_record& out) = 0;
};

class sig_source {
 public:
  virtual ~sig_source() = default;
  virtual bool next(sig_record& out) = 0;
};

// In-memory sources (tests, synthetic runs).
class vector_md_source final : public md_source {
 public:
  explicit vector_md_source(std::vector<md_record> v) : v_(std::move(v)) {}
  bool next(md_record& out) override {
    if (i_ >= v_.size()) return false;
    out = v_[i_++];
    return true;
  }

 private:
  std::vector<md_record> v_;
  std::size_t i_ = 0;
};

class vector_sig_source final : public sig_source {
 public:
  explicit vector_sig_source(std::vector<sig_record> v) : v_(std::move(v)) {}
  bool next(sig_record& out) override {
    if (i_ >= v_.size()) return false;
    out = v_[i_++];
    return true;
  }

 private:
  std::vector<sig_record> v_;
  std::size_t i_ = 0;
};

// Streaming file reader for either record kind; throws std::runtime_error on a bad header or an unsorted file.
template <class R>
class file_reader {
 public:
  file_reader(const std::string& path, const char (&magic)[4]);
  ~file_reader();
  file_reader(const file_reader&) = delete;
  file_reader& operator=(const file_reader&) = delete;
  bool read(R& out);

 private:
  std::FILE* f_ = nullptr;
  std::string path_;
  int64_t last_ = INT64_MIN;
};

class md_file_source final : public md_source {
 public:
  explicit md_file_source(const std::string& path) : r_(path, md_magic) {}
  bool next(md_record& out) override { return r_.read(out); }

 private:
  file_reader<md_record> r_;
};

class sig_file_source final : public sig_source {
 public:
  explicit sig_file_source(const std::string& path) : r_(path, sig_magic) {}
  bool next(sig_record& out) override { return r_.read(out); }

 private:
  file_reader<sig_record> r_;
};

void write_md_file(const std::string& path, const std::vector<md_record>& v);
void write_sig_file(const std::string& path, const std::vector<sig_record>& v);

// TODO(real data): lake_to_md.py converts one day of tickaudit's lake (and an alpha parquet) into these two files; a
// native C++ parquet reader is not built (no Arrow in this build). Run the converter, then pass --md / --signals.

// Deterministic synthetic day: a random walk per symbol on the 0.01 tick, one snapshot every interval_ms on each
// symbol (phases staggered), cumulative volume rising, and one signal per snapshot with probability signal_prob whose
// prediction leans toward the next move. Same config = byte-identical output (own RNG, no std distributions).
struct synthetic_config {
  std::string date = "20261204";  // YYYYMMDD, Beijing trading day
  std::vector<std::string> symbols = {"600000.SH", "000001.SZ", "688001.SH"};
  std::vector<double> start_px = {};  // per symbol; default 10.00
  uint64_t seed = 1;
  int64_t start_hhmmss = 93000;  // Beijing
  int64_t end_hhmmss = 150000;
  bool lunch_break = true;  // skip 11:30-13:00
  int64_t interval_ms = 3000;
  int64_t local_lag_us = 20'000;   // local = exch + lag
  int64_t signal_lag_us = 2'000;   // signal recv = book local + lag
  double signal_prob = 0.5;
  double alpha_scale = 0.002;      // |prediction| ~ this
  double limit_pct = 0.10;         // band around pre_close (0 = no band)
  int64_t touch_qty_lots = 20;     // mean level size, in lots of 100
  std::string signal_name = "synth";
};

int64_t beijing_epoch_ns(const std::string& yyyymmdd, int64_t hhmmss, int64_t ms = 0);
void synthetic_day(const synthetic_config& c, std::vector<md_record>& md, std::vector<sig_record>& sig);

}  // namespace mock_host
