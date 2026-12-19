// pmhost: our own minimal host for PM's policy (libCtePolicyBTE.so), replacing policyserver_bin + the vendor BTE reader.
// It loads PM's own libqtapi.so (the IPolicy base: message queue, policy thread) and the policy, hands it a stub md,
// and feeds one day of the lake, streamed by research/engine/lake_rings.py --stream (two FIFOs, nothing stored on
// disk), straight into the policy's base callbacks,
// in BTE's lock-step: one record, then wait for the policy's StockMDProcessed (= our stub's Next) before the next.
// Isolation without a user namespace (22 has user.max_user_namespaces = 0): seccomp allows socket(AF_UNIX) only, so
// PM's signal goes to a UDS sink (signal.json type != "tcp") and nothing can reach a network; rlimits cap memory / files.
//
// Usage (cwd = the exec copy, LD_LIBRARY_PATH=./lib):
//   pmhost --md-ring <out>/md.fifo --ot-ring <out>/ot.fifo --day YYYYMMDD [--so ./libCtePolicyBTE.so] [--config ./cfg.json] [--name cte]
//          [--mode direct|queue] [--tie md|ot] [--started] [--no-init] [--mem-gb N] [--fsize-gb N] [--nofile N]
//          [--cpu-base B [--cpu-fold K]] [--trace-threads] [--trace-throw] [--pool-workers N] [--buf-slots N]
// --buf-slots N: fill each record into one of N rotating buffers instead of one reused buffer (default 1 = as before);
//   tests whether PM reads a record after its callback returned (a worker pool holding the pointer).
// --trace-throw: every C++ throw (and std::__throw_out_of_range) is logged with its type and <lib>+offset frames, then
//   thrown unchanged.
// --pool-workers N: PM builds its hAlpha worker pool with a hardcoded 20 (cmp $0x14 at +0x14cc83, found with
//   --trace-threads: 20 creates of state vptr +0x1b2298 from +0x14cc55 / +0x14cd6b); N rewrites that immediate in memory.
// The defaults are the accepted setup: 1208 alpha.parquet md5-equal to a vendor-host replay (74a905cf, 2026-12-17,
// direct / tie md / Init by pmhost / OnStarted left to the policy thread, ~6 min, 3.9 GB).
// --mode direct (default): PM's own OnNewStockMD / OnNewStockL2OT (18 / 20) are called on the feeder thread.
// --mode queue: records go through libqtapi's base callbacks (1 / 3) to the policy thread, one at a time, each waiting
//   for PM's StockMDProcessed; a record the base would drop (_IsFocus false) is not fed.
// OnStarted: libqtapi's policy thread (PolicyThreadProc) calls the override itself after IPolicy::Start, so pmhost does
//   not (--started forces a second call, which doubles PM's set-up and breaks the run); nothing calls Init in the vendor
//   flow, pmhost calls it (--no-init skips it). pmhost waits for the policy's subscriptions to settle before it feeds.
// --cpu-base B: PM pins its workers to CPUs n/2 .. n/2+19 (and n/2-2, plus its log thread) from sysconf, so every run
//   lands on the same cores. pmhost exports its own pthread_setaffinity_np / sched_setaffinity (an executable's dynamic
//   symbols win over glibc's for PM's PLT calls) and shifts every requested CPU by B - n/2 (mod n). taskset cannot do
//   this: a thread may widen its own mask. Give concurrent runs disjoint blocks, e.g. --cpu-base 2 / 26 / 50 / 74.
//   --cpu-fold K also folds the shifted CPUs onto B .. B+K-1 (B + (cpu - B) mod K): PM's 22 pinned threads on K cores.
// --tie: which ring goes first when a snapshot and an order / trade carry the same receive time (BTE's rule is
// being confirmed against PM's received sequence; the acceptance run tries both)
//
// Wiring read from PM's binaries (2026-12-17): policyserver_bin's Load does SetSOFile, SetName, SetAutoStart,
// SetAttr("_autostart") and per <param> SetAttr(name, value) + OnSetParam (a stub in PM), OnSetStockMD, Start; PM reads
// config_path through the base attributes. PM overrides Init (9), OnStarted (14), OnNewStockMD (18), OnNewStockL2OT (20);
// the data callbacks 1 / 3 are libqtapi's base, which queue the record for the policy thread.
#include <dlfcn.h>
#include <execinfo.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <typeinfo>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "md_field.hpp"
#include "qtapi_abi.hpp"

