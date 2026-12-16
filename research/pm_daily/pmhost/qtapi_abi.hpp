// qtapi_abi.hpp: what pmhost needs from PM's libqtapi.so build, written from PM's own binaries (nm / objdump on the exec
// copy, 2026-12-17), not from a vendor header (the vendor OFFLINE SDK header differs: no IStockMD::Release slot, Login
// takes int*). PM's policy is reached through explicit IPolicy slots and libqtapi's exported non-virtuals; the stub md
// pmhost hands to the policy is a real class whose virtuals sit in PM's IStockMD slot order.
#pragma once
#include <dlfcn.h>
#include <link.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace qtapi {
class IPolicy;              // opaque: PM's policy object, reached through slots
class IMarketDataListener;  // opaque: the policy's listener base, passed back to Subscribe

// IStockMD as PM's libqtapi.so lays it out (vtable 17 entries = offset-to-top, typeinfo, slots 0-14)
class IStockMD {
 public:
    virtual ~IStockMD() = default;                                                                       // 0 / 1
    virtual void SetName(const char* n) = 0;                                                             // 2
    virtual const char* GetName() = 0;                                                                   // 3
    virtual void SetType(const char* t) = 0;                                                             // 4
    virtual const char* GetType() = 0;                                                                   // 5
    virtual int Login(const char* user, const char* pass, char* err, int errlen) = 0;                   // 6
    virtual int SubscribeMarketData(const std::string& sym, IMarketDataListener* l) = 0;                // 7
    virtual int SubscribeMarketData(const std::vector<std::string>& syms, IMarketDataListener* l) = 0;  // 8
    virtual int Unsubscribe(IMarketDataListener* l) = 0;                                                 // 9
    virtual void Start() = 0;                                                                            // 10
    virtual bool Finished() = 0;                                                                         // 11
    virtual void Next() = 0;  // 12: IPolicy::StockMDProcessed jumps here once per processed tick
    virtual void Stop() = 0;     // 13
    virtual void Release() = 0;  // 14
};
}  // namespace qtapi

namespace qtapi_abi {

// IPolicy vtable slots in PM's policy class (slot = vptr index); 1 / 3 / 4 / 5 / 42 are libqtapi's base code, 9 / 14 PM's
namespace policy_slot {
constexpr int on_stock_md = 1, on_stock_l2ot = 3, switch_trading_day = 4, end_trading_day = 5, deleting_dtor = 7,
              init = 9, on_set_param = 10, on_started = 14, on_new_stock_md = 18, on_new_stock_l2ot = 20,
              on_set_stock_md = 42, is_focus = 50;
}

// expected vtable sizes in libqtapi.so: IPolicy 65 entries, IStockMD 17 entries
constexpr std::size_t policy_vtable_bytes = 520, stock_md_vtable_bytes = 136;

template <class R, class... A>
inline R vcall(void* obj, int slot, A... a) {
    using fn = R (*)(void*, A...);
    fn* vt = *reinterpret_cast<fn**>(obj);
    return vt[slot](obj, a...);
}

constexpr const char* sym_set_name = "_ZN5qtapi7IPolicy7SetNameEPKc";
constexpr const char* sym_set_so_file = "_ZN5qtapi7IPolicy9SetSOFileEPKc";
constexpr const char* sym_set_auto_start = "_ZN5qtapi7IPolicy12SetAutoStartEb";
constexpr const char* sym_set_attr = "_ZN5qtapi7IPolicy7SetAttrEPKcS2_b";
constexpr const char* sym_start = "_ZN5qtapi7IPolicy5StartEv";
constexpr const char* sym_stop = "_ZN5qtapi7IPolicy4StopEv";
constexpr const char* sym_vt_policy = "_ZTVN5qtapi7IPolicyE";
constexpr const char* sym_vt_stock_md = "_ZTVN5qtapi8IStockMDE";

[[noreturn]] inline void abi_die(const std::string& m) {
    std::fprintf(stderr, "pmhost: FATAL abi: %s\n", m.c_str());
    std::exit(3);
}

inline void* need(void* lib, const char* name) {
    dlerror();
    void* p = dlsym(lib, name);
    if (const char* e = dlerror()) abi_die(std::string("dlsym ") + name + ": " + e);
    return p;
}

// both vtables must have exactly the calibrated size in PM's libqtapi.so
inline void check_layout(void* qt) {
    const std::pair<const char*, std::size_t> want[] = {{sym_vt_policy, policy_vtable_bytes},
                                                        {sym_vt_stock_md, stock_md_vtable_bytes}};
    for (const auto& [name, bytes] : want) {
        void* p = need(qt, name);
        Dl_info info{};
        void* sv = nullptr;
        if (!dladdr1(p, &info, &sv, RTLD_DL_SYMENT) || !sv) abi_die(std::string("dladdr1 ") + name);
        const auto* s = static_cast<const ElfW(Sym)*>(sv);
        if (s->st_size != bytes)
            abi_die(std::string(name) + " is " + std::to_string(s->st_size) + " bytes, pmhost expects " + std::to_string(bytes));
    }
}

inline void set_name(void* qt, qtapi::IPolicy* p, const char* v) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, const char*)>(need(qt, sym_set_name))(p, v);
}
inline void set_so_file(void* qt, qtapi::IPolicy* p, const char* v) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, const char*)>(need(qt, sym_set_so_file))(p, v);
}
inline void set_auto_start(void* qt, qtapi::IPolicy* p, bool v) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, bool)>(need(qt, sym_set_auto_start))(p, v);
}
inline void set_attr(void* qt, qtapi::IPolicy* p, const char* k, const char* v) {  // policyserver_bin always passes false
    reinterpret_cast<void (*)(qtapi::IPolicy*, const char*, const char*, bool)>(need(qt, sym_set_attr))(p, k, v, false);
}
inline void start(void* qt, qtapi::IPolicy* p) { reinterpret_cast<void (*)(qtapi::IPolicy*)>(need(qt, sym_start))(p); }
inline void stop(void* qt, qtapi::IPolicy* p) { reinterpret_cast<void (*)(qtapi::IPolicy*)>(need(qt, sym_stop))(p); }

}  // namespace qtapi_abi
