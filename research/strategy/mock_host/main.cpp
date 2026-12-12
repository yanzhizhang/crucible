// mock_host driver: load a strategy plugin, feed it one day of md + signals, write orders / positions / account.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <sstream>
#include <string>

#include "host.hpp"
#include "md.hpp"

namespace {

const char* usage =
    "usage: mock_host --plugin run_s.so --holding holding.csv --capital 10000000 --out DIR\n"
    "                 (--md md.bin [--signals sig.bin] | --synthetic [synthetic options])\n"
    "  --type run_s              strategy type the plugin must provide (default run_s)\n"
    "  --strategy-id ID          (default: the type)\n"
    "  --params FILE             params_path handed to the plugin (e.g. PM's config2_HS300.json)\n"
    "  --params-json JSON        inline params handed to the plugin (applied before --params by run_s)\n"
    "  --base FILE               base_position csv: sid,pos_adj\n"
    "  --commission-bps X        both sides (default 0)\n"
    "  --stamp-bps X             sells (default 0)\n"
    "  --log-level L             trace|debug|info|warn|error (default info) for DIR/plugin.log\n"
    "chrono risk rules (off unless given):\n"
    "  --trading-window W        chrono trading_window: local HHMM windows [begin, end), e.g. 930-1130,1300-1457\n"
    "                            ('default' = that string)\n"
    "  --order-rate R            chrono order_rate: R orders+cancels per second, token bucket of --order-burst\n"
    "  --order-burst N           bucket size and opening tokens (default 0 = never refills, as chrono)\n"
    "broker cancel failures (off unless given; first match wins, rejects before timeouts):\n"
    "  --cancel-reject-every N   every Nth cancel sent is rejected (on_error_cancel not_cancelable)\n"
    "  --cancel-reject-symbols A,B  every cancel on these symbols is rejected\n"
    "  --cancel-reject-prob P    a cancel is rejected with probability P (seeded)\n"
    "  --cancel-timeout-every N  every Nth cancel sent gets no answer (on_error_cancel timeout after the ack timeout)\n"
    "  --cancel-timeout-symbols A,B  every cancel on these symbols gets no answer\n"
    "  --cancel-timeout-prob P   a cancel gets no answer with probability P (seeded)\n"
    "  --cancel-ack-timeout-ms N chrono order_watch cancel_ack_timeout_ms (default 2000)\n"
    "  --cancel-seed N           seed of the probability draws (default 1)\n"
    "synthetic options: --date YYYYMMDD --symbols A,B,C --seed N --interval-ms N --alpha-scale X --signal-prob P\n"
    "                   --start HHMMSS --end HHMMSS --dump-synthetic (writes DIR/md.bin and DIR/sig.bin)\n";

std::vector<std::string> split_list(const std::string& s) {
  std::vector<std::string> out;
  std::istringstream ss(s);
  for (std::string x; std::getline(ss, x, ',');)
    if (!x.empty()) out.push_back(x);
  return out;
}

int level_of(const std::string& s) {
  static const std::map<std::string, int> m = {{"trace", 0}, {"debug", 1}, {"info", 2}, {"warn", 3}, {"error", 4}};
  const auto it = m.find(s);
  return it == m.end() ? 2 : it->second;
}

}  // namespace