// CPU remap for PM's own pinning (--cpu-base); -1 = off
static int g_cpu_shift_on = 0, g_cpu_shift = 0, g_ncpu = 0, g_cpu_base = 0, g_cpu_fold = 0;  // fold K: onto base .. base+K-1
static std::atomic<int> g_cpu_logged{0};

static void remap_set(std::size_t size, const cpu_set_t* in, cpu_set_t* out) {
    CPU_ZERO_S(size, out);
    for (int c = 0; c < static_cast<int>(size * 8); ++c) {
        if (!CPU_ISSET_S(c, size, in)) continue;
        const int sh = ((c + g_cpu_shift) % g_ncpu + g_ncpu) % g_ncpu;
        const int to = g_cpu_fold > 0 ? g_cpu_base + ((sh - g_cpu_base) % g_cpu_fold + g_cpu_fold) % g_cpu_fold : sh;
        CPU_SET_S(to, size, out);
        if (g_cpu_logged.fetch_add(1) < 64) std::fprintf(stderr, "pmhost: pin cpu %d -> %d\n", c, to);
    }
}

extern "C" __attribute__((visibility("default"))) int pthread_setaffinity_np(pthread_t t, std::size_t size, const cpu_set_t* set) {
    using fn = int (*)(pthread_t, std::size_t, const cpu_set_t*);
    static const fn real = reinterpret_cast<fn>(dlsym(RTLD_NEXT, "pthread_setaffinity_np"));
    if (!g_cpu_shift_on || !set) return real(t, size, set);
    std::vector<unsigned char> buf(size);
    auto* out = reinterpret_cast<cpu_set_t*>(buf.data());
    remap_set(size, set, out);
    return real(t, size, out);
}

extern "C" __attribute__((visibility("default"))) int sched_setaffinity(pid_t pid, std::size_t size, const cpu_set_t* set) {
    using fn = int (*)(pid_t, std::size_t, const cpu_set_t*);
    static const fn real = reinterpret_cast<fn>(dlsym(RTLD_NEXT, "sched_setaffinity"));
    if (!g_cpu_shift_on || !set) return real(pid, size, set);
    std::vector<unsigned char> buf(size);
    auto* out = reinterpret_cast<cpu_set_t*>(buf.data());
    remap_set(size, set, out);
    return real(pid, size, out);
}


// --trace-threads: log every thread PM creates after the policy is loaded: the frames of the create call inside the
// policy .so (offsets from its load base) and the std::thread state's vptr (which _State_impl, i.e. which member runs)
static std::atomic<int> g_trace_threads{0};
static std::uintptr_t g_pol_lo = 0, g_pol_hi = 0;
static std::atomic<int> g_thread_n{0};

extern "C" __attribute__((visibility("default"))) int pthread_create(pthread_t* t, const pthread_attr_t* attr,
                                                                     void* (*fn)(void*), void* arg) {
    using real_fn = int (*)(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
    static const real_fn real = reinterpret_cast<real_fn>(dlsym(RTLD_NEXT, "pthread_create"));
    // only std::thread creates (the immediate caller is libstdc++'s _M_start_thread, so arg is its _State*): any other
    // caller's arg is opaque, and unwinding from inside every create crashed the 1208 run at the parquet write (SIGSEGV)
    bool from_std_thread = false;
    if (g_trace_threads.load(std::memory_order_relaxed) && g_pol_lo) {
        Dl_info ci{};
        from_std_thread = dladdr(__builtin_return_address(0), &ci) && ci.dli_sname && std::strstr(ci.dli_sname, "_M_start_thread");
    }
    if (from_std_thread && g_thread_n.load(std::memory_order_relaxed) < 256) {
        const int k = g_thread_n.fetch_add(1);
        void* fr[12];
        const int n = backtrace(fr, 12);
        std::string line = "pmhost: thread " + std::to_string(k) + " frames";
        char b[48];
        for (int i = 1; i < n; ++i) {
            const auto a = reinterpret_cast<std::uintptr_t>(fr[i]);
            if (a >= g_pol_lo && a < g_pol_hi) { std::snprintf(b, sizeof b, " pol+0x%lx", static_cast<unsigned long>(a - g_pol_lo)); line += b; }
        }
        const auto vp = arg ? *reinterpret_cast<std::uintptr_t*>(arg) : 0;
        if (vp >= g_pol_lo && vp < g_pol_hi) { std::snprintf(b, sizeof b, " state_vptr pol+0x%lx", static_cast<unsigned long>(vp - g_pol_lo)); line += b; }
        std::fprintf(stderr, "%s\n", line.c_str());
    }
    return real(t, attr, fn, arg);
}


// --trace-throw: log every C++ throw (type, frames as <lib>+offset) and pass it on unchanged. __cxa_throw catches PM's
// own throws; std::__throw_out_of_range catches the ones libstdc++ raises for PM (e.g. unordered_map::at), which may
// reach __cxa_throw inside libstdc++ without a PLT call
static std::atomic<int> g_trace_throw{0};
static std::atomic<int> g_throw_n{0};

static void log_frames(const char* what, const char* type) {
    if (g_throw_n.fetch_add(1) >= 64) return;
    void* fr[24];
    const int n = backtrace(fr, 24);
    std::string line = std::string("pmhost: throw ") + what + " type " + (type ? type : "?") + " frames";
    char b[160];
    for (int i = 1; i < n; ++i) {
        Dl_info di{};
        if (dladdr(fr[i], &di) && di.dli_fname) {
            const char* base = std::strrchr(di.dli_fname, '/');
            std::snprintf(b, sizeof b, " %s+0x%lx", base ? base + 1 : di.dli_fname,
                          static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(fr[i]) - reinterpret_cast<std::uintptr_t>(di.dli_fbase)));
        } else {
            std::snprintf(b, sizeof b, " %p", fr[i]);
        }
        line += b;
    }
    std::fprintf(stderr, "%s\n", line.c_str());
}

