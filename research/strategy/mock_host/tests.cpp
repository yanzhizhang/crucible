// mock_host unit tests on synthetic md, plus an end-to-end run of the real run_s.so over a synthetic day.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "host.hpp"
#include "md.hpp"

using mock_host::md_record;
using host_t = mock_host::mock_host;
using chrono::side_type;
using chrono::strat::order_state;

namespace {

constexpr int64_t sec = 1'000'000'000;
const int64_t t_open = mock_host::beijing_epoch_ns("20261204", 93000);

// a book with one level each side that matters (deeper levels one tick away)
md_record book(const std::string& sym, int64_t t, double bid, int64_t bid_qty, double ask, int64_t ask_qty,
               double up = 11.0, double down = 9.0) {
  md_record m{};
  m.exch_ns = t;
  m.local_ns = t + 10'000'000;
  mock_host::set_symbol(m.symbol, sym);
  m.last = bid;
  m.pre_close = 10.0;
  m.up_limit = up;
  m.down_limit = down;
  for (int l = 0; l < mock_host::levels; ++l) {
    m.bid_px[l] = bid - 0.01 * l;
    m.ask_px[l] = ask + 0.01 * l;
    m.bid_qty[l] = l == 0 ? bid_qty : 10'000;
    m.ask_qty[l] = l == 0 ? ask_qty : 10'000;
  }
  return m;
}

// a strategy driven by the test: records every callback in order, acts through hooks
struct scripted final : chrono::strat::strategy {
  std::vector<std::string> calls;
  std::vector<chrono::strat::order_view> changes;
  std::function<void(scripted&, const chrono::lv2&)> on_book;
  std::function<void(scripted&, const chrono::strat::order_view&)> on_change;
  int positions = 0, assets = 0;

  void initialize() noexcept override { calls.push_back("init"); }
  bool on_position(const chrono::strat::position_view& p) noexcept override {
    ++positions;
    calls.push_back("position " + p.symbol);
    return true;
  }
  void on_asset(const chrono::strat::asset_view&) noexcept override { ++assets; }
  void on_lv2(const chrono::lv2& q) noexcept override {
    if (!on_book) return;
    const auto fn = on_book;  // a copy: the hook may reset itself
    fn(*this, q);
  }
  void on_order_changed(const chrono::strat::order_view& v) noexcept override {
    changes.push_back(v);
    calls.push_back("changed " + std::to_string(v.idx) + " " + order_state_name(v.state));
    if (on_change) on_change(*this, v);
  }
  void on_trade_event(chrono::strategy_order_idx idx, double px, int64_t qty) noexcept override {
    char b[96];
    std::snprintf(b, sizeof(b), "trade %llu %.2f %lld", static_cast<unsigned long long>(idx), px,
                  static_cast<long long>(qty));
    calls.push_back(b);
  }
  void on_error_cancel(const chrono::strat::order_view& v, chrono::strat::cancel_error) noexcept override {
    calls.push_back("error_cancel " + std::to_string(v.idx));
  }
  const chrono::strat::position_view* pos(const std::string& s) const { return position(s); }
  const chrono::strat::asset_view& cash_view() const { return asset(); }
};

struct fixture {
  scripted s;
  host_t h;
  explicit fixture(double capital = 1'000'000.0, std::vector<mock_host::holding_row> rows = {})
      : h(mock_host::host_config{"t", capital, {}, 2}) {
    h.set_holdings(rows);
    h.attach(&s);
    h.start();
  }
  // place once, on the next book of `sym`
  void place_on_next_book(const std::string& sym, uint64_t qty, double px, side_type side) {
    s.on_book = [=](scripted& st, const chrono::lv2& q) {
      if (q.symbol != sym) return;
      st.insert_order(sym, qty, px, side);
      st.on_book = nullptr;
    };
  }
  std::vector<std::string> events() const {
    std::vector<std::string> v;
    for (const auto& j : h.journal()) v.push_back(j.event);
    return v;
  }
};

const std::string A = "600000.SH";

}  // namespace

TEST_CASE("boot: initialize, one position per held symbol, then the asset") {
  fixture f(1'000'000.0, {{A, 1000, 0, 1000, 10.0}, {"000001.SZ", 500, 0, 300, 12.0}});
  CHECK(f.s.calls.at(0) == "init");
  CHECK(f.s.positions == 2);
  CHECK(f.s.assets == 1);
  const auto* p = f.s.pos("000001.SZ");
  REQUIRE(p);
  CHECK(p->yesterday_qty == 500);
  CHECK(p->sellable_qty == 300);
  CHECK(f.s.cash_view().buying_power == doctest::Approx(1'000'000.0 - 10'000.0 - 6'000.0));
}

