// pmhost: our own minimal host for PM's policy (libCtePolicyBTE.so), replacing policyserver_bin + the vendor BTE reader.
// It loads PM's own libqtapi.so (the IPolicy base: message queue, policy thread) and the policy, hands it a stub md,
// and feeds one day of our lake ring files (research/engine/lake_rings.py) straight into the policy's base callbacks,
// in BTE's lock-step: one record, then wait for the policy's StockMDProcessed (= our stub's Next) before the next.
// Isolation without a user namespace (22 has user.max_user_namespaces = 0): seccomp allows socket(AF_UNIX) only, so
// PM's signal goes to a UDS sink (signal.json type != "tcp") and nothing can reach a network; rlimits cap memory / files.
//
// Usage (cwd = the exec copy, LD_LIBRARY_PATH=./lib):
//   pmhost --md-ring R --ot-ring R --day YYYYMMDD [--so ./libCtePolicyBTE.so] [--config ./cfg.json] [--name cte]
//          [--tie md|ot] [--mem-gb N] [--fsize-gb N] [--nofile N] [--ack-timeout-s 120]
// --tie: which ring goes first when a snapshot and an order / trade carry the same receive time (BTE's rule is
// being confirmed against PM's received sequence; the acceptance run tries both)
//
// Wiring read from PM's binaries (2026-12-17): policyserver_bin's Load does SetSOFile, SetName, SetAutoStart,
// SetAttr("_autostart") and per <param> SetAttr(name, value) + OnSetParam (a stub in PM), OnSetStockMD, Start; PM reads
// config_path through the base attributes. PM overrides Init (9), OnStarted (14), OnNewStockMD (18), OnNewStockL2OT (20);
// the data callbacks 1 / 3 are libqtapi's base, which queue the record for the policy thread.
#include <errno.h>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "md_field.hpp"
#include "qtapi_abi.hpp"

namespace {

[[noreturn]] void die(const std::string& m) {
    std::fprintf(stderr, "pmhost: FATAL %s\n", m.c_str());
    std::exit(2);
}

void say(const std::string& m) { std::fprintf(stderr, "pmhost: %s\n", m.c_str()); }

struct args {
    std::string so = "./libCtePolicyBTE.so", config = "./cfg.json", name = "cte", md_ring, ot_ring;
    int day = 0;
    bool tie_md_first = true;
    double mem_gb = 0, fsize_gb = 0;
    long nofile = 0, ack_timeout_s = 120;
};

args parse(int argc, char** argv) {
    args a;
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) die("missing value for " + s);
            return argv[++i];
        };
        if (s == "--so") a.so = next();
        else if (s == "--config") a.config = next();
        else if (s == "--name") a.name = next();
        else if (s == "--md-ring") a.md_ring = next();
        else if (s == "--ot-ring") a.ot_ring = next();
        else if (s == "--day") a.day = std::atoi(next().c_str());
        else if (s == "--mem-gb") a.mem_gb = std::atof(next().c_str());
        else if (s == "--fsize-gb") a.fsize_gb = std::atof(next().c_str());
        else if (s == "--nofile") a.nofile = std::atol(next().c_str());
        else if (s == "--tie") {
            const std::string v = next();
            if (v != "md" && v != "ot") die("--tie must be md or ot");
            a.tie_md_first = v == "md";
        } else if (s == "--ack-timeout-s") a.ack_timeout_s = std::atol(next().c_str());
        else die("unknown arg " + s);
    }
    if (a.md_ring.empty() || a.ot_ring.empty() || a.day < 19000101) die("--md-ring, --ot-ring and --day are required");
    return a;
}

void set_limit(int res, rlim_t v, const char* name) {
    if (v == 0) return;
    rlimit r{v, v};
    if (setrlimit(res, &r) != 0) die(std::string("setrlimit ") + name + ": " + std::strerror(errno));
}