// defined under another C++ name with the symbol given by asm: <cxxabi.h> may declare __cxa_throw with a different
// destructor-pointer type (calling-convention attribute), which a plain definition would conflict with
extern "C" __attribute__((visibility("default"), noreturn)) void pmhost_cxa_throw(void* obj, std::type_info* t, void (*dest)(void*))
    __asm__("__cxa_throw");
extern "C" void pmhost_cxa_throw(void* obj, std::type_info* t, void (*dest)(void*)) {
    using fn = void (*)(void*, std::type_info*, void (*)(void*));
    static const fn real = reinterpret_cast<fn>(dlsym(RTLD_NEXT, "__cxa_throw"));
    if (g_trace_throw.load(std::memory_order_relaxed)) log_frames("cxa", t ? t->name() : nullptr);
    real(obj, t, dest);
    __builtin_unreachable();
}

namespace std {
__attribute__((visibility("default"), noreturn)) void __throw_out_of_range(const char* msg) {
    using fn = void (*)(const char*);
    static const fn real = reinterpret_cast<fn>(dlsym(RTLD_NEXT, "_ZSt20__throw_out_of_rangePKc"));
    if (g_trace_throw.load(std::memory_order_relaxed)) log_frames(msg ? msg : "out_of_range", "std::out_of_range");
    real(msg);
    __builtin_unreachable();
}
}  // namespace std

