// The mock host: implements the host side of chrono's strategy plugin contract (sht-demo chrono/strat/strategy.hpp)
// without chrono -- one strategy, one sub-account, a far-touch fill simulator, a logical clock driven by the input.
//
// Plugin -> host: strategy_order_placer::insert_order / cancel (through strategy::insert_order / cancel_order), the
// log_sink every slog line goes through, and the store_asset / store_position caches the host refreshes.
// Host -> plugin: initialize, on_position (boot, once per held or base symbol, then on_asset), on_lv2, on_signal,
// on_order_changed, on_trade_event, on_asset. on_error_cancel is never called: no cancel here can fail.
//
// Requests are queued and handled after the plugin's callback returns (chrono: everything goes through the ring), so a
// plugin is never re-entered from inside its own insert_order / cancel_order.
#pragma once

#include <algorithm>
#include <chrono/strat/strategy.hpp>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "md.hpp"

namespace mock_host {

struct fee_config {
  double commission_rate = 0.0;  // both sides, fraction of notional
  double stamp_rate = 0.0;       // sells only
};

struct host_config {
  std::string strategy_id = "run_s";
  double capital = 0.0;
  fee_config fees;
  int32_t log_floor = 2;  // chrono log levels: 0 trace 1 debug 2 info 3 warn 4 error 5 critical
};

// chrono's holding_csv: symbol,yesterday_qty,today_qty,sellable_qty[,avg_cost]
struct holding_row {
  std::string symbol;
  int64_t yesterday = 0;
  int64_t today = 0;
  int64_t sellable = 0;
  double avg_cost = 0.0;
};
bool load_holding_csv(const std::string& path, std::vector<holding_row>& out, std::string& why);
// chrono's base_position_csv: sid|symbol, pos_adj|target_qty
bool load_base_csv(const std::string& path, std::map<std::string, int64_t>& out, std::string& why);

// chrono's lot units by board: STAR 200 / 1 / 100k, ChiNext 100 / 100 / 300k, BJ 100 / 1 / 1M, else 100 / 100 / 1M
struct lot_rule {
  int64_t min_qty, step, max_qty;
};
lot_rule lot_rule_of(const std::string& symbol) noexcept;

struct sim_order {
  chrono::strategy_order_idx idx = 0;
  std::string symbol;
  chrono::side_type side = chrono::side_type::buy;
  double px = 0.0;
  int64_t qty = 0;        // as the plugin asked
  int64_t eff_qty = 0;    // after lot rounding; 0 = rejected
  int64_t filled = 0;
  double filled_amount = 0.0;
  int64_t canceled_qty = 0;
  int64_t cancel_time_ns = 0;
  uint64_t sig = 0;
  int64_t placed_ns = 0;
  bool accepted = false;          // passed the checks (handled from the queue)
  bool cancel_in_flight = false;  // a cancel is queued
  double frozen_cash = 0.0;       // buy: cash held for the leaves
  chrono::strat::order_state state = chrono::strat::order_state::working;
  std::string reason;             // reject reason

  bool finished() const noexcept { return state != chrono::strat::order_state::working; }
  int64_t leaves() const noexcept { return finished() ? 0 : eff_qty - filled; }
};

// the strategy's sub-account line of one symbol
struct position_state {
  int64_t yesterday = 0, today_pre = 0, sellable_open = 0;
  int64_t bought = 0, sold = 0, pending_sell = 0;
  double avg_cost = 0.0;
  int64_t base = 0;
  double buy_amount = 0.0, sell_amount = 0.0, fees = 0.0;

  int64_t total() const noexcept { return yesterday + today_pre + bought - sold; }
  int64_t sellable() const noexcept { return std::max<int64_t>(0, sellable_open - sold - pending_sell); }
};

// one row of orders.csv
struct journal_row {
  int64_t ts_ns = 0;
  const char* event = "";  // NEW REJECT ACK FILL CXL CANCELED FILLED
  chrono::strategy_order_idx idx = 0;
  std::string symbol;
  chrono::side_type side = chrono::side_type::buy;
  double px = 0.0;
  int64_t qty = 0, eff_qty = 0;
  double fill_px = 0.0;
  int64_t fill_qty = 0, cum_filled = 0, leaves = 0;
  uint64_t sig = 0;
  std::string reason;
};

struct host_stats {
  uint64_t md = 0, signals = 0, orders = 0, rejects = 0, fills = 0, filled_orders = 0, cancels = 0,
           cancel_refused = 0;
  uint64_t log_lines[6] = {0, 0, 0, 0, 0, 0};
};

class mock_host {
 public:
  explicit mock_host(host_config cfg);
  ~mock_host();
  mock_host(const mock_host&) = delete;
  mock_host& operator=(const mock_host&) = delete;