// socket(family != AF_UNIX) -> EACCES, io_uring_setup -> ENOSYS, all else allowed; TSYNC + inheritance cover every thread
void install_seccomp() {
    sock_filter f[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, arch)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_io_uring_setup, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | ENOSYS),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_socket, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0])),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AF_UNIX, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EACCES),
    };
    sock_fprog prog{static_cast<unsigned short>(sizeof f / sizeof f[0]), f};
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) die(std::string("no_new_privs: ") + std::strerror(errno));
    if (syscall(__NR_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &prog) != 0)
        die(std::string("seccomp: ") + std::strerror(errno));
    const int s4 = socket(AF_INET, SOCK_STREAM, 0);
    if (s4 >= 0 || errno != EACCES) die("seccomp check: AF_INET socket was not refused");
    const int su = socket(AF_UNIX, SOCK_STREAM, 0);
    if (su < 0) die("seccomp check: AF_UNIX socket refused");
    close(su);
    say("seccomp on: AF_UNIX only");
}

// one ring file mapped read-only: header + count records of slot bytes
struct ring {
    const std::uint8_t* base = nullptr;
    std::uint64_t count = 0, slot = 0;
    const std::uint8_t* at(std::uint64_t i) const { return base + pmhost::ring_header + i * slot; }
};

ring map_ring(const std::string& path, std::uint64_t want_slot) {
    const int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) die("open " + path + ": " + std::strerror(errno));
    struct stat st{};
    fstat(fd, &st);
    void* p = mmap(nullptr, static_cast<std::size_t>(st.st_size), PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd, 0);
    close(fd);
    if (p == MAP_FAILED) die("mmap " + path);
    ring r;
    r.base = static_cast<const std::uint8_t*>(p);
    std::memcpy(&r.count, r.base + pmhost::ring_count_at, 8);
    std::memcpy(&r.slot, r.base + pmhost::ring_slot_bytes_at, 8);
    if (r.slot != want_slot) die(path + ": slot is " + std::to_string(r.slot) + " bytes, expected " + std::to_string(want_slot));
    if (pmhost::ring_header + r.count * r.slot > static_cast<std::uint64_t>(st.st_size)) die(path + ": count past the file end");
    return r;
}

// the md PM's policy is handed: it records what the policy subscribes and turns each StockMDProcessed (Next) into an ack
class stub_md final : public qtapi::IStockMD {
 public:
    void SetName(const char* n) override { name_ = n ? n : ""; }
    const char* GetName() override { return name_.c_str(); }
    void SetType(const char* t) override { type_ = t ? t : ""; }
    const char* GetType() override { return type_.c_str(); }
    int Login(const char*, const char*, char* err, int errlen) override {
        if (err && errlen > 0) err[0] = '\0';
        return 0;
    }
    int SubscribeMarketData(const std::string& sym, qtapi::IMarketDataListener*) override {
        std::lock_guard<std::mutex> g(mu_);
        subs_.insert(sym);
        return 0;
    }
    int SubscribeMarketData(const std::vector<std::string>& syms, qtapi::IMarketDataListener*) override {
        std::lock_guard<std::mutex> g(mu_);
        subs_.insert(syms.begin(), syms.end());
        return 0;
    }
    int Unsubscribe(qtapi::IMarketDataListener*) override { return 0; }
    void Start() override {}
    bool Finished() override { return finished_; }
    void Next() override {
        std::lock_guard<std::mutex> g(mu_);
        ++acks_;
        cv_.notify_one();
    }
    void Stop() override {}
    void Release() override {}

    // wait until the policy has acked `n` records in total; false on timeout
    bool wait_acks(std::uint64_t n, long timeout_s) {
        std::unique_lock<std::mutex> g(mu_);
        return cv_.wait_for(g, std::chrono::seconds(timeout_s), [&] { return acks_ >= n; });
    }
    bool subscribed(const char* sym) {
        std::lock_guard<std::mutex> g(mu_);
        return subs_.count(sym) != 0;
    }
    std::size_t n_subs() {
        std::lock_guard<std::mutex> g(mu_);
        return subs_.size();
    }
    void finish() { finished_ = true; }

 private:
    std::string name_ = "md", type_ = "pmhost";
    std::mutex mu_;
    std::condition_variable cv_;
    std::set<std::string> subs_;
    std::uint64_t acks_ = 0;
    bool finished_ = false;
};

}  // namespace