namespace {

[[noreturn]] void die(const std::string& m) {
    std::fprintf(stderr, "pmhost: FATAL %s\n", m.c_str());
    std::exit(2);
}

void say(const std::string& m) { std::fprintf(stderr, "pmhost: %s\n", m.c_str()); }

struct args {
    std::string so = "./libCtePolicyBTE.so", config = "./cfg.json", name = "cte", md_ring, ot_ring;
    int day = 0;
    bool tie_md_first = true, direct = true, call_init = true, call_started = false, trace_threads = false;
    bool trace_throw = false;
    int pool_workers = 0;  // --pool-workers N: hAlpha worker count (PM: 20, an immediate)
    int cpu_base = -1;
    int cpu_fold = 0;
    double mem_gb = 0, fsize_gb = 0;
    long nofile = 0, ack_timeout_s = 120;
    int buf_slots = 1;  // --buf-slots N: records are filled into N rotating buffers (1 = one reused buffer, the old feed)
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
        else if (s == "--no-init") a.call_init = false;
        else if (s == "--no-started") a.call_started = false;
        else if (s == "--started") a.call_started = true;
        else if (s == "--cpu-base") a.cpu_base = std::atoi(next().c_str());
        else if (s == "--cpu-fold") a.cpu_fold = std::atoi(next().c_str());
        else if (s == "--trace-threads") a.trace_threads = true;
        else if (s == "--trace-throw") a.trace_throw = true;
        else if (s == "--pool-workers") a.pool_workers = std::atoi(next().c_str());
        else if (s == "--mode") {
            const std::string v = next();
            if (v != "queue" && v != "direct") die("--mode must be queue or direct");
            a.direct = v == "direct";
        } else if (s == "--tie") {
            const std::string v = next();
            if (v != "md" && v != "ot") die("--tie must be md or ot");
            a.tie_md_first = v == "md";
        } else if (s == "--ack-timeout-s") a.ack_timeout_s = std::atol(next().c_str());
        else if (s == "--buf-slots") a.buf_slots = std::max(1, std::atoi(next().c_str()));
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

// one ring stream read in order (a FIFO from lake_rings --stream, or a ring file): 128-byte header, then count records
class ring_reader {
 public:
    ring_reader(const std::string& path, std::uint64_t want_slot) : path_(path) {
        f_ = std::fopen(path.c_str(), "rb");  // a FIFO blocks here until lake_rings opens its end
        if (!f_) die("open " + path + ": " + std::strerror(errno));
        std::setvbuf(f_, nullptr, _IOFBF, 16 << 20);
        std::uint8_t head[pmhost::ring_header];
        if (std::fread(head, 1, sizeof head, f_) != sizeof head) die(path + ": short header");
        std::memcpy(&count_, head + pmhost::ring_count_at, 8);
        std::memcpy(&slot_, head + pmhost::ring_slot_bytes_at, 8);
        if (slot_ != want_slot) die(path + ": slot is " + std::to_string(slot_) + " bytes, expected " + std::to_string(want_slot));
        rec_.resize(slot_);
        load();
    }
    ~ring_reader() { if (f_) std::fclose(f_); }
    bool done() const { return pos_ >= count_; }
    const std::uint8_t* cur() const { return rec_.data(); }
    void advance() { ++pos_; load(); }
    std::uint64_t count() const { return count_; }

