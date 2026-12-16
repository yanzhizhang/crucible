// pmhost: our own stand-in for PM's policyserver_bin in OFFLINE (BTE) mode. It loads PM's own libqtapi.so /
// libqtapibteimpl.so (the ring reader, loaded by IStockMD::CreateInstance by type) and libCtePolicyBTE.so from the exec
// copy, wires them the way PM's policyserver_bin does, and isolates PM with seccomp instead of a user namespace (22 has
// user.max_user_namespaces = 0): socket() is allowed for AF_UNIX only, so PM's signal goes to our UDS sink and nothing
// can reach a network.
//
// The replay itself is the vendor's: the BTE md runs its own RunLoop thread, the policy runs on IPolicy::Start's
// thread, and they hand off per tick (StockMDProcessed -> md Next), so the speed is the BTE config's `speed`. pmhost
// only wires them up and polls md Finished(), as policyserver_bin's main does.
//
// Usage (cwd = the exec copy, LD_LIBRARY_PATH=./lib):
//   pmhost [--xml ./policyserver.xml] [--mem-gb N] [--fsize-gb N] [--nofile N]
//
// The call order is read from PM's own policyserver_bin (main, CPolicyServer::Load, CAcctCenter::NewStockMD); the class
// layouts come from qtapi_abi.hpp, written from PM's own vtables. A mismatch there silently calls the wrong virtual,
// so pmhost refuses to start unless the vtable sizes match.
#include <dlfcn.h>
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "qtapi_abi.hpp"

namespace {

[[noreturn]] void die(const std::string& m) {
    std::fprintf(stderr, "pmhost: FATAL %s\n", m.c_str());
    std::exit(2);
}

void say(const std::string& m) { std::fprintf(stderr, "pmhost: %s\n", m.c_str()); }

struct args {
    std::string xml = "./policyserver.xml";
    double mem_gb = 0, fsize_gb = 0;  // 0 = leave the limit as it is
    long nofile = 0;
};

args parse(int argc, char** argv) {
    args a;
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) die("missing value for " + s);
            return argv[++i];
        };
        if (s == "--xml") a.xml = next();
        else if (s == "--mem-gb") a.mem_gb = std::atof(next().c_str());
        else if (s == "--fsize-gb") a.fsize_gb = std::atof(next().c_str());
        else if (s == "--nofile") a.nofile = std::atol(next().c_str());
        else die("unknown arg " + s);
    }
    return a;
}

// policyserver.xml, only what the offline run needs: the stock md node (name, type, configfile, userid, password) and
// the policy (name, so, params). Values are never printed.
struct ps_cfg {
    std::map<std::string, std::string> md;
    std::map<std::string, std::string> policy;
    std::vector<std::pair<std::string, std::string>> params;
};

std::map<std::string, std::string> attrs(const std::string& tag) {
    std::map<std::string, std::string> m;
    static const std::regex re(R"re((\w+)\s*=\s*"([^"]*)")re");
    for (std::sregex_iterator it(tag.begin(), tag.end(), re), end; it != end; ++it) m[(*it)[1]] = (*it)[2];
    return m;
}

ps_cfg load_xml(const std::string& path) {
    std::ifstream f(path);
    if (!f) die("cannot read " + path);
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string x = ss.str();
    ps_cfg c;
    const auto pol = x.find("<policies");
    const std::string head = x.substr(0, pol), tail = pol == std::string::npos ? "" : x.substr(pol);
    static const std::regex md_re(R"(<md\b[^>]*>)"), pol_re(R"(<policy\b[^>]*>)"), par_re(R"(<param\b[^>]*>)");
    std::smatch m;
    if (std::regex_search(head, m, md_re)) c.md = attrs(m.str());
    if (std::regex_search(tail, m, pol_re)) c.policy = attrs(m.str());
    for (std::sregex_iterator it(tail.begin(), tail.end(), par_re), end; it != end; ++it) {
        auto p = attrs(it->str());
        c.params.emplace_back(p["name"], p["value"]);
    }
    if (c.md.empty() || c.policy.empty()) die("policyserver.xml: no <md> or no <policy>");
    return c;
}

void set_limit(int res, double gb, long n, const char* name) {
    const rlim_t v = gb > 0 ? static_cast<rlim_t>(gb * (1ull << 30)) : static_cast<rlim_t>(n);
    if (v == 0) return;
    rlimit r{v, v};
    if (setrlimit(res, &r) != 0) die(std::string("setrlimit ") + name + ": " + std::strerror(errno));
    say(std::string("limit ") + name + " set");
}

// seccomp: socket(family != AF_UNIX) -> EACCES; io_uring_setup -> ENOSYS (it could open sockets without socket());
// every other syscall allowed. TSYNC puts the filter on every thread that already exists; threads started later
// (the md reader, PM's ~20 workers) inherit it.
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
    // prove it before any PM code runs: an inet socket must fail, a unix one must work
    const int s4 = socket(AF_INET, SOCK_STREAM, 0);
    if (s4 >= 0 || errno != EACCES) die("seccomp check: AF_INET socket was not refused");
    const int su = socket(AF_UNIX, SOCK_STREAM, 0);
    if (su < 0) die("seccomp check: AF_UNIX socket refused");
    close(su);
    say("seccomp on: AF_UNIX only");
}

template <class F>
F sym(void* h, const char* name) {
    dlerror();
    void* p = dlsym(h, name);
    if (const char* e = dlerror()) die(std::string("dlsym ") + name + ": " + e);
    return reinterpret_cast<F>(p);
}

using namespace qtapi_abi;

// SetAttr's third argument as policyserver_bin passes it (PENDING round 3: read from 0x40ea2b / 0x40eaac)
constexpr bool kSetAttrFlag = false;

// the host map PM's policy may call back into; pmhost has one policy and no globals beyond what the policy sets
class host_map final : public qtapi::IPolicyMap {
 public:
    void Broadcast(const qtapi::TradeStatusField*) override {}
    void SetChanged() override {}
    qtapi::IPolicy* GetPolicy(const char*) override { return nullptr; }
    void SetGlobalString(const char* k, const char* v) override { s_[k] = v; }
    void SetGlobalInt(const char* k, int v) override { i_[k] = v; }
    void SetGlobalDouble(const char* k, double v) override { d_[k] = v; }
    void GetGlobalString(const char* k, char* out) override {
        const auto it = s_.find(k);
        if (out) std::strcpy(out, it == s_.end() ? "" : it->second.c_str());
    }
    int GetGlobalInt(const char* k) override { const auto it = i_.find(k); return it == i_.end() ? 0 : it->second; }
    double GetGlobalDouble(const char* k) override { const auto it = d_.find(k); return it == d_.end() ? 0 : it->second; }

 private:
    std::map<std::string, std::string> s_;
    std::map<std::string, int> i_;
    std::map<std::string, double> d_;
};

}  // namespace

