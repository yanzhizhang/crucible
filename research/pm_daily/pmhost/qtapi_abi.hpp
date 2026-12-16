// qtapi_abi.hpp: what pmhost needs from PM's libqtapi.so / libqtapibteimpl.so build, written from PM's own binaries
// (nm / objdump on the 1216 exec copy, 2026-12-17), not from a vendor header: the vendor OFFLINE SDK header differs
// (IStockMD there has no Release slot and Login takes int*). PM's classes are called through explicit vtable slots;
// the one class pmhost must PROVIDE (IPolicyMap) is declared with its virtuals in PM's slot order.
#pragma once
#include <dlfcn.h>
#include <link.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace qtapi {
class IPolicy;   // opaque: lives in PM's libs, only reached through slots / exported non-virtuals
class IStockMD;  // opaque: BTESHMMDImpl from libqtapibteimpl.so
struct TradeStatusField;

// the host-side map a policy reaches through IPolicy::SetPolicyMap; slot order = CPoliciesMap's vtable in PM's
// policyserver_bin (slots 0-8, then the two destructors)
class IPolicyMap {
 public:
    virtual void Broadcast(const TradeStatusField* st) = 0;
    virtual void SetChanged() = 0;
    virtual IPolicy* GetPolicy(const char* name) = 0;
    virtual void SetGlobalString(const char* k, const char* v) = 0;
    virtual void SetGlobalInt(const char* k, int v) = 0;
    virtual void SetGlobalDouble(const char* k, double v) = 0;
    virtual void GetGlobalString(const char* k, char* out) = 0;
    virtual int GetGlobalInt(const char* k) = 0;
    virtual double GetGlobalDouble(const char* k) = 0;
    virtual ~IPolicyMap() = default;
};
}  // namespace qtapi

namespace qtapi_abi {

// vtable slots (index into the vptr; the Itanium vtable's two header words are before it)
namespace policy_slot {
constexpr int release = 8, init = 9, on_set_param = 10, on_started = 14, on_set_stock_md = 42;
}
namespace md_slot {
constexpr int deleting_dtor = 1, set_name = 2, set_type = 4, login = 6, start = 10, finished = 11, next = 12,
              stop = 13, release = 14;
}

// expected vtable sizes in bytes: IPolicy 65 entries, IStockMD 17 entries
constexpr std::size_t policy_vtable_bytes = 520, stock_md_vtable_bytes = 136;

template <class R, class... A>
inline R vcall(const void* obj, int slot, A... a) {
    using fn = R (*)(const void*, A...);
    const fn* vt = *reinterpret_cast<const fn* const*>(obj);
    return vt[slot](obj, a...);
}

// exported symbols in libqtapi.so (mangled); non-virtual members take `this` first
constexpr const char* sym_create_stock_md = "_ZN5qtapi8IStockMD14CreateInstanceEPKcS2_S2_";
constexpr const char* sym_set_name = "_ZN5qtapi7IPolicy7SetNameEPKc";
constexpr const char* sym_set_so_file = "_ZN5qtapi7IPolicy9SetSOFileEPKc";
constexpr const char* sym_set_policy_map = "_ZN5qtapi7IPolicy12SetPolicyMapEPNS_10IPolicyMapE";
constexpr const char* sym_set_auto_start = "_ZN5qtapi7IPolicy12SetAutoStartEb";
constexpr const char* sym_set_attr = "_ZN5qtapi7IPolicy7SetAttrEPKcS2_b";
constexpr const char* sym_start = "_ZN5qtapi7IPolicy5StartEv";
constexpr const char* sym_stop = "_ZN5qtapi7IPolicy4StopEv";
constexpr const char* sym_vt_policy = "_ZTVN5qtapi7IPolicyE";
constexpr const char* sym_vt_stock_md = "_ZTVN5qtapi8IStockMDE";

using create_md_fn = qtapi::IStockMD* (*)(const char*, const char*, const char*);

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

// the layout pmhost was written for: both vtables must have exactly the calibrated size in PM's libqtapi.so
inline void check_layout(void* qt) {
    for (auto [name, want] : {std::pair<const char*, std::size_t>{sym_vt_policy, policy_vtable_bytes},
                              std::pair<const char*, std::size_t>{sym_vt_stock_md, stock_md_vtable_bytes}}) {
        void* p = need(qt, name);
        Dl_info info{};
        void* sv = nullptr;
        if (!dladdr1(p, &info, &sv, RTLD_DL_SYMENT) || !sv) abi_die(std::string("dladdr1 ") + name);
        const auto* s = static_cast<const ElfW(Sym)*>(sv);
        if (s->st_size != want)
            abi_die(std::string(name) + " is " + std::to_string(s->st_size) + " bytes, pmhost expects " + std::to_string(want));
    }
}

inline void set_name(void* qt, qtapi::IPolicy* p, const char* v) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, const char*)>(need(qt, sym_set_name))(p, v);
}
inline void set_so_file(void* qt, qtapi::IPolicy* p, const char* v) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, const char*)>(need(qt, sym_set_so_file))(p, v);
}
inline void set_policy_map(void* qt, qtapi::IPolicy* p, qtapi::IPolicyMap* m) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, qtapi::IPolicyMap*)>(need(qt, sym_set_policy_map))(p, m);
}
inline void set_auto_start(void* qt, qtapi::IPolicy* p, bool v) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, bool)>(need(qt, sym_set_auto_start))(p, v);
}
inline void set_attr(void* qt, qtapi::IPolicy* p, const char* k, const char* v, bool flag) {
    reinterpret_cast<void (*)(qtapi::IPolicy*, const char*, const char*, bool)>(need(qt, sym_set_attr))(p, k, v, flag);
}
inline void start(void* qt, qtapi::IPolicy* p) { reinterpret_cast<void (*)(qtapi::IPolicy*)>(need(qt, sym_start))(p); }
inline void stop(void* qt, qtapi::IPolicy* p) { reinterpret_cast<void (*)(qtapi::IPolicy*)>(need(qt, sym_stop))(p); }

}  // namespace qtapi_abi