TEST_CASE("far-touch fill: at ask1, capped at the touch size, on the next md only") {
  fixture f;
  f.place_on_next_book(A, 1000, 10.05, side_type::buy);
  f.h.on_md(book(A, t_open, 10.00, 500, 10.02, 300));
  const auto* o = f.h.order(1);
  REQUIRE(o);
  CHECK(o->accepted);
  CHECK(o->filled == 0);  // the placing book does not fill it
  CHECK(f.s.calls.back() == "changed 1 working");
  f.h.on_md(book(A, t_open + 3 * sec, 10.00, 500, 10.02, 300));
  CHECK(o->filled == 300);
  CHECK(o->filled_amount == doctest::Approx(300 * 10.02));  // at ask1, not at the 10.05 limit
  CHECK(o->state == order_state::working);
  CHECK(f.s.calls.back() == "trade 1 10.02 300");
  CHECK(f.h.position(A)->bought == 300);
  // frozen cash follows the leaves at the order's own price
  CHECK(f.h.asset().frozen_cash == doctest::Approx(700 * 10.05));
}

TEST_CASE("partial fill, then the rest on the next event; ack + terminal pushes only") {
  fixture f;
  f.place_on_next_book(A, 1000, 10.02, side_type::buy);
  f.h.on_md(book(A, t_open, 10.00, 500, 10.02, 300));
  f.h.on_md(book(A, t_open + 3 * sec, 10.00, 500, 10.02, 300));
  f.h.on_md(book(A, t_open + 6 * sec, 10.00, 500, 10.02, 5000));
  const auto* o = f.h.order(1);
  CHECK(o->filled == 1000);
  CHECK(o->state == order_state::filled);
  const std::vector<std::string> want = {"init", "changed 1 working", "trade 1 10.02 300", "trade 1 10.02 700",
                                         "changed 1 filled"};
  CHECK(f.s.calls == want);
  CHECK(f.events() == std::vector<std::string>{"NEW", "ACK", "FILL", "FILL", "FILLED"});
  CHECK(f.s.changes.back().avg_px() == doctest::Approx(10.02));
  CHECK(f.h.asset().frozen_cash == doctest::Approx(0.0));
  CHECK(f.h.cash() == doctest::Approx(1'000'000.0 - 1000 * 10.02));
  // a second order on the same side shares the touch: two buys, 300 at the touch, the first takes it all
  fixture g;
  g.s.on_book = [](scripted& st, const chrono::lv2&) {
    st.insert_order(A, 200, 10.02, side_type::buy);
    st.insert_order(A, 200, 10.02, side_type::buy);
    st.on_book = nullptr;
  };
  g.h.on_md(book(A, t_open, 10.00, 500, 10.02, 300));
  g.h.on_md(book(A, t_open + 3 * sec, 10.00, 500, 10.02, 300));
  CHECK(g.h.order(1)->filled == 200);
  CHECK(g.h.order(2)->filled == 100);
}

TEST_CASE("an order that does not cross rests unfilled") {
  fixture f;
  f.place_on_next_book(A, 1000, 10.01, side_type::buy);
  for (int i = 0; i < 5; ++i) f.h.on_md(book(A, t_open + i * 3 * sec, 10.00, 500, 10.02, 300));
  CHECK(f.h.order(1)->filled == 0);
  CHECK(f.h.order(1)->state == order_state::working);
  CHECK(f.h.working_orders() == 1);
  // a sell above the bid rests as well
  fixture g(0.0, {{A, 1000, 0, 1000, 10.0}});
  g.place_on_next_book(A, 500, 10.01, side_type::sell);
  for (int i = 0; i < 3; ++i) g.h.on_md(book(A, t_open + i * 3 * sec, 10.00, 500, 10.02, 300));
  CHECK(g.h.order(1)->filled == 0);
  CHECK(g.s.pos(A)->frozen_qty == 500);
  CHECK(g.s.pos(A)->sellable_qty == 500);
}

