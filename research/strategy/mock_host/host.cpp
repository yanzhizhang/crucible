#include "host.hpp"

#include <dlfcn.h>

#include <chrono/exec/risk/risk_config.hpp>  // parse_time_windows: chrono's own parser (header-only, std only)

#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace mock_host {

namespace {

constexpr double eps = chrono::price_epsilon;

// shortest round-trip text of a double, as fmt prints "{}": fixed for exponents -5..15, else scientific (1e-07)
std::string num(double v) {
  char b[400];
  const double a = std::fabs(v);
  const bool fixed = a == 0.0 || !std::isfinite(v) || (a >= 1e-5 && a < 1e16);
  const auto r = std::to_chars(b, b + sizeof(b), v, fixed ? std::chars_format::fixed : std::chars_format::scientific);
  return std::string(b, r.ptr);
}

std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
  std::size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
  return s.substr(i);
}

std::vector<std::string> split(const std::string& line) {
  std::vector<std::string> out;
  std::string cell;
  std::istringstream ss(line);
  while (std::getline(ss, cell, ',')) out.push_back(trim(cell));
  if (!line.empty() && line.back() == ',') out.emplace_back();
  return out;
}

// header + rows of a small csv
struct csv {
  std::vector<std::string> head;
  std::vector<std::vector<std::string>> rows;
  int col(std::initializer_list<const char*> names) const {
    for (const char* n : names)
      for (std::size_t i = 0; i < head.size(); ++i)
        if (head[i] == n) return static_cast<int>(i);
    return -1;
  }
  std::string at(std::size_t r, int c) const {
    return c < 0 || static_cast<std::size_t>(c) >= rows[r].size() ? std::string() : rows[r][c];
  }
};