int main(int argc, char** argv) {
    using namespace qtapi_abi;
    const args a = parse(argc, argv);
    if (!pmhost::md_field_calibrated) die("md_field.hpp is not calibrated against PM's BTE reader yet");

    set_limit(RLIMIT_AS, static_cast<rlim_t>(a.mem_gb * (1ull << 30)), "address space");
    set_limit(RLIMIT_FSIZE, static_cast<rlim_t>(a.fsize_gb * (1ull << 30)), "file size");
    set_limit(RLIMIT_NOFILE, static_cast<rlim_t>(a.nofile), "open files");
    install_seccomp();  // before any vendor or PM code is loaded

    const ring md_r = map_ring(a.md_ring, pmhost::md_slot), ot_r = map_ring(a.ot_ring, pmhost::ot_slot);
    say("rings: " + std::to_string(md_r.count) + " snapshots, " + std::to_string(ot_r.count) + " order/trade records");

    void* qt = dlopen("libqtapi.so", RTLD_NOW | RTLD_GLOBAL);  // the IPolicy base PM's 32 imports resolve against
    if (!qt) die(std::string("dlopen libqtapi.so: ") + dlerror());
    check_layout(qt);
    void* pol = dlopen(a.so.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!pol) die(std::string("dlopen policy: ") + dlerror());
    auto create_policy = reinterpret_cast<qtapi::IPolicy* (*)()>(need(pol, "CreatePolicy"));

    stub_md md;
    qtapi::IPolicy* policy = create_policy();
    if (!policy) die("CreatePolicy returned null");
    void* pv = policy;  // vcall takes the object address
    set_so_file(qt, policy, a.so.c_str());
    set_name(qt, policy, a.name.c_str());
    set_auto_start(qt, policy, false);
    set_attr(qt, policy, "_autostart", "false");
    set_attr(qt, policy, "config_path", a.config.c_str());
    vcall<void>(pv, policy_slot::on_set_param, "config_path", a.config.c_str());
    vcall<void>(pv, policy_slot::on_set_stock_md, static_cast<qtapi::IStockMD*>(&md));
    vcall<void>(pv, policy_slot::init);
    vcall<void>(pv, policy_slot::on_started);
    start(qt, policy);  // the policy thread: dequeues what the base callbacks queue, calls PM's OnNew*
    say("policy started, " + std::to_string(md.n_subs()) + " symbols subscribed");

    // the day: merged by local (receive) time, only subscribed symbols, one record at a time
    const int day = a.day;
    vcall<void>(pv, policy_slot::switch_trading_day, &day);
    std::vector<std::uint8_t> md_buf(pmhost::md_field_bytes), ot_buf(pmhost::l2ot_field_bytes);
    std::uint64_t i = 0, j = 0, fed = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (i < md_r.count || j < ot_r.count) {
        bool take_md = j >= ot_r.count;
        if (!take_md && i < md_r.count) {
            const std::int64_t tm = pmhost::md_local_ns(md_r.at(i)), to = pmhost::ot_local_ns(ot_r.at(j));
            take_md = tm < to || (tm == to && a.tie_md_first);
        }
        if (take_md) {
            const std::uint8_t* r = md_r.at(i++);
            if (!md.subscribed(pmhost::md_symbol(r))) continue;
            pmhost::fill_md(r, md_buf.data());
            vcall<void>(pv, policy_slot::on_stock_md, static_cast<const void*>(md_buf.data()));
        } else {
            const std::uint8_t* r = ot_r.at(j++);
            std::uint32_t type;
            std::memcpy(&type, r, 4);
            if (!md.subscribed(pmhost::ot_symbol(r, type == 13))) continue;  // 12 = order, 13 = trade (lake_rings)
            pmhost::fill_l2ot(r, ot_buf.data());
            vcall<void>(pv, policy_slot::on_stock_l2ot, static_cast<const void*>(ot_buf.data()));
        }
        if (!md.wait_acks(++fed, a.ack_timeout_s)) die("no StockMDProcessed for record " + std::to_string(fed));
    }
    md.finish();  // BTE never calls EndTradingDay; it only stops delivering
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    say("fed " + std::to_string(fed) + " records in " + std::to_string(secs) + " s; stopping");

    // as policyserver_bin: IPolicy::Stop, a pause, then a normal return from main (PM's alpha writer is reached through a
    // callback table, not a policy slot, so exit handlers must run: never _Exit)
    stop(qt, policy);
    sleep(2);
    say("bye");
    return 0;  // a normal exit: atexit handlers and static destructors run, as after policyserver_bin's main
}