TEST_CASE("ttHold cancel: ack, then a canceled report with canceled_qty = leaves") {
  fixture f;
  const int64_t tt_hold = 6 * sec;
  f.s.on_book = [&](scripted& st, const chrono::lv2& q) {
    if (f.h.journal().empty()) st.insert_order(A, 1000, 10.02, side_type::buy);
    // the plugin's own sweep: cancel what is older than ttHold
    const auto* o = f.h.order(1);
    if (o && !o->finished() && q.local_ts - o->placed_ns >= tt_hold) {
      CHECK(st.cancel_order(1));
      CHECK_FALSE(st.cancel_order(1));  // one cancel in flight per order
    }
  };
  f.h.on_md(book(A, t_open, 10.00, 500, 10.02, 300));               // place
  f.h.on_md(book(A, t_open + 3 * sec, 10.00, 500, 10.02, 300));     // 300 filled
  f.h.on_md(book(A, t_open + 6 * sec, 10.00, 500, 10.03, 300));     // moved away: rests; 6 s old -> cancel
  f.h.on_md(book(A, t_open + 9 * sec, 10.00, 500, 10.02, 300));     // crosses again, but the order is gone
  const auto* o = f.h.order(1);
  CHECK(o->state == order_state::canceled);
  CHECK(o->canceled_qty == 700);
  CHECK(o->cancel_time_ns == t_open + 6 * sec + 10'000'000);
  const std::vector<std::string> want = {"init", "changed 1 working", "trade 1 10.02 300", "changed 1 canceled"};
  CHECK(f.s.calls == want);
  CHECK(f.s.changes.back().canceled_qty == 700);
  CHECK(f.s.changes.back().leaves_qty() == 0);
  CHECK(f.events() == std::vector<std::string>{"NEW", "ACK", "FILL", "CXL", "CANCELED"});
  CHECK(f.h.asset().frozen_cash == doctest::Approx(0.0));
  CHECK_FALSE(f.s.cancel_order(1));   // finished
  CHECK_FALSE(f.s.cancel_order(99));  // unknown
  // later books do not fill a canceled order
  f.h.on_md(book(A, t_open + 12 * sec, 10.00, 500, 10.02, 300));
  CHECK(o->filled == 300);
}

TEST_CASE("T+1: a sell beyond the opening sellable is rejected; today's buys are not sellable") {
  fixture f(1'000'000.0, {{A, 1000, 0, 800, 10.0}});
  f.s.on_book = [](scripted& st, const chrono::lv2&) {
    st.insert_order(A, 500, 10.02, side_type::buy);  // filled next book, not sellable today
    st.insert_order(A, 900, 9.00, side_type::sell);  // > 800 sellable
    st.on_book = nullptr;
  };
  f.h.on_md(book(A, t_open, 10.00, 5000, 10.02, 5000));
  f.h.on_md(book(A, t_open + 3 * sec, 10.00, 5000, 10.02, 5000));
  CHECK(f.h.order(1)->state == order_state::filled);
  const auto* r = f.h.order(2);
  CHECK(r->state == order_state::rejected);
  CHECK(r->reason.find("T+1 sellable short, capacity=800") != std::string::npos);
  // the reject is one push, no ack
  int pushes = 0;
  for (const auto& v : f.s.changes) pushes += v.idx == 2;
  CHECK(pushes == 1);
  const auto* p = f.s.pos(A);
  CHECK(p->today_qty == 500);
  CHECK(p->sellable_qty == 800);
  // selling the sellable 800 works and leaves 0 sellable though 1500 are held
  f.s.on_book = [](scripted& st, const chrono::lv2&) {
    st.insert_order(A, 800, 10.00, side_type::sell);
    st.insert_order(A, 100, 10.00, side_type::sell);  // nothing left to sell
    st.on_book = nullptr;
  };
  f.h.on_md(book(A, t_open + 6 * sec, 10.00, 5000, 10.02, 5000));
  f.h.on_md(book(A, t_open + 9 * sec, 10.00, 5000, 10.02, 5000));
  CHECK(f.h.order(3)->state == order_state::filled);
  CHECK(f.h.order(4)->state == order_state::rejected);
  CHECK(f.s.pos(A)->total_qty() == 700);
  CHECK(f.s.pos(A)->sellable_qty == 0);
}