bool read_csv(const std::string& path, csv& out) {
  std::ifstream f(path);
  if (!f) return false;
  std::string line;
  bool first = true;
  while (std::getline(f, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#') continue;
    if (first) {
      out.head = split(line);
      first = false;
    } else {
      out.rows.push_back(split(line));
    }
  }
  return !first;
}

bool to_int(const std::string& s, int64_t& v) {
  if (s.empty()) return false;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
  if (r.ec == std::errc() && r.ptr == s.data() + s.size()) return true;
  // "1000.0" from a pandas writer
  try {
    const double d = std::stod(s);
    if (d != std::floor(d)) return false;
    v = static_cast<int64_t>(d);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

// decode one plugin log payload (log_sink.hpp packer) against its fmt string
std::string render(const chrono::infra::log_site& site, const void* args, uint32_t len) {
  const auto* p = static_cast<const unsigned char*>(args);
  const unsigned char* end = p + len;
  const char* desc = site.arg_desc ? site.arg_desc : "";
  std::string out;
  const char* f = site.fmt ? site.fmt : "";
  std::size_t ai = 0;
  auto take = [&](void* dst, std::size_t n) {
    if (p + n > end) return false;
    std::memcpy(dst, p, n);
    p += n;
    return true;
  };
  for (; *f; ++f) {
    if (f[0] == '{' && f[1] == '{') {
      out += '{';
      ++f;
      continue;
    }
    if (f[0] == '}' && f[1] == '}') {
      out += '}';
      ++f;
      continue;
    }
    if (*f != '{') {
      out += *f;
      continue;
    }
    const char* close = std::strchr(f, '}');
    if (!close) {
      out += f;
      break;
    }
    std::string spec(f + 1, close);
    f = close;
    const std::size_t colon = spec.find(':');
    spec = colon == std::string::npos ? std::string() : spec.substr(colon + 1);
    const char code = desc[ai] ? desc[ai] : '?';
    if (desc[ai]) ++ai;
    switch (code) {
      case 's': {
        uint32_t n = 0;
        if (!take(&n, 4) || p + n > end) return out + "<bad log payload>";
        out.append(reinterpret_cast<const char*>(p), n);
        p += n;
        break;
      }
      case 'b': {
        uint8_t b = 0;
        take(&b, 1);
        out += b ? "true" : "false";
        break;
      }
      case 'd': {
        double d = 0;
        take(&d, 8);
        const std::size_t dot = spec.find('.');
        if (dot != std::string::npos && !spec.empty() && spec.back() == 'f') {
          char b[64];
          std::snprintf(b, sizeof(b), "%.*f", std::atoi(spec.c_str() + dot + 1), d);
          out += b;
        } else {
          out += num(d);
        }
        break;
      }
      case 'q': {
        int64_t q = 0;
        take(&q, 8);
        out += std::to_string(q);
        break;
      }
      case 'Q': {
        int64_t q = 0;
        take(&q, 8);
        out += std::to_string(static_cast<uint64_t>(q));
        break;
      }
      default:
        out += "{}";
    }
  }
  return out;
}

class host_sink final : public chrono::infra::log_sink {
 public:
  host_sink(mock_host* h, int32_t floor) : h_(h), floor_(floor) {}
  void submit(const chrono::infra::log_site& site, const void* args, uint32_t len) noexcept override {
    try {
      h_->log_line(site.level, render(site, args, len));
    } catch (...) {
    }
  }
  int32_t level_floor() const noexcept override { return floor_; }

 private:
  mock_host* h_;
  int32_t floor_;
};

class forward_placer final : public chrono::strat::strategy_order_placer {
 public:
  explicit forward_placer(mock_host* h) : h_(h) {}
  chrono::strategy_order_idx insert_order(const chrono::strategy_id& id, const chrono::symbol_id& symbol,
                                          chrono::side_type side, uint64_t qty, double price,
                                          uint64_t sig) override {
    return h_->insert_order(id, symbol, side, qty, price, sig);
  }
  bool cancel(chrono::strategy_order_idx idx) override { return h_->cancel(idx); }

 private:
  mock_host* h_;
};

chrono::exchange exchange_of(const std::string& s) noexcept {
  if (s.size() >= 3 && s.compare(s.size() - 3, 3, ".SH") == 0) return chrono::exchange::xshg;
  if (s.size() >= 3 && s.compare(s.size() - 3, 3, ".SZ") == 0) return chrono::exchange::xshe;
  return chrono::exchange::unspecified;
}

const char* level_name(int32_t l) noexcept {
  static const char* n[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL"};
  return l >= 0 && l < 6 ? n[l] : "?";
}

}  // namespace

std::string format_ns(int64_t ns) {
  int64_t ms = ns / 1'000'000 + 8 * 3600 * 1000;
  ms = ((ms % 86'400'000) + 86'400'000) % 86'400'000;
  char b[32];
  std::snprintf(b, sizeof(b), "%02lld:%02lld:%02lld.%03lld", static_cast<long long>(ms / 3'600'000),
                static_cast<long long>(ms / 60'000 % 60), static_cast<long long>(ms / 1000 % 60),
                static_cast<long long>(ms % 1000));
  return b;
}

bool load_holding_csv(const std::string& path, std::vector<holding_row>& out, std::string& why) {
  csv t;
  if (!read_csv(path, t)) return why = path + ": cannot be opened or empty", false;
  const int cs = t.col({"symbol", "sid"}), cy = t.col({"yesterday_qty"}), ct = t.col({"today_qty"}),
            cl = t.col({"sellable_qty"}), cc = t.col({"avg_cost", "pre_close"});
  if (cs < 0 || cy < 0 || ct < 0 || cl < 0)
    return why = path + ": header must name symbol, yesterday_qty, today_qty and sellable_qty", false;
  std::set<std::string> seen;
  for (std::size_t r = 0; r < t.rows.size(); ++r) {
    holding_row h;
    h.symbol = t.at(r, cs);
    if (h.symbol.empty()) return why = path + ": empty symbol on row " + std::to_string(r + 2), false;
    if (h.symbol == "CASH") continue;
    const std::string tq = t.at(r, ct), sq = t.at(r, cl), cq = t.at(r, cc);
    if (!to_int(t.at(r, cy), h.yesterday) || (!tq.empty() && !to_int(tq, h.today)) ||
        (!sq.empty() && !to_int(sq, h.sellable)))
      return why = path + ": bad quantity on row " + std::to_string(r + 2), false;
    if (sq.empty()) h.sellable = h.yesterday;
    if (h.yesterday < 0 || h.today < 0 || h.sellable < 0 || h.sellable > h.yesterday + h.today)
      return why = path + ": quantities must be >= 0 and sellable_qty <= yesterday_qty + today_qty (row " +
                   std::to_string(r + 2) + ")",
             false;
    if (!cq.empty()) {
      try {
        h.avg_cost = std::stod(cq);
      } catch (const std::exception&) {
        return why = path + ": bad avg_cost on row " + std::to_string(r + 2), false;
      }
    }
    if (!seen.insert(h.symbol).second) return why = path + ": duplicate symbol " + h.symbol, false;
    out.push_back(h);
  }
  return true;
}

bool load_base_csv(const std::string& path, std::map<std::string, int64_t>& out, std::string& why) {
  csv t;
  if (!read_csv(path, t)) return why = path + ": cannot be opened or empty", false;
  const int cs = t.col({"sid", "symbol"}), cq = t.col({"pos_adj", "target_qty"});
  if (cs < 0 || cq < 0) return why = path + ": header must name sid/symbol and pos_adj/target_qty", false;
  for (std::size_t r = 0; r < t.rows.size(); ++r) {
    int64_t q = 0;
    if (!to_int(t.at(r, cq), q) || q < 0) return why = path + ": bad base qty on row " + std::to_string(r + 2), false;
    if (!out.emplace(t.at(r, cs), q).second) return why = path + ": duplicate symbol " + t.at(r, cs), false;
  }
  return true;
}

lot_rule lot_rule_of(const std::string& s) noexcept {
  const bool bj = s.size() >= 3 && s.compare(s.size() - 3, 3, ".BJ") == 0;
  if (bj) return {100, 1, 1'000'000};
  if (s.rfind("688", 0) == 0 || s.rfind("689", 0) == 0) return {200, 1, 100'000};
  if (s.rfind("30", 0) == 0) return {100, 100, 300'000};
  return {100, 100, 1'000'000};
}

trading_window_rule::trading_window_rule(const std::string& windows, int64_t utc_offset_s)
    : utc_offset_s_(utc_offset_s) {
  std::vector<chrono::risk::time_window> w;
  if (!chrono::risk::parse_time_windows(windows, w))
    throw std::invalid_argument("trading_window: bad windows '" + windows + "' (want e.g. 930-1130,1300-1457)");
  for (const auto& x : w) windows_.push_back({x.begin, x.end});
}

// chrono trading_window_rule::evaluate, with the host clock for chrono::now_ns()
bool trading_window_rule::ok(int64_t now_ns) const noexcept {
  if (now_ns <= 0) return true;
  const int64_t day_s = ((now_ns / 1'000'000'000LL + utc_offset_s_) % 86400 + 86400) % 86400;
  const int hm = static_cast<int>(day_s / 3600 * 100 + day_s % 3600 / 60);
  for (const window& w : windows_)
    if (hm >= w.begin && hm < w.end) return true;
  return false;
}

// chrono order_rate_rule::evaluate / refill
bool order_rate_rule::evaluate(int64_t now_ns) noexcept {
  if (rate_ <= 0.0) return true;
  refill(now_ns);
  return tokens_ >= 1.0;
}

void order_rate_rule::on_insert() noexcept {
  ++orders_;
  if (rate_ <= 0.0) return;
  tokens_ -= 1.0;
}

void order_rate_rule::on_cancel() noexcept {
  ++cancels_;
  if (rate_ <= 0.0) return;
  tokens_ -= 1.0;
}

void order_rate_rule::refill(int64_t now_ns) noexcept {
  if (burst_ <= 0) return;
  if (last_refill_ns_ != 0 && now_ns > last_refill_ns_) {
    const double dt = static_cast<double>(now_ns - last_refill_ns_) * 1.0e-9;
    tokens_ = std::min(static_cast<double>(burst_), tokens_ + dt * rate_);
  }
  if (now_ns > last_refill_ns_) last_refill_ns_ = now_ns;
}

struct mock_host::plugin {
  void* handle = nullptr;
  const chrono::strat::plugin_descriptor* d = nullptr;
  chrono::strat::strategy* s = nullptr;
  ~plugin() {
    if (s && d) d->destroy(s);
    if (handle) ::dlclose(handle);
  }
};

mock_host::mock_host(host_config cfg) : cfg_(std::move(cfg)) {
  // config errors throw before the log sink is bound
  if (cfg_.risk.trading_window) window_ = std::make_unique<trading_window_rule>(cfg_.risk.windows, cfg_.risk.utc_offset_s);
  if (cfg_.risk.order_rate) rate_ = std::make_unique<order_rate_rule>(cfg_.risk.max_orders_per_sec, cfg_.risk.burst);
  if (cfg_.cancel_fail.ack_timeout_ms <= 0) throw std::invalid_argument("cancel ack timeout must be > 0 ms");
  for (const double p : {cfg_.cancel_fail.reject_prob, cfg_.cancel_fail.timeout_prob})
    if (!(p >= 0.0 && p <= 1.0)) throw std::invalid_argument("cancel failure probabilities must be in [0, 1]");
  rng_ = cfg_.cancel_fail.seed;
  placer_ = std::make_shared<forward_placer>(this);
  sink_ = std::make_unique<host_sink>(this, cfg_.log_floor);
  chrono::infra::bound_sink = sink_.get();
  cash_ = cfg_.capital;
}

mock_host::~mock_host() {
  plugin_.reset();
  if (chrono::infra::bound_sink == sink_.get()) chrono::infra::bound_sink = nullptr;
}

void mock_host::log_line(int32_t level, const std::string& text) {
  if (level >= 0 && level < 6) ++stats_.log_lines[level];
  if (level < cfg_.log_floor || !log_file_) return;
  std::fprintf(log_file_, "[%s] %-5s %s\n", now_ ? format_ns(now_).c_str() : "--:--:--.---", level_name(level),
               text.c_str());
}

position_state& mock_host::pos(const std::string& symbol) { return pos_[symbol]; }

void mock_host::set_holdings(const std::vector<holding_row>& rows) {
  double cost = 0.0;
  std::size_t no_cost = 0;
  for (const holding_row& h : rows) {
    position_state& p = pos(h.symbol);
    p.yesterday = h.yesterday;
    p.today_pre = h.today;
    p.sellable_open = h.sellable;
    p.avg_cost = h.avg_cost;
    cost += h.avg_cost * static_cast<double>(h.yesterday + h.today);
    if (h.avg_cost <= 0.0 && h.yesterday + h.today > 0) ++no_cost;
  }
  cash_ = cfg_.capital - cost;
  log_line(2, "mock_host: " + std::to_string(rows.size()) + " holding(s), cost " + num(cost) + ", cash " + num(cash_));
  if (no_cost)
    log_line(3, "mock_host: " + std::to_string(no_cost) + " holding(s) without avg_cost counted at zero cost: cash overstated");
  if (cash_ < 0) log_line(3, "mock_host: holding cost > capital, no buying power");
}

void mock_host::set_base(const std::map<std::string, int64_t>& base) {
  for (const auto& [sym, q] : base) pos(sym).base = q;
}

bool mock_host::load_plugin(const std::string& so_path, const std::string& strategy_type,
                            const std::string& params_json, const std::string& params_path, std::string& why) {
  auto p = std::make_unique<plugin>();
  p->handle = ::dlopen(so_path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!p->handle) {
    const char* e = ::dlerror();
    return why = "dlopen(" + so_path + "): " + (e ? e : "?"), false;
  }
  ::dlerror();
  p->d = static_cast<const chrono::strat::plugin_descriptor*>(::dlsym(p->handle, "chrono_plugin"));
  if (const char* e = ::dlerror()) return why = so_path + ": no chrono_plugin symbol: " + e, false;
  if (!p->d || !p->d->create || !p->d->destroy || !p->d->type_names) return why = so_path + ": bad descriptor", false;
  bool provides = false;
  std::istringstream types(p->d->type_names);
  for (std::string t; std::getline(types, t, ',');)
    if (trim(t) == strategy_type) provides = true;
  if (!provides) return why = so_path + " does not provide strategy type '" + strategy_type + "' (has '" + p->d->type_names + "')", false;
  p->s = p->d->create(cfg_.strategy_id, placer_, sink_.get(), params_json, params_path);
  if (!p->s) return why = so_path + ": create failed", false;
  s_ = p->s;
  plugin_ = std::move(p);
  log_line(2, "mock_host: plugin " + so_path + " type " + strategy_type + " loaded as " + cfg_.strategy_id);
  return true;
}

void mock_host::attach(chrono::strat::strategy* s, const std::string& params_json, const std::string& params_path) {
  s->bind(cfg_.strategy_id, placer_, sink_.get(), params_json, params_path);
  chrono::infra::bound_sink = sink_.get();
  s_ = s;
}

void mock_host::start() {
  if (!s_) throw std::runtime_error("mock_host::start: no strategy");
  if (window_) log_line(2, "mock_host: risk trading_window windows '" + cfg_.risk.windows + "'");
  if (rate_) {
    log_line(2, "mock_host: risk order_rate max_orders_per_sec " + num(cfg_.risk.max_orders_per_sec) + " burst " +
                    std::to_string(cfg_.risk.burst));
    if (cfg_.risk.max_orders_per_sec > 0.0 && cfg_.risk.burst <= 0)
      log_line(3, "mock_host: order_rate burst <= 0 never refills: every order will be vetoed (as in chrono)");
  }
  if (cfg_.cancel_fail.any()) {
    const cancel_fail_config& c = cfg_.cancel_fail;
    std::string syms;
    for (const auto& s : c.reject_symbols) syms += " reject:" + s;
    for (const auto& s : c.timeout_symbols) syms += " timeout:" + s;
    log_line(2, "mock_host: cancel failures on: ack_timeout_ms " + std::to_string(c.ack_timeout_ms) + " reject_every " +
                    std::to_string(c.reject_every) + " timeout_every " + std::to_string(c.timeout_every) +
                    " reject_prob " + num(c.reject_prob) + " timeout_prob " + num(c.timeout_prob) + " seed " +
                    std::to_string(c.seed) + syms);
  }
  s_->initialize();
  // chrono strategy_manager::push_positions: held or base symbols in code order, then the asset
  for (const auto& [sym, p] : pos_) {
    if (p.total() == 0 && p.yesterday == 0 && p.base == 0) continue;
    const chrono::strat::position_view v = view_of(sym);
    s_->store_position(v);
    if (!s_->on_position(v)) log_line(2, "mock_host: on_position returned false for " + sym + " -- ignored");
  }
  const chrono::strat::asset_view a = asset();
  s_->store_asset(a);
  s_->on_asset(a);
  drain();
}

void mock_host::run(md_source& md, sig_source& sig) {
  md_record m{};
  sig_record g{};
  bool hm = md.next(m), hg = sig.next(g);
  while (hm || hg) {
    if (hm && (!hg || md_time(m) <= g.recv_ns)) {
      on_md(m);
      hm = md.next(m);
    } else {
      on_signal(g);
      hg = sig.next(g);
    }
  }
  log_line(2, "mock_host: end of input: md " + std::to_string(stats_.md) + " signals " + std::to_string(stats_.signals) +
                  " orders " + std::to_string(stats_.orders) + " working " + std::to_string(working_orders()));
}

void mock_host::on_md(const md_record& r) {
  now_ = std::max(now_, md_time(r));
  scan_cancel_timeouts();
  ++stats_.md;
  const std::string sym = symbol_of(r.symbol);
  book_line& b = books_[sym];
  b.last = r;
  b.have = true;
  match(r);
  drain();
  chrono::lv2 q;
  q.local_ts = r.local_ns;
  q.exchange_ts = r.exch_ns;
  q.ex = exchange_of(sym);
  q.symbol = sym;
  q.last_price = r.last;
  q.volume = r.volume;
  q.amount = r.amount;
  q.open = r.open;
  q.high = r.high;
  q.low = r.low;
  q.pre_close = r.pre_close;
  q.up_limit = r.up_limit;
  q.down_limit = r.down_limit;
  for (int l = 0; l < levels; ++l) {
    q.bid_levels[l] = chrono::price_level{r.bid_px[l], r.bid_qty[l], 0};
    q.ask_levels[l] = chrono::price_level{r.ask_px[l], r.ask_qty[l], 0};
  }
  if (s_) s_->on_lv2(q);
  drain();
}

void mock_host::on_signal(const sig_record& r) {
  now_ = std::max(now_, r.recv_ns);
  scan_cancel_timeouts();
  ++stats_.signals;
  chrono::signal g;
  g.md_ts_ns = r.md_ts_ns;
  g.md_recv_ts_ns = r.md_recv_ts_ns;
  g.send_ts_ns = r.recv_ns;  // no transport: sent = received
  g.recv_ts_ns = r.recv_ns;
  g.seq = ++seq_;  // chrono signal_source: per-run counter from 1
  g.symbol = symbol_of(r.symbol);
  g.prediction = r.prediction;  // verbatim (chrono on its colo hosts; off colo it adds noise)
  std::memcpy(g.name.data(), r.name, std::min(sizeof(r.name), g.name.size()));
  if (s_) s_->on_signal(std::move(g));
  drain();
}

chrono::strategy_order_idx mock_host::insert_order(const chrono::strategy_id&, const chrono::symbol_id& symbol,
                                                   chrono::side_type side, uint64_t qty, double price, uint64_t sig) {
  sim_order o;
  o.idx = orders_.size() + 1;
  o.symbol = symbol;
  o.side = side;
  o.px = price;
  o.qty = static_cast<int64_t>(qty);
  o.sig = sig;
  o.placed_ns = now_;
  orders_.push_back(o);
  ++stats_.orders;
  record("NEW", orders_.back());
  queue_.push_back({true, o.idx});
  return o.idx;
}

bool mock_host::cancel(chrono::strategy_order_idx idx) {
  sim_order* o = idx >= 1 && idx <= orders_.size() ? &orders_[idx - 1] : nullptr;
  if (!o || o->finished() || o->cancel_in_flight) {
    ++stats_.cancel_refused;
    return false;
  }
  o->cancel_in_flight = true;
  record("CXL", *o);
  queue_.push_back({false, idx});
  return true;
}

void mock_host::drain() {
  if (draining_) return;
  draining_ = true;
  while (!queue_.empty()) {
    const request q = queue_.front();
    queue_.pop_front();
    sim_order& o = orders_[q.idx - 1];
    if (q.place)
      handle_place(o);
    else
      handle_cancel(o);
  }
  draining_ = false;
}

double mock_host::fee_of(bool buy, double notional) const noexcept {
  return notional * cfg_.fees.commission_rate + (buy ? 0.0 : notional * cfg_.fees.stamp_rate);
}

void mock_host::handle_place(sim_order& o) {
  const auto b = books_.find(o.symbol);
  if (b == books_.end() || !b->second.have) return reject(o, "symbol not in instrument book (no md yet)");
  if (!(o.px > 0.0)) return reject(o, "px is not a usable limit price");
  const lot_rule lr = lot_rule_of(o.symbol);
  const int64_t eff = chrono::round_down_order_qty(o.qty, lr.min_qty, lr.step);
  if (eff <= 0) return reject(o, "qty=" + std::to_string(o.qty) + " below min order qty " + std::to_string(lr.min_qty));
  if (eff > lr.max_qty) return reject(o, "qty=" + std::to_string(eff) + " above board max " + std::to_string(lr.max_qty));
  const md_record& m = b->second.last;
  if (m.up_limit > 0.0 && o.px > m.up_limit + eps) return reject(o, "price " + num(o.px) + " above up limit " + num(m.up_limit));
  if (m.down_limit > 0.0 && o.px < m.down_limit - eps)
    return reject(o, "price " + num(o.px) + " below down limit " + num(m.down_limit));
  position_state& p = pos(o.symbol);
  const bool buy = o.side == chrono::side_type::buy;
  const double notional = o.px * static_cast<double>(eff);
  const double need = notional + fee_of(true, notional);
  if (buy) {
    const double room = cash_ - frozen_cash_;
    if (need > room + 1e-9) {
      const int64_t cap = room > 0 ? static_cast<int64_t>(room / (o.px * (1.0 + cfg_.fees.commission_rate))) : 0;
      return reject(o, "buying power short, capacity=" + std::to_string(cap) + " (strategy '" + cfg_.strategy_id + "' own share)");
    }
  } else if (p.sellable() < eff) {
    return reject(o, "T+1 sellable short, capacity=" + std::to_string(p.sellable()) + " (strategy '" + cfg_.strategy_id +
                         "' own share)");
  }
  // chrono account_gate::check runs the rule_chain after the capacity checks; chain order: order_rate, trading_window
  if (rate_ && !rate_->evaluate(now_)) {
    ++stats_.rate_rejects;
    return reject(o, "order_rate_exceeded (rule 'order_rate')");
  }
  if (window_ && !window_->ok(now_)) {
    ++stats_.window_rejects;
    return reject(o, "outside_session (rule 'trading_window')");
  }
  if (buy) {
    o.frozen_cash = need;
    frozen_cash_ += need;
  } else {
    p.pending_sell += eff;
  }
  if (rate_) rate_->on_insert();  // chrono: rule_chain::on_insert once the order is sent
  o.eff_qty = eff;
  o.accepted = true;
  live_[o.symbol].push_back(o.idx);
  store(o.symbol);
  record("ACK", o);
  if (s_) s_->on_order_changed(project(o));
}

void mock_host::reject(sim_order& o, std::string why) {
  o.eff_qty = 0;
  o.state = chrono::strat::order_state::rejected;
  o.reason = std::move(why);
  ++stats_.rejects;
  record("REJECT", o);
  log_line(3, "mock_host: order " + std::to_string(o.idx) + " " + o.symbol + " rejected: " + o.reason);
  push_book(o.symbol);
  if (s_) s_->on_order_changed(project(o));
}

void mock_host::handle_cancel(sim_order& o) {
  if (o.finished()) {  // ended before the cancel arrived: chrono pushes nothing for it either
    o.cancel_in_flight = false;
    return;
  }
  // the cancel goes to the broker: chrono account_gate::cancel_clorder -> rule_chain::on_cancel (never vetoed)
  ++stats_.cancels_sent;
  if (rate_) rate_->on_cancel();
  const cancel_fate fate = cfg_.cancel_fail.any() ? classify_cancel(o) : cancel_fate::ok;
  if (fate == cancel_fate::reject) {
    // chrono account_gate::on_cancel_rsp with an error: the order lives on, the cancel stays pending, the watchdog is
    // re-armed, the plugin hears not_cancelable once
    ++o.cancel_fails;
    ++stats_.cancel_rejects;
    record("CXL_REJECT", o);
    log_line(2, "mock_host: cancel of order " + std::to_string(o.idx) + " " + o.symbol + " rejected by the broker");
    arm_cancel_watch(o);
    if (s_) s_->on_error_cancel(project(o), chrono::strat::cancel_error::not_cancelable);
    return;
  }
  if (fate == cancel_fate::lost) {
    // no answer will ever come: only the watchdog (scan_cancel_timeouts) frees the order for another cancel
    ++o.cancel_fails;
    ++stats_.cancel_lost;
    record("CXL_LOST", o);
    arm_cancel_watch(o);
    return;
  }
  o.cancel_in_flight = false;
  const int64_t leaves = o.leaves();
  if (o.side == chrono::side_type::buy) {
    frozen_cash_ -= o.frozen_cash;
    o.frozen_cash = 0.0;
  } else {
    pos(o.symbol).pending_sell -= leaves;
  }
  o.canceled_qty = leaves;
  o.cancel_time_ns = now_;
  o.state = chrono::strat::order_state::canceled;
  auto& lv = live_[o.symbol];
  lv.erase(std::remove(lv.begin(), lv.end(), o.idx), lv.end());
  ++stats_.cancels;
  record("CANCELED", o);
  push_book(o.symbol);
  if (s_) s_->on_order_changed(project(o));
}

mock_host::cancel_fate mock_host::classify_cancel(const sim_order& o) {
  const cancel_fail_config& c = cfg_.cancel_fail;
  const auto has = [&](const std::vector<std::string>& v) { return std::find(v.begin(), v.end(), o.symbol) != v.end(); };
  const uint64_t n = stats_.cancels_sent;  // this cancel's 1-based number
  if (has(c.reject_symbols) || (c.reject_every && n % c.reject_every == 0) || (c.reject_prob > 0.0 && draw() < c.reject_prob))
    return cancel_fate::reject;
  if (has(c.timeout_symbols) || (c.timeout_every && n % c.timeout_every == 0) ||
      (c.timeout_prob > 0.0 && draw() < c.timeout_prob))
    return cancel_fate::lost;
  return cancel_fate::ok;
}

void mock_host::arm_cancel_watch(sim_order& o) {
  o.cancel_deadline_ns = now_ + cfg_.cancel_fail.ack_timeout_ms * 1'000'000;
  cancel_watch_.emplace(o.cancel_deadline_ns, o.idx);
}

// chrono account_gate::scan_timeouts: a cancel with no answer by its deadline is cleared and, if the order still works,
// reported as on_error_cancel(timeout); the plugin may cancel again (handled at once, before this event's own work)
void mock_host::scan_cancel_timeouts() {
  while (!cancel_watch_.empty() && cancel_watch_.begin()->first <= now_) {
    const auto [deadline, idx] = *cancel_watch_.begin();
    cancel_watch_.erase(cancel_watch_.begin());
    sim_order& o = orders_[idx - 1];
    if (!o.cancel_in_flight || o.cancel_deadline_ns != deadline) continue;  // stale entry
    o.cancel_in_flight = false;
    o.cancel_deadline_ns = 0;
    if (o.finished()) continue;  // a terminal report dropped the watchdog in chrono: nothing to push
    ++stats_.cancel_timeouts;
    record("CXL_TIMEOUT", o);
    log_line(2, "mock_host: cancel of order " + std::to_string(o.idx) + " " + o.symbol + " got no answer in " +
                    std::to_string(cfg_.cancel_fail.ack_timeout_ms) + " ms -- it may be canceled again");
    if (s_) s_->on_error_cancel(project(o), chrono::strat::cancel_error::timeout);
    drain();
  }
}

double mock_host::draw() noexcept {
  uint64_t z = (rng_ += 0x9E3779B97F4A7C15ULL);  // splitmix64
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  z ^= z >> 31;
  return static_cast<double>(z >> 11) * 0x1.0p-53;
}

void mock_host::match(const md_record& r) {
  const auto it = live_.find(symbol_of(r.symbol));
  if (it == live_.end() || it->second.empty()) return;
  const std::vector<chrono::strategy_order_idx> ids = it->second;  // fills call the plugin, which may change live_
  int64_t ask_room = r.ask_qty[0], bid_room = r.bid_qty[0];
  const double ask = r.ask_px[0], bid = r.bid_px[0];
  for (const chrono::strategy_order_idx idx : ids) {
    sim_order& o = orders_[idx - 1];
    if (o.finished()) continue;
    if (o.side == chrono::side_type::buy) {
      if (!(ask > 0.0) || o.px < ask - eps || ask_room <= 0) continue;
      const int64_t q = std::min(o.leaves(), ask_room);
      ask_room -= q;
      fill(o, ask, q);
    } else {
      if (!(bid > 0.0) || o.px > bid + eps || bid_room <= 0) continue;
      const int64_t q = std::min(o.leaves(), bid_room);
      bid_room -= q;
      fill(o, bid, q);
    }
  }
}

void mock_host::fill(sim_order& o, double px, int64_t qty) {
  position_state& p = pos(o.symbol);
  const double notional = px * static_cast<double>(qty);
  const bool buy = o.side == chrono::side_type::buy;
  const double fee = fee_of(buy, notional);
  o.filled += qty;
  o.filled_amount += notional;
  if (buy) {
    cash_ -= notional + fee;
    p.bought += qty;
    p.buy_amount += notional;
    // the hold now covers only the leaves at the order's own price
    const double left = o.px * static_cast<double>(o.eff_qty - o.filled);
    const double hold = o.eff_qty == o.filled ? 0.0 : left + fee_of(true, left);
    frozen_cash_ += hold - o.frozen_cash;
    o.frozen_cash = hold;
  } else {
    cash_ += notional - fee;
    p.sold += qty;
    p.pending_sell -= qty;
    p.sell_amount += notional;
  }
  p.fees += fee;
  ++stats_.fills;
  record("FILL", o, px, qty);
  push_book(o.symbol);
  if (s_) s_->on_trade_event(o.idx, px, qty);
  if (o.filled == o.eff_qty && !o.finished()) {
    o.state = chrono::strat::order_state::filled;
    auto& lv = live_[o.symbol];
    lv.erase(std::remove(lv.begin(), lv.end(), o.idx), lv.end());
    ++stats_.filled_orders;
    record("FILLED", o);
    push_book(o.symbol);
    if (s_) s_->on_order_changed(project(o));
  }
}

void mock_host::store(const std::string& symbol) {
  if (!s_) return;
  s_->store_position(view_of(symbol));
  s_->store_asset(asset());
}

void mock_host::push_book(const std::string& symbol) {
  if (!s_) return;
  store(symbol);
  s_->on_asset(asset());
}

chrono::strat::order_view mock_host::project(const sim_order& o) const {
  chrono::strat::order_view v;
  v.idx = o.idx;
  v.symbol = o.symbol;
  v.side = o.side;
  v.px = o.px;
  v.qty = o.qty;
  v.filled_qty = o.filled;
  v.filled_amount = o.filled_amount;
  v.canceled_qty = o.canceled_qty;
  v.cancel_time_ns = o.cancel_time_ns;
  v.state = o.state;
  return v;
}

void mock_host::record(const char* event, const sim_order& o, double fill_px, int64_t fill_qty) {
  journal_row j;
  j.ts_ns = now_;
  j.event = event;
  j.idx = o.idx;
  j.symbol = o.symbol;
  j.side = o.side;
  j.px = o.px;
  j.qty = o.qty;
  j.eff_qty = o.eff_qty;
  j.fill_px = fill_px;
  j.fill_qty = fill_qty;
  j.cum_filled = o.filled;
  j.leaves = o.leaves();
  j.sig = o.sig;
  j.reason = o.reason;
  journal_.push_back(std::move(j));
}

const sim_order* mock_host::order(chrono::strategy_order_idx idx) const noexcept {
  return idx >= 1 && idx <= orders_.size() ? &orders_[idx - 1] : nullptr;
}

const position_state* mock_host::position(const std::string& symbol) const noexcept {
  const auto it = pos_.find(symbol);
  return it == pos_.end() ? nullptr : &it->second;
}

chrono::strat::position_view mock_host::view_of(const std::string& symbol) const {
  chrono::strat::position_view v;
  v.symbol = symbol;
  const position_state* p = position(symbol);
  if (!p) return v;
  v.yesterday_qty = p->yesterday;
  v.today_qty = p->today_pre + p->bought;
  v.sold_qty = p->sold;
  v.frozen_qty = p->pending_sell;
  v.sellable_qty = p->sellable();
  v.base_qty = p->base;
  return v;
}

chrono::strat::asset_view mock_host::asset() const noexcept {
  chrono::strat::asset_view a;
  a.capital = cfg_.capital;
  a.buying_power = std::max(0.0, cash_ - frozen_cash_);
  a.frozen_cash = frozen_cash_;
  return a;
}

std::size_t mock_host::working_orders() const noexcept {
  std::size_t n = 0;
  for (const sim_order& o : orders_) n += o.finished() ? 0 : 1;
  return n;
}

void mock_host::write_outputs(const std::string& dir) const {
  const auto open = [&](const char* name) {
    std::FILE* f = std::fopen((dir + "/" + name).c_str(), "w");
    if (!f) throw std::runtime_error("cannot write " + dir + "/" + name);
    return f;
  };
  std::FILE* f = open("orders.csv");
  std::fprintf(f, "ts_ns,time,event,idx,symbol,side,px,qty,eff_qty,fill_px,fill_qty,cum_filled,leaves,sig,reason\n");
  for (const journal_row& j : journal_)
    std::fprintf(f, "%lld,%s,%s,%llu,%s,%s,%s,%lld,%lld,%s,%lld,%lld,%lld,%llu,%s\n", static_cast<long long>(j.ts_ns),
                 format_ns(j.ts_ns).c_str(), j.event, static_cast<unsigned long long>(j.idx), j.symbol.c_str(),
                 j.side == chrono::side_type::buy ? "B" : "S", num(j.px).c_str(), static_cast<long long>(j.qty),
                 static_cast<long long>(j.eff_qty), j.fill_qty ? num(j.fill_px).c_str() : "",
                 static_cast<long long>(j.fill_qty), static_cast<long long>(j.cum_filled),
                 static_cast<long long>(j.leaves), static_cast<unsigned long long>(j.sig), j.reason.c_str());
  std::fclose(f);

  f = open("positions.csv");
  std::fprintf(f, "symbol,yesterday_qty,today_qty,sold_qty,total_qty,sellable_qty,base_qty,gap,buy_qty,buy_amount,"
                  "sell_qty,sell_amount,fees,last_mid,pnl_mark\n");
  double mv = 0.0, pnl = 0.0;
  for (const auto& [sym, p] : pos_) {
    const auto b = books_.find(sym);
    double mid = 0.0;
    if (b != books_.end() && b->second.have) {
      const md_record& m = b->second.last;
      mid = m.bid_px[0] > 0 && m.ask_px[0] > 0 ? 0.5 * (m.bid_px[0] + m.ask_px[0]) : m.last;
    }
    const double mark = p.sell_amount - p.buy_amount - p.fees + static_cast<double>(p.bought - p.sold) * mid;
    mv += static_cast<double>(p.total()) * mid;
    pnl += mark;
    const chrono::strat::position_view v = view_of(sym);
    std::fprintf(f, "%s,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%.2f,%lld,%.2f,%.2f,%s,%.2f\n", sym.c_str(),
                 static_cast<long long>(v.yesterday_qty), static_cast<long long>(v.today_qty),
                 static_cast<long long>(v.sold_qty), static_cast<long long>(p.total()),
                 static_cast<long long>(v.sellable_qty), static_cast<long long>(p.base),
                 static_cast<long long>(p.total() - p.base), static_cast<long long>(p.bought), p.buy_amount,
                 static_cast<long long>(p.sold), p.sell_amount, p.fees, num(mid).c_str(), mark);
  }
  std::fclose(f);

  f = open("account.csv");
  std::fprintf(f, "capital,cash,frozen_cash,market_value,nav,pnl_mark\n%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n", cfg_.capital,
               cash_, frozen_cash_, mv, cash_ + mv, pnl);
  std::fclose(f);

  f = open("summary.txt");
  std::fprintf(f,
               "md %llu\nsignals %llu\norders %llu\nrejects %llu\nfills %llu\nfilled_orders %llu\ncanceled %llu\n"
               "cancel_refused %llu\nworking_at_end %zu\nplugin_warn %llu\nplugin_error %llu\nplugin_critical %llu\n",
               static_cast<unsigned long long>(stats_.md), static_cast<unsigned long long>(stats_.signals),
               static_cast<unsigned long long>(stats_.orders), static_cast<unsigned long long>(stats_.rejects),
               static_cast<unsigned long long>(stats_.fills), static_cast<unsigned long long>(stats_.filled_orders),
               static_cast<unsigned long long>(stats_.cancels), static_cast<unsigned long long>(stats_.cancel_refused),
               working_orders(), static_cast<unsigned long long>(stats_.log_lines[3]),
               static_cast<unsigned long long>(stats_.log_lines[4]), static_cast<unsigned long long>(stats_.log_lines[5]));
  if (window_ || rate_)
    std::fprintf(f, "risk_window_rejects %llu\nrisk_rate_rejects %llu\n",
                 static_cast<unsigned long long>(stats_.window_rejects), static_cast<unsigned long long>(stats_.rate_rejects));
  if (rate_)
    std::fprintf(f, "rate_orders %llu\nrate_cancels %llu\nrate_tokens_end %s\n",
                 static_cast<unsigned long long>(rate_->orders()), static_cast<unsigned long long>(rate_->cancels()),
                 num(rate_->tokens()).c_str());
  if (cfg_.cancel_fail.any())
    std::fprintf(f, "cancels_sent %llu\ncancel_rejects %llu\ncancel_lost %llu\ncancel_timeouts %llu\n",
                 static_cast<unsigned long long>(stats_.cancels_sent), static_cast<unsigned long long>(stats_.cancel_rejects),
                 static_cast<unsigned long long>(stats_.cancel_lost), static_cast<unsigned long long>(stats_.cancel_timeouts));
  for (const sim_order& o : orders_)
    if (!o.finished())
      std::fprintf(f, "working %llu %s %s %s qty %lld filled %lld\n", static_cast<unsigned long long>(o.idx),
                   o.symbol.c_str(), o.side == chrono::side_type::buy ? "B" : "S", num(o.px).c_str(),
                   static_cast<long long>(o.eff_qty), static_cast<long long>(o.filled));
  std::fclose(f);
}

}  // namespace mock_host
