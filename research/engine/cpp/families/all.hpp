// stock = the shared tape + one object per family, in the registry order of research/engine/families/__init__.py.
#pragma once

#include <tuple>

#include "zzpk.hpp"
#include "zzab.hpp"
#include "zzup.hpp"
#include "zzxu.hpp"
#include "zzvx.hpp"
#include "zzbd.hpp"
#include "zzeb.hpp"
#include "zzba.hpp"
#include "zzqj.hpp"
#include "zzeg.hpp"
#include "zzmh.hpp"
#include "zzvm.hpp"
#include "zzxo.hpp"
#include "zzui.hpp"
#include "zzhj.hpp"
#include "zzfb.hpp"
#include "zzjb.hpp"
#include "zzgh.hpp"
#include "cdc.hpp"
#include "zzcb.hpp"
#include "zztx.hpp"
#include "decoded.hpp"
#include "zzqf.hpp"
#include "outs.hpp"
#include "zzro.hpp"
#include "zzag.hpp"
#include "zzmo.hpp"
#include "zzlf.hpp"
#include "zzal.hpp"
#include "zzhi.hpp"
#include "zzxu_pm.hpp"
#include "zzyj.hpp"
#include "zzjx.hpp"
#include "zzdw.hpp"
#include "zzie.hpp"
#include "zzor.hpp"
#include "zzrg.hpp"
#include "zzbt.hpp"
#include "zzwa.hpp"
#include "zzri.hpp"
#include "zzzl.hpp"
#include "zzja.hpp"
#include "zzko.hpp"
#include "zzuc.hpp"
#include "zzbo.hpp"
#include "zzts.hpp"
#include "zzfq.hpp"
#include "zzef.hpp"
#include "zzbs.hpp"
#include "zzso.hpp"
#include "zzwf.hpp"
#include "zzoe.hpp"
#include "zzhk.hpp"
#include "zzyg.hpp"
#include "zzrb.hpp"
#include "zzxt.hpp"
#include "zzpz.hpp"
#include "zzwj.hpp"
#include "zzop.hpp"
#include "zzfb_out.hpp"
#include "zzpk_pm.hpp"
#include "zzvx_pm.hpp"
#include "zzab_pm.hpp"
#include "zzsa_pm.hpp"
#include "zzeg_pm.hpp"
#include "zzho.hpp"

namespace eng {

using family_set = std::tuple<zzpk, zzab, zzup, zzxu, zzvx, zzbd, zzeb, zzba, zzqj, zzeg, zzmh, zzvm, zzxo, zzui, zzhj, zzfb, zzjb, zzjb2, zzgh, zzgh2, cdc, zzcb, zztx, decoded, zzqf, outs, zzro, zzag, zzal, zzhi, zzxu_pm, zzyj, zzjx, zzdw, zzie, zzor, zzrg, zzbt, zzwa, zzri, zzzl, zzko, zzuc, zzbo, zzts, zzfq, zzef, zzbs, zzso, zzwf, zzoe, zzhk, zzyg, zzrb, zzxt, zzpz, zzwj, zzho, zzop, zzfb_pm, zzpk_pm, zzab_pm, zzeg_pm, zzja, zzsa_pm, zzmo, zzvx_pm, zzeg2_pm, zzlf, variants<zzlf>, variants<zzop>, variants<zzho>, variants<zzwf>, variants<zzxt>, variants<zzso>, variants<zzpz>, variants<zzwa>, variants<zzuc>, variants<zzbt>, variants<zzjx>, variants<zzfq>>;

// The built-in rule table: every family's averages, registry order (must equal Python's families.EMAS; selftest checks).
inline std::vector<rule> builtin_rules() {
    std::vector<rule> o;
    family_set fs;
    std::apply([&](auto&... f) { (f.rules(o), ...); }, fs);
    return o;
}

// CRUCIBLE_LVL_LAG_NOT: this family keeps the live book (set once by set_lag_not, runner.hpp)
template <class T>
inline bool lag_not = false;

struct stock : tape {
    family_set fams;
    explicit stock(const std::vector<rule>& rules) : tape(rules) {}
    void fams_snap(double t, double s, double lsod, double amount) {
        if (!lag_built) {
            std::apply([&](auto&... f) { (f.on_snap(*this, t, s, lsod, amount), ...); }, fams);
            return;
        }
        std::apply([&](auto&... f) { ((lag_use = !lag_not<std::remove_reference_t<decltype(f)>>, f.on_snap(*this, t, s, lsod, amount)), ...); }, fams);
        lag_use = false;
    }
    void fams_trade(double t, double s, double amt, double side) {
        std::apply([&](auto&... f) { (f.on_trade(*this, t, s, amt, side), ...); }, fams);
    }
    void fams_order(double t, double s, double price, double vol, double side) {
        std::apply([&](auto&... f) { (f.on_order(*this, t, s, price, vol, side), ...); }, fams);
    }
    void fams_cancel(double t, double s, double vol, double side) {
        std::apply([&](auto&... f) { (f.on_cancel(*this, t, s, vol, side), ...); }, fams);
    }
    void fams_index(double t, double s, double level) {
        std::apply([&](auto&... f) { (f.on_index(*this, t, s, level), ...); }, fams);
    }
    void fams_dump(std::string& o) {
        std::apply([&](auto&... f) { (f.dump(o, *this), ...); }, fams);
    }
};

}  // namespace eng