int main(int argc, char** argv) {
  std::map<std::string, std::string> a;
  for (int i = 1; i < argc; ++i) {
    std::string k = argv[i];
    if (k == "-h" || k == "--help") {
      std::fputs(usage, stdout);
      return 0;
    }
    if (k.rfind("--", 0) != 0) {
      std::fprintf(stderr, "unexpected argument %s\n%s", k.c_str(), usage);
      return 2;
    }
    k = k.substr(2);
    if (k == "synthetic" || k == "dump-synthetic") {
      a[k] = "1";
    } else if (i + 1 < argc) {
      a[k] = argv[++i];
    } else {
      std::fprintf(stderr, "--%s needs a value\n", k.c_str());
      return 2;
    }
  }
  const auto get = [&](const char* k, const std::string& d = {}) {
    const auto it = a.find(k);
    return it == a.end() ? d : it->second;
  };
  if (get("plugin").empty() || get("holding").empty() || get("out").empty() ||
      (get("md").empty() == get("synthetic").empty())) {
    std::fputs(usage, stderr);
    return 2;
  }
  try {
    const std::string out = get("out");
    std::filesystem::create_directories(out);
    mock_host::host_config cfg;
    const std::string type = get("type", "run_s");
    cfg.strategy_id = get("strategy-id", type);
    cfg.capital = std::stod(get("capital", "0"));
    cfg.fees.commission_rate = std::stod(get("commission-bps", "0")) * 1e-4;
    cfg.fees.stamp_rate = std::stod(get("stamp-bps", "0")) * 1e-4;
    cfg.log_floor = level_of(get("log-level", "info"));
    if (!get("trading-window").empty()) {
      cfg.risk.trading_window = true;
      if (get("trading-window") != "default") cfg.risk.windows = get("trading-window");
    }
    if (!get("order-rate").empty()) {
      cfg.risk.order_rate = true;
      cfg.risk.max_orders_per_sec = std::stod(get("order-rate"));
      cfg.risk.burst = std::stoi(get("order-burst", "0"));
    }
    mock_host::cancel_fail_config& cf = cfg.cancel_fail;
    cf.reject_every = std::stoull(get("cancel-reject-every", "0"));
    cf.timeout_every = std::stoull(get("cancel-timeout-every", "0"));
    cf.reject_symbols = split_list(get("cancel-reject-symbols"));
    cf.timeout_symbols = split_list(get("cancel-timeout-symbols"));
    cf.reject_prob = std::stod(get("cancel-reject-prob", "0"));
    cf.timeout_prob = std::stod(get("cancel-timeout-prob", "0"));
    cf.ack_timeout_ms = std::stoll(get("cancel-ack-timeout-ms", "2000"));
    cf.seed = std::stoull(get("cancel-seed", "1"));

    std::FILE* log = std::fopen((out + "/plugin.log").c_str(), "w");
    mock_host::mock_host host(cfg);
    host.set_log_file(log);

    std::string why;
    std::vector<mock_host::holding_row> rows;
    if (!mock_host::load_holding_csv(get("holding"), rows, why)) throw std::runtime_error(why);
    host.set_holdings(rows);
    if (!get("base").empty()) {
      std::map<std::string, int64_t> base;
      if (!mock_host::load_base_csv(get("base"), base, why)) throw std::runtime_error(why);
      host.set_base(base);
    }
    if (!host.load_plugin(get("plugin"), type, get("params-json"), get("params"), why)) throw std::runtime_error(why);
    host.start();

    if (!get("synthetic").empty()) {
      mock_host::synthetic_config sc;
      sc.date = get("date", sc.date);
      if (!get("symbols").empty()) sc.symbols = split_list(get("symbols"));
      sc.seed = std::stoull(get("seed", "1"));
      sc.interval_ms = std::stoll(get("interval-ms", "3000"));
      sc.alpha_scale = std::stod(get("alpha-scale", "0.002"));
      sc.signal_prob = std::stod(get("signal-prob", "0.5"));
      sc.start_hhmmss = std::stoll(get("start", "93000"));
      sc.end_hhmmss = std::stoll(get("end", "150000"));
      std::vector<mock_host::md_record> md;
      std::vector<mock_host::sig_record> sig;
      mock_host::synthetic_day(sc, md, sig);
      if (!get("dump-synthetic").empty()) {
        mock_host::write_md_file(out + "/md.bin", md);
        mock_host::write_sig_file(out + "/sig.bin", sig);
      }
      mock_host::vector_md_source ms(std::move(md));
      mock_host::vector_sig_source ss(std::move(sig));
      host.run(ms, ss);
    } else {
      mock_host::md_file_source ms(get("md"));
      if (get("signals").empty()) {
        mock_host::vector_sig_source ss({});
        host.run(ms, ss);
      } else {
        mock_host::sig_file_source ss(get("signals"));
        host.run(ms, ss);
      }
    }
    host.write_outputs(out);
    const auto& s = host.stats();
    std::printf("mock_host: md %llu signals %llu orders %llu rejects %llu fills %llu canceled %llu working %zu -> %s\n",
                static_cast<unsigned long long>(s.md), static_cast<unsigned long long>(s.signals),
                static_cast<unsigned long long>(s.orders), static_cast<unsigned long long>(s.rejects),
                static_cast<unsigned long long>(s.fills), static_cast<unsigned long long>(s.cancels),
                host.working_orders(), out.c_str());
    if (log) std::fclose(log);
    host.set_log_file(nullptr);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "mock_host: %s\n", e.what());
    return 1;
  }
  return 0;
}