TEST_CASE("lot rounding by board; below the minimum is rejected") {
  CHECK(mock_host::lot_rule_of("600000.SH").step == 100);
  CHECK(mock_host::lot_rule_of("688001.SH").min_qty == 200);
  CHECK(mock_host::lot_rule_of("300750.SZ").max_qty == 300'000);
  fixture f;
  f.s.on_book = [](scripted& st, const chrono::lv2& q) {
    if (q.symbol == A) {
      st.insert_order(A, 150, 10.02, side_type::buy);  // -> 100
      st.insert_order(A, 50, 10.02, side_type::buy);   // -> reject
    } else if (q.symbol == "688001.SH") {
      st.insert_order(q.symbol, 250, 10.02, side_type::buy);  // STAR: 250 stays
      st.insert_order(q.symbol, 150, 10.02, side_type::buy);  // below 200: reject
    } else {
      st.insert_order(q.symbol, 250, 10.02, side_type::buy);  // ChiNext: 200
    }
  };
  for (const char* s : {"600000.SH", "688001.SH", "300750.SZ"}) f.h.on_md(book(s, t_open, 10.00, 5000, 10.02, 5000));
  f.s.on_book = nullptr;
  for (const char* s : {"600000.SH", "688001.SH", "300750.SZ"}) f.h.on_md(book(s, t_open + 3 * sec, 10.00, 5000, 10.02, 5000));
  CHECK(f.h.order(1)->eff_qty == 100);
  CHECK(f.h.order(1)->state == order_state::filled);
  CHECK(f.s.changes.back().qty == 250);  // the view keeps the asked qty (chrono: strategy_order::qty)
  CHECK(f.h.order(2)->state == order_state::rejected);
  CHECK(f.h.order(3)->eff_qty == 250);
  CHECK(f.h.order(4)->state == order_state::rejected);
  CHECK(f.h.order(5)->eff_qty == 200);
}

TEST_CASE("limit band, cash and no-md rejects") {
  fixture f(5'000.0);
  f.s.on_book = [](scripted& st, const chrono::lv2&) {
    st.insert_order(A, 100, 11.5, side_type::buy);         // above up limit 11
    st.insert_order(A, 1000, 10.02, side_type::buy);       // 10020 > 5000 cash
    st.insert_order("000002.SZ", 100, 10, side_type::buy);  // no md for it yet
    st.insert_order(A, 400, 10.02, side_type::buy);        // fits
    st.on_book = nullptr;
  };
  f.h.on_md(book(A, t_open, 10.00, 5000, 10.02, 5000));
  CHECK(f.h.order(1)->reason.find("above up limit") != std::string::npos);
  CHECK(f.h.order(2)->reason.find("buying power short") != std::string::npos);
  CHECK(f.h.order(3)->reason.find("not in instrument book") != std::string::npos);
  CHECK(f.h.order(4)->accepted);
  // no band (0) lets any price through
  fixture g;
  g.place_on_next_book(A, 100, 30.0, side_type::buy);
  g.h.on_md(book(A, t_open, 10.00, 5000, 10.02, 5000, 0.0, 0.0));
  CHECK(g.h.order(1)->accepted);
}

TEST_CASE("the clock and signals: seq from 1, merged after md on a tie, logical time only") {
  struct sig_rec final : chrono::strat::strategy {
    std::vector<std::pair<uint64_t, int64_t>> got;
    std::vector<std::string> order;
    void on_signal(chrono::signal&& s) noexcept override {
      got.emplace_back(s.seq, s.recv_ts_ns);
      order.push_back("sig");
    }
    void on_lv2(const chrono::lv2&) noexcept override { order.push_back("md"); }
  } s;
  host_t h(mock_host::host_config{"t", 0.0, {}, 2});
  h.attach(&s);
  h.start();
  std::vector<md_record> md = {book(A, t_open, 10, 100, 10.01, 100)};
  mock_host::sig_record g{};
  g.recv_ns = md[0].local_ns;  // same time as the book
  g.md_recv_ts_ns = md[0].local_ns;
  mock_host::set_symbol(g.symbol, A);
  mock_host::sig_record g2 = g;
  g2.recv_ns += sec;
  mock_host::vector_md_source ms(md);
  mock_host::vector_sig_source ss({g, g2});
  h.run(ms, ss);
  CHECK(s.order == std::vector<std::string>{"md", "sig", "sig"});
  CHECK(s.got[0].first == 1);
  CHECK(s.got[1].first == 2);
  CHECK(h.now() == g2.recv_ns);
}

TEST_CASE("synthetic day is deterministic and survives a file round trip") {
  mock_host::synthetic_config c;
  c.end_hhmmss = 94000;
  std::vector<md_record> a, b;
  std::vector<mock_host::sig_record> sa, sb;
  mock_host::synthetic_day(c, a, sa);
  mock_host::synthetic_day(c, b, sb);
  REQUIRE(a.size() == b.size());
  CHECK(std::memcmp(a.data(), b.data(), a.size() * sizeof(md_record)) == 0);
  CHECK(sa.size() == sb.size());
  CHECK(!sa.empty());
  const auto dir = std::filesystem::temp_directory_path() / "mock_host_test";
  std::filesystem::create_directories(dir);
  mock_host::write_md_file((dir / "md.bin").string(), a);
  mock_host::write_sig_file((dir / "sig.bin").string(), sa);
  mock_host::md_file_source mf((dir / "md.bin").string());
  md_record r{};
  std::size_t n = 0;
  while (mf.next(r)) {
    CHECK(std::memcmp(&r, &a[n], sizeof(r)) == 0);
    ++n;
  }
  CHECK(n == a.size());
  CHECK(mock_host::format_ns(a.front().exch_ns) == "09:30:00.000");
  CHECK_THROWS(mock_host::sig_file_source((dir / "md.bin").string()));  // wrong kind
}

#if defined(RUN_S_SO) && defined(RUN_S_DIR)
namespace {

struct e2e_result {
  std::vector<mock_host::journal_row> journal;
  mock_host::host_stats stats;
  std::size_t working = 0;
};

// one synthetic day of the real run_s.so: 3 stocks, holding 10000 each, base 5000 (a gap to close)
e2e_result run_plugin(const std::string& params_json, const std::string& out_name) {
  const auto dir = std::filesystem::temp_directory_path() / "mock_host_test" / out_name;
  std::filesystem::create_directories(dir);
  mock_host::host_config cfg;
  cfg.strategy_id = "run_s";
  cfg.capital = 2'000'000.0;
  host_t h(cfg);
  std::FILE* log = std::fopen((dir / "plugin.log").string().c_str(), "w");
  h.set_log_file(log);
  mock_host::synthetic_config sc;  // 600000.SH 000001.SZ 688001.SH, 20261204 = the example config's date
  std::vector<mock_host::holding_row> rows;
  std::map<std::string, int64_t> base;
  for (const auto& s : sc.symbols) {
    rows.push_back({s, 10'000, 0, 10'000, 10.0});
    base[s] = 5'000;
  }
  h.set_holdings(rows);
  h.set_base(base);
  std::string why;
  const bool loaded = h.load_plugin(RUN_S_SO, "run_s", params_json, std::string(RUN_S_DIR) + "/config2_HS300.example.json", why);
  INFO(why);
  REQUIRE(loaded);
  h.start();
  std::vector<md_record> md;
  std::vector<mock_host::sig_record> sig;
  mock_host::synthetic_day(sc, md, sig);
  mock_host::vector_md_source ms(std::move(md));
  mock_host::vector_sig_source ss(std::move(sig));
  h.run(ms, ss);
  h.write_outputs(dir.string());
  h.set_log_file(nullptr);
  std::fclose(log);
  MESSAGE(out_name << ": orders " << h.stats().orders << " rejects " << h.stats().rejects << " fills "
                   << h.stats().fills << " canceled " << h.stats().cancels << " working " << h.working_orders()
                   << " plugin warn/error " << h.stats().log_lines[3] << "/" << h.stats().log_lines[4] << " -> "
                   << dir.string());
  return {h.journal(), h.stats(), h.working_orders()};
}

bool same(const std::vector<mock_host::journal_row>& a, const std::vector<mock_host::journal_row>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i)
    if (a[i].ts_ns != b[i].ts_ns || std::strcmp(a[i].event, b[i].event) != 0 || a[i].idx != b[i].idx ||
        a[i].px != b[i].px || a[i].qty != b[i].qty || a[i].fill_qty != b[i].fill_qty)
      return false;
  return true;
}

}  // namespace

TEST_CASE("e2e: the real run_s.so (example config, size_mode fit) loads and trades a synthetic day") {
  const e2e_result r = run_plugin("", "e2e_fit");
  CHECK(r.stats.orders >= 1);
  CHECK(r.stats.fills >= 1);
  CHECK(r.stats.log_lines[4] == 0);  // no ERROR
  CHECK(same(r.journal, run_plugin("", "e2e_fit_again").journal));  // deterministic
}

TEST_CASE("e2e: run_s size_mode pm (PM's code path) with the example config and sc.p3") {
  const auto dir = std::filesystem::temp_directory_path() / "mock_host_test";
  std::filesystem::create_directories(dir);
  const std::string daily = (dir / "daily.csv").string();
  {
    std::ofstream f(daily);
    f << "symbol,mb,vr,msr\n600000.SH,200,0.02,0.001\n000001.SZ,200,0.02,0.001\n688001.SH,200,0.02,0.001\n";
  }
  const std::string params = std::string("{\"size_mode\":\"pm\",\"daily_csv\":\"") + daily + "\",\"alg_cfg\":\"" +
                             RUN_S_DIR + "/sc.p3.example.json\"}";
  const e2e_result r = run_plugin(params, "e2e_pm");
  CHECK(r.stats.orders >= 1);
  CHECK(r.stats.log_lines[4] == 0);  // no ERROR (a missing required key would log ERROR + REFUSED TO START)
  CHECK(same(r.journal, run_plugin(params, "e2e_pm_again").journal));
}
#endif