 private:
    void load() {
        if (pos_ < count_ && std::fread(rec_.data(), 1, slot_, f_) != slot_)
            die(path_ + ": stream ended at record " + std::to_string(pos_) + " of " + std::to_string(count_));
    }
    std::string path_;
    std::FILE* f_ = nullptr;
    std::uint64_t count_ = 0, slot_ = 0, pos_ = 0;
    std::vector<std::uint8_t> rec_;
};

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

// the record last handed to PM (lock-step: in queue mode it is the one PM is processing), printed if PM terminates
struct last_record {
    bool is_md = false;
    std::uint64_t n = 0;
    std::int64_t local_ns = 0;
    char sym[17] = {0};
    std::uint8_t field[pmhost::md_field_bytes] = {0};
};
last_record g_last;

void on_terminate() {
    std::fprintf(stderr, "pmhost: PM terminated while processing record %llu (%s %s local_ns %lld)\n",
                 static_cast<unsigned long long>(g_last.n), g_last.is_md ? "snapshot" : "order/trade", g_last.sym,
                 static_cast<long long>(g_last.local_ns));
    const std::size_t len = g_last.is_md ? pmhost::md_field_bytes : pmhost::l2ot_field_bytes;
    for (std::size_t k = 0; k < len; k += 8) {  // the field as qwords: offset, hex, as double
        std::uint64_t q;
        double d;
        std::memcpy(&q, g_last.field + k, 8);
        std::memcpy(&d, g_last.field + k, 8);
        std::fprintf(stderr, "pmhost:   +0x%03zx %016llx %.10g\n", k, static_cast<unsigned long long>(q), d);
    }
    if (const auto e = std::current_exception()) {
        try {
            std::rethrow_exception(e);
        } catch (const std::exception& x) {
            std::fprintf(stderr, "pmhost:   exception: %s\n", x.what());
        } catch (...) {
        }
    }
    std::abort();
}

}  // namespace

int main(int argc, char** argv) {
    using namespace qtapi_abi;
    const args a = parse(argc, argv);
    if (!pmhost::md_field_calibrated) die("md_field.hpp is not calibrated against PM's BTE reader yet");

    set_limit(RLIMIT_AS, static_cast<rlim_t>(a.mem_gb * (1ull << 30)), "address space");
    set_limit(RLIMIT_FSIZE, static_cast<rlim_t>(a.fsize_gb * (1ull << 30)), "file size");
    set_limit(RLIMIT_NOFILE, static_cast<rlim_t>(a.nofile), "open files");
    install_seccomp();  // before any vendor or PM code is loaded
    if (a.cpu_base >= 0) {
        g_ncpu = static_cast<int>(sysconf(_SC_NPROCESSORS_ONLN));
        g_cpu_shift = a.cpu_base - g_ncpu / 2;
        g_cpu_shift_on = 1;
        g_cpu_base = a.cpu_base;
        g_cpu_fold = a.cpu_fold;
        say("cpu remap: PM's pins shifted by " + std::to_string(g_cpu_shift) + " (n = " + std::to_string(g_ncpu) + ")" +
            (g_cpu_fold > 0 ? ", folded onto " + std::to_string(g_cpu_base) + ".." + std::to_string(g_cpu_base + g_cpu_fold - 1) : ""));
    }


    void* qt = dlopen("libqtapi.so", RTLD_NOW | RTLD_GLOBAL);  // the IPolicy base PM's 32 imports resolve against
    if (!qt) die(std::string("dlopen libqtapi.so: ") + dlerror());
    check_layout(qt);
    void* pol = dlopen(a.so.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!pol) die(std::string("dlopen policy: ") + dlerror());
    auto create_policy = reinterpret_cast<qtapi::IPolicy* (*)()>(need(pol, "CreatePolicy"));
    if (a.trace_throw) { g_trace_throw = 1; say("trace throw: on"); }
    if (a.pool_workers > 0) {  // in memory only: the hAlpha pool loop's bound, cmp $0x14,%eax (83 f8 14) at +0x14cc83
        Dl_info di{};
        if (!dladdr(reinterpret_cast<void*>(create_policy), &di)) die("dladdr CreatePolicy failed");
        auto* at = static_cast<unsigned char*>(di.dli_fbase) + 0x14cc83;
        if (at[0] != 0x83 || at[1] != 0xf8 || at[2] != 0x14) die("--pool-workers: bytes at +0x14cc83 are not cmp $0x14,%eax");
        if (a.pool_workers > 127) die("--pool-workers must be 1..127 (imm8)");
        const long pg = sysconf(_SC_PAGESIZE);
        void* page = reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(at + 2) & ~static_cast<std::uintptr_t>(pg - 1));
        if (mprotect(page, static_cast<std::size_t>(pg), PROT_READ | PROT_WRITE | PROT_EXEC) != 0) die("mprotect rwx failed");
        at[2] = static_cast<unsigned char>(a.pool_workers);
        if (mprotect(page, static_cast<std::size_t>(pg), PROT_READ | PROT_EXEC) != 0) die("mprotect rx failed");
        say("pool workers: patched +0x14cc85 0x14 -> " + std::to_string(a.pool_workers) + " (in memory)");
    }
    if (a.trace_threads) {  // the policy's mapped range, from its first and last LOAD segment via dladdr's base + /proc
        Dl_info di{};
        if (!dladdr(reinterpret_cast<void*>(create_policy), &di)) die("dladdr CreatePolicy failed");
        g_pol_lo = reinterpret_cast<std::uintptr_t>(di.dli_fbase);
        g_pol_hi = g_pol_lo + (64ull << 20);  // PM's .so maps < 64 MB; offsets are printed relative to the base
        g_trace_threads = 1;
        say("trace threads: policy base 0x" + [] (std::uintptr_t v) { char b[24]; std::snprintf(b, sizeof b, "%lx", static_cast<unsigned long>(v)); return std::string(b); }(g_pol_lo));
    }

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
    if (a.call_init) vcall<void>(pv, policy_slot::init);
    if (a.call_started) vcall<void>(pv, policy_slot::on_started);
    start(qt, policy);  // the policy thread: dequeues what the base callbacks queue, calls PM's OnNew*
    // the subscriptions settle (they come from OnStarted, ours or the thread's): unchanged for 5 s, at most 300 s
    {
        std::size_t last = md.n_subs(), still = 0;
        for (int k = 0; k < 300 && still < 5; ++k) {
            sleep(1);
            const std::size_t now = md.n_subs();
            still = now == last && now > 0 ? still + 1 : 0;
            last = now;
        }
    }
    say("policy started, " + std::to_string(md.n_subs()) + " symbols subscribed (init " + (a.call_init ? "by pmhost" : "left") +
        ", started " + (a.call_started ? "by pmhost" : "left") + ")");