int main(int argc, char** argv) {
    const args a = parse(argc, argv);
    const ps_cfg c = load_xml(a.xml);

    set_limit(RLIMIT_AS, a.mem_gb, 0, "address space");
    set_limit(RLIMIT_FSIZE, a.fsize_gb, 0, "file size");
    set_limit(RLIMIT_NOFILE, 0, a.nofile, "open files");
    install_seccomp();  // before any vendor or PM code is loaded

    // PM's own qtapi base, global so libCtePolicyBTE.so resolves its 32 qtapi imports against it
    void* qt = dlopen("libqtapi.so", RTLD_NOW | RTLD_GLOBAL);
    if (!qt) die(std::string("dlopen libqtapi.so: ") + dlerror());
    qtapi_abi::check_layout(qt);  // dies on a vtable that does not match PM's build

    std::string so = c.policy.at("so");
    if (so.find('/') == std::string::npos) so = "./" + so;
    void* pol = dlopen(so.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!pol) die(std::string("dlopen policy: ") + dlerror());

    auto create_md = sym<qtapi_abi::create_md_fn>(qt, qtapi_abi::sym_create_stock_md);
    auto create_policy = sym<qtapi::IPolicy* (*)()>(pol, "CreatePolicy");

    // the md, as CAcctCenter::NewStockMD does: CreateInstance(name, configfile, type) dlopens the impl by type ("bte"),
    // then SetName and Login(userid, password, errbuf, errlen); Login reads the BTE config (rings, mode, speed)
    const std::string md_name = c.md.count("name") ? c.md.at("name") : "md";
    qtapi::IStockMD* md = create_md(md_name.c_str(), c.md.at("configfile").c_str(), c.md.at("type").c_str());
    if (!md) die("IStockMD::CreateInstance returned null");
    vcall<void>(md, md_slot::set_name, md_name.c_str());
    {
        char msg[512] = {0};
        const std::string u = c.md.count("userid") ? c.md.at("userid") : "", p = c.md.count("password") ? c.md.at("password") : "";
        if (vcall<int>(md, md_slot::login, u.c_str(), p.c_str(), msg, static_cast<int>(sizeof msg)) != 0)
            die("md Login failed");
    }

    // the policy, as CPolicyServer::Load does: dlopen + CreatePolicy, SetSOFile, SetName, SetPolicyMap, SetAutoStart,
    // then SetAttr once per <param>
    qtapi::IPolicy* policy = create_policy();
    if (!policy) die("CreatePolicy returned null");
    host_map map;
    set_so_file(qt, policy, c.policy.at("so").c_str());
    set_name(qt, policy, c.policy.count("name") ? c.policy.at("name").c_str() : "cte");
    set_policy_map(qt, policy, &map);
    set_auto_start(qt, policy, true);
    for (const auto& p : c.params) set_attr(qt, policy, p.first.c_str(), p.second.c_str(), kSetAttrFlag);

    // PENDING (round 3): where the vendor host calls Init / OnSetStockMD / OnStarted relative to IPolicy::Start.
    // IPolicy::Start's thread (PolicyThreadProc) calls StartMD (= md Start, its own RunLoop thread), then serves the
    // policy's message queue; each processed tick acks with StockMDProcessed (= md Next): a lock-step replay.
    vcall<void>(policy, policy_slot::init);
    vcall<void>(policy, policy_slot::on_set_stock_md, md);
    vcall<void>(policy, policy_slot::on_started);
    start(qt, policy);
    say("policy started, " + std::to_string(c.params.size()) + " params");

    // the end, as main does: poll md Finished(); then stop the policies, then the md
    const auto t0 = std::chrono::steady_clock::now();
    while (!vcall<bool>(md, md_slot::finished)) std::this_thread::sleep_for(std::chrono::seconds(1));
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    say("Offline simulation finished after " + std::to_string(secs) + " s, stopping");

    // PENDING (round 3): CPoliciesMap::StopAll / CAcctCenter::StopAll exact order (PM writes alpha.parquet at the end)
    stop(qt, policy);
    vcall<void>(md, md_slot::stop);
    say("bye");
    std::fflush(nullptr);
    std::_Exit(0);
}