  void set_holdings(const std::vector<holding_row>& rows);
  void set_base(const std::map<std::string, int64_t>& base);
  // plugin log lines go here (nullptr = dropped; counts are kept either way)
  void set_log_file(std::FILE* f) noexcept { log_file_ = f; }

  // dlopen a plugin .so and create the strategy (as chrono's plugin_loader + strategy_manager do)
  bool load_plugin(const std::string& so_path, const std::string& strategy_type, const std::string& params_json,
                   const std::string& params_path, std::string& why);
  // an in-process strategy (tests): bound to this host's placer and log sink, not owned
  void attach(chrono::strat::strategy* s, const std::string& params_json = {}, const std::string& params_path = {});

  // initialize, then the boot position push
  void start();
  // merge md and signals by time (md first on a tie) and dispatch until both end
  void run(md_source& md, sig_source& sig);
  void on_md(const md_record& r);
  void on_signal(const sig_record& r);

  // the placer surface (strategy::insert_order / cancel_order land here)
  chrono::strategy_order_idx insert_order(const chrono::strategy_id& strategy_id, const chrono::symbol_id& symbol,
                                          chrono::side_type side, uint64_t qty, double price, uint64_t sig);
  bool cancel(chrono::strategy_order_idx idx);

  void write_outputs(const std::string& dir) const;

  // inspection
  int64_t now() const noexcept { return now_; }
  const sim_order* order(chrono::strategy_order_idx idx) const noexcept;
  const position_state* position(const std::string& symbol) const noexcept;
  chrono::strat::position_view view_of(const std::string& symbol) const;
  chrono::strat::asset_view asset() const noexcept;
  double cash() const noexcept { return cash_; }
  const std::vector<journal_row>& journal() const noexcept { return journal_; }
  const host_stats& stats() const noexcept { return stats_; }
  std::size_t working_orders() const noexcept;

  // the plugin log sink calls this
  void log_line(int32_t level, const std::string& text);

 private:
  struct request {
    bool place;
    chrono::strategy_order_idx idx;
  };
  struct book_line {
    md_record last{};
    bool have = false;
  };

  void drain();
  void handle_place(sim_order& o);
  void handle_cancel(sim_order& o);
  void reject(sim_order& o, std::string why);
  void match(const md_record& r);
  void fill(sim_order& o, double px, int64_t qty);
  void push_book(const std::string& symbol);  // chrono strategy_manager::push_book: caches + on_asset
  void store(const std::string& symbol);      // caches only (chrono: after admit)
  chrono::strat::order_view project(const sim_order& o) const;
  void record(const char* event, const sim_order& o, double fill_px = 0.0, int64_t fill_qty = 0);
  position_state& pos(const std::string& symbol);
  double fee_of(bool buy, double notional) const noexcept;

  host_config cfg_;
  chrono::strat::strategy* s_ = nullptr;
  struct plugin;  // dlopen handle + descriptor
  std::unique_ptr<plugin> plugin_;
  std::shared_ptr<chrono::strat::strategy_order_placer> placer_;
  std::unique_ptr<chrono::infra::log_sink> sink_;
  std::FILE* log_file_ = nullptr;

  int64_t now_ = 0;
  uint64_t seq_ = 0;
  double cash_ = 0.0;
  double frozen_cash_ = 0.0;
  std::deque<sim_order> orders_;  // index = idx - 1 (deque: references stay valid while the plugin adds orders)
  std::map<std::string, position_state> pos_;
  std::unordered_map<std::string, book_line> books_;
  std::unordered_map<std::string, std::vector<chrono::strategy_order_idx>> live_;  // working accepted orders, by time
  std::deque<request> queue_;
  bool draining_ = false;
  std::vector<journal_row> journal_;
  host_stats stats_;
};

std::string format_ns(int64_t epoch_ns);  // Beijing HH:MM:SS.mmm

}  // namespace mock_host