    // the day: two streams merged by local (receive) time, only subscribed symbols, one record at a time
    ring_reader md_r(a.md_ring, pmhost::md_slot), ot_r(a.ot_ring, pmhost::ot_slot);
    say("streams: " + std::to_string(md_r.count()) + " snapshots, " + std::to_string(ot_r.count()) + " order/trade records");
    const int day = a.day;
    vcall<void>(pv, policy_slot::switch_trading_day, &day);
    // each record PM is handed lives in its own buffer until buf_slots more records have been fed: a policy that keeps the
    // field pointer past its callback (a worker pool reading it later) never sees the next record's bytes in it
    std::vector<std::vector<std::uint8_t>> md_pool(a.buf_slots, std::vector<std::uint8_t>(pmhost::md_field_bytes)),
        ot_pool(a.buf_slots, std::vector<std::uint8_t>(pmhost::l2ot_field_bytes));
    std::size_t md_i = 0, ot_i = 0;
    say("record buffers: " + std::to_string(a.buf_slots) + " per stream");
    std::uint64_t fed = 0, unfocused = 0;
    const auto t0 = std::chrono::steady_clock::now();
    // a record goes to PM if the policy subscribed it and (queue mode) the base's _IsFocus accepts it
    auto wanted = [&](const char* sym) {
        if (!md.subscribed(sym)) return false;
        if (a.direct) return true;
        if (vcall<bool>(pv, policy_slot::is_focus, sym)) return true;
        ++unfocused;
        return false;
    };
    std::set_terminate(on_terminate);
    auto feed = [&](bool is_md, const std::uint8_t* field, const char* sym, std::int64_t local_ns) {
        g_last.is_md = is_md;
        g_last.n = fed + 1;
        g_last.local_ns = local_ns;
        std::strncpy(g_last.sym, sym, 16);
        std::memcpy(g_last.field, field, is_md ? pmhost::md_field_bytes : pmhost::l2ot_field_bytes);
        if (a.direct) {
            vcall<void>(pv, is_md ? policy_slot::on_new_stock_md : policy_slot::on_new_stock_l2ot, static_cast<const void*>(field));
            ++fed;
            return;
        }
        vcall<void>(pv, is_md ? policy_slot::on_stock_md : policy_slot::on_stock_l2ot, static_cast<const void*>(field));
        if (!md.wait_acks(++fed, a.ack_timeout_s))
            die("no StockMDProcessed for record " + std::to_string(fed) + " (" + (is_md ? "snapshot " : "order/trade ") + sym +
                " local_ns " + std::to_string(local_ns) + ")");
    };
    while (!md_r.done() || !ot_r.done()) {
        bool take_md = ot_r.done();
        if (!take_md && !md_r.done()) {
            const std::int64_t tm = pmhost::md_local_ns(md_r.cur()), to = pmhost::ot_local_ns(ot_r.cur());
            take_md = tm < to || (tm == to && a.tie_md_first);
        }
        if (take_md) {
            const std::string sym = pmhost::md_symbol(md_r.cur());
            const std::int64_t ln = pmhost::md_local_ns(md_r.cur());
            const bool go = wanted(sym.c_str());
            std::uint8_t* buf = md_pool[md_i].data();
            if (go) pmhost::fill_md(md_r.cur(), buf);
            md_r.advance();
            if (go) {
                feed(true, buf, sym.c_str(), ln);
                md_i = (md_i + 1) % md_pool.size();
            }
        } else {
            std::uint32_t type;
            std::memcpy(&type, ot_r.cur(), 4);
            const std::string sym = pmhost::ot_symbol(ot_r.cur(), type == 13);  // 12 = order, 13 = trade (lake_rings)
            const std::int64_t ln = pmhost::ot_local_ns(ot_r.cur());
            const bool go = wanted(sym.c_str());
            std::uint8_t* buf = ot_pool[ot_i].data();
            if (go) pmhost::fill_l2ot(ot_r.cur(), buf);
            ot_r.advance();
            if (go) {
                feed(false, buf, sym.c_str(), ln);
                ot_i = (ot_i + 1) % ot_pool.size();
            }
        }
    }
    md.finish();  // BTE never calls EndTradingDay; it only stops delivering
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    say("fed " + std::to_string(fed) + " records in " + std::to_string(secs) + " s (" + std::to_string(unfocused) +
        " subscribed but not in focus, skipped); stopping");

    // as policyserver_bin: IPolicy::Stop, a pause, then a normal return from main (PM's alpha writer is reached through a
    // callback table, not a policy slot, so exit handlers must run: never _Exit)
    stop(qt, policy);
    sleep(2);
    say("bye");
    return 0;  // a normal exit: atexit handlers and static destructors run, as after policyserver_bin's main
}
