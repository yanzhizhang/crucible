// Every CRUCIBLE_* environment name the engine or its Python drivers read, with one line each (docs/specs/KNOBS.md). At load the
// engine refuses a CRUCIBLE_* name in its environment, or a K inside a CRUCIBLE_VARIANTS entry, that is not listed here: a
// typo or a removed probe would otherwise be silently ignored. CRUCIBLE_PARAM_CHECK=warn prints the lines and goes on, =off
// skips the check (as for param_check.hpp).
#pragma once

#include <cstdlib>
#include <cstring>
#include <string>

#include "families/variants.hpp"

extern char** environ;

namespace eng {

struct knob_entry {
    const char* name;
    const char* kind;  // infra | quirk | trace | perf | probe | python
    const char* what;
};

inline const knob_entry* knob_table(std::size_t& n) {
    static const knob_entry t[] = {
        // infrastructure: inputs, row selection, checks
        {"CRUCIBLE_RUNTIME_CONSTS", "infra", "private constants file of the decoded family (kept off git)"},
        {"CRUCIBLE_PARAM_CHECK", "infra", "warn | off: relax the config-key check and this knob check"},
        {"CRUCIBLE_IMPROVE", "infra", "name,... | all: PM_QUIRKS improvements on (unset = PM's behaviour)"},
        {"CRUCIBLE_VARIANTS", "infra", "fam@tag:K=V[,K=V];...: extra instances of a family with knobs overridden"},
        {"CRUCIBLE_UNHOLD", "infra", "1: held families are output too (every grade sets it)"},
        {"CRUCIBLE_ALLCOLS", "infra", "1: every column, not only cols.txt's"},
        {"CRUCIBLE_ROW_ALL", "infra", "1: a row on every snapshot, not only the scored grid"},
        {"CRUCIBLE_ROW_L1PX", "probe", "1: a moved bid1 / ask1 price also makes a snapshot scored (refuted, kc4)"},
        {"CRUCIBLE_ROW_DEDUP", "infra", "1: one row per stock and second"},
        {"CRUCIBLE_ROW_REF", "probe", "scored[,px][,lv]: the row rule compares against the last scored snapshot (px: + bid1 / ask1 price, lv: + any of the 10 levels)"},
        {"CRUCIBLE_ROW_FORCE", "probe", "<file of \"sid exch_sod\" lines>: those snapshots are scored besides the row rule (oracle of PM-only rows; measures their cost in later state)"},
        {"CRUCIBLE_EG_OPEN2", "quirk", "default 1: the day after an ex-date zzeg2's chan.bin channel is widened (min / max) by the eg-open bar (601816 1204 zzeg2 1,726 -> 119); 2 = replace (1201 zzeg2 10 -> 1,386, refuted), 0 = off"},
        {"CRUCIBLE_ROW_GRID", "infra", "0..3: which clock the 3-second row grid is on"},
        {"CRUCIBLE_NOSEED", "infra", "sid,...: these stocks start without carried state"},
        {"CRUCIBLE_NOSEED_CHAN", "infra", "1: with CRUCIBLE_NOSEED, the channel and band seeds too"},
        {"CRUCIBLE_SEED_SCALE", "infra", "sid:ratio:key|key*;...: scale a stock's carried keys"},
        {"CRUCIBLE_DAY_RESET", "infra", "1: only for grading against 224's .jz"},
        {"CRUCIBLE_END_SNAP", "infra", "1: the end-of-day cut applies to snapshots too"},
        // PM behaviour toggles (PM_QUIRKS.md): unset = PM's behaviour
        {"CRUCIBLE_BOOK_AHEAD", "quirk", "default (cont): the queue-ahead drop in the named order's level, plus in the trade-price level for a continuous-session trade off its price (PM_QUIRKS 24 / 34); own: own level only (base1212l); off: none; px / trade / both / bo: probes"},
        {"CRUCIBLE_BESTOWN_SNAP", "probe", "1: a best-own order takes its own side best from the latest snapshot (bid1 / ask1), not the book; REFUTED 2026-12-12: millions of misses, the snapshot best is wrong for the bulk of U orders"},
        {"CRUCIBLE_MKT", "probe", "REFUTED 2026-12-12 (all arms: 2.5-7M misses a day from 09:30). defer | touch | phantom | lazy. lazy: as phantom but the remainder enters the levels only at the first later trade naming it, at that price; phantom: full sweep at arrival as today; what its own trades leave unfilled with no cancel record rests quietly (levels only) at its last trade price; touch: crosses only the opposite best level at arrival, the rest is held as in defer; defer: a market order does not cross at arrival; its own trade records take the makers and the remainder rests at its last trade price unless a cancel record follows"},
        {"CRUCIBLE_MKT_QUIET", "probe", "REFUTED 2026-12-12 (no effect). 1: with CRUCIBLE_MKT=defer / touch, a rested market remainder sits in the levels but stays out of the rest-size (aos) and cancel stats"},
        {"CRUCIBLE_REST_EDIT", "probe", "<no>:x | <no>:c[:qty],...: count ONE order differently in aff / aos (x = its rest not counted; c = a fully crossed order counted as resting qty)"},
        {"CRUCIBLE_ZZBS_B", "quirk", "guard: the old guard (b only with a nonzero least-traded cell); default computes b whenever D[argmax V] != 0"},
        {"CRUCIBLE_ZZBS_Y", "quirk", "nan: the old NaN trade-notional bins; default counts them 0 in the cell sums"},
        {"CRUCIBLE_ZZBO_NEG", "probe", "REFUTED 2026-12-12 (zzbo.a exact only with the signed cbrt). pow | zero | abs: zzbo cube root of a negative S / D (default signed cbrt); pow = NaN = push skipped"},
        {"CRUCIBLE_TRACE_MKT", "trace", "1: one stderr MKTX line per market order cross (levels, qty taken, last price; honours TRACE_SIDS)"},
        {"CRUCIBLE_BOOK_PURGE", "quirk", "off | trade: the purge of emptied levels (PM_QUIRKS 22)"},
        {"CRUCIBLE_END_SH", "quirk", "second of day: PM's Shanghai end-of-day cut (PM_QUIRKS 26)"},
        {"CRUCIBLE_END_SZ", "quirk", "second of day: PM's Shenzhen end-of-day cut (PM_QUIRKS 26)"},
        {"CRUCIBLE_EXR", "quirk", "0: no ex-rights rescale of the carried state (PM_QUIRKS 27)"},
        {"CRUCIBLE_EXR_CHAN", "quirk", "0: the previous days' channel is not rescaled on an ex-rights day"},
        {"CRUCIBLE_EXR_KEYS", "quirk", "pat|pat|...: extra carried keys (exact or prefix*) the ex-rights rescale touches (prefix sq: = x r^2, log: = + log r, logw: = + wgt x log r for an Ema-of-log .sum)"},
        {"CRUCIBLE_EXR_PREV", "probe", "rule,rule,... (exact or prefix*): on an ex-rights day also rescale these rules prev.bin Ema seeds (sum x r)"},
        {"CRUCIBLE_ONE_SIDE", "quirk", "0: the engine's old one-sided book handling (PM_QUIRKS 28)"},
        {"CRUCIBLE_ZZHO", "quirk", "cx1 | mkt_cx1 | probes: zzho cancel handling (PM_QUIRKS 29, 35)"},
        {"CRUCIBLE_SH_SEQ", "probe", "0: ring_export keeps the receive order of SH L3 records of one exchange time (default: biz_index order)"},
        {"CRUCIBLE_SNAP_HOLD", "probe", "<ms>,<sh|sz|all>[,first][,clk][,open]: ring_export moves a snapshot stamped X after the L3 records with exch < X+1 arriving within <ms> (first = stop at the first record with exch >= X+1; clk = the snapshot takes their clocks; open = only the 09:30:00 snapshot)"},
        {"CRUCIBLE_L3_SHIFT", "probe", "<sh_ms>,<sz_ms>: ring_export moves the L3 records receive stamp by that many ms (signed) for the merge only; clocks unchanged"},
        {"CRUCIBLE_PEEK", "probe", "<ms>,<sh|sz|all>: at a scored row X the outputs read a book that ran ahead over the L3 records with exch < X+1 arriving within <ms>"},
        {"CRUCIBLE_RING_END", "probe", "<exch sod>[:fam,...]: the morning bound of the ring_gate of zzyg / zzpz / zzwj (or the named ones; default 41551 since 2026-12-13, PM_QUIRKS 36: the 11:32:30 heartbeat enters; 41401 refuted 2026-12-12)"},
        {"CRUCIBLE_OPEN_ROW", "probe", "<ms>[,all][,snap][,l3n=N]: the 09:30:00 row is computed later (default: before the first L3 with exch >= 09:30:01; snap: at the next snapshot; l3n=N: after N L3 records; or <ms>), the snapshot applied on arrival"},
        {"CRUCIBLE_TABSEEK", "quirk", "local: every family seeks its prior-day tables on the local second (old rule); exch:fam,... or exch:all replaces the exch list (default zzwa,zzal,zzxc,zzqo,zzts)"},
        {"CRUCIBLE_SNAPGATE", "quirk", "local: the zzht / zzeu / zzfe rings admit snapshots by the local second (the old rule); exch:eu,ht,fe picks the rings on the exchange second (default all three)"},
        {"CRUCIBLE_TIE", "quirk", "snap: a snapshot sorts before the tick records of its receive stamp (also read by export.py / lake.py)"},
        {"CRUCIBLE_SZ_TIE", "probe", "NO EFFECT 2026-12-13 (no same-ns L3 ties in 7 days). seq: SZ trade / order / cancel records with one receive ns sort by ApplSeqNum, not kind; all: SH (biz_index) too (ring_export, lake.py)"},
        {"CRUCIBLE_H3", "quirk", "off: an SZ order whose own fills / cancel arrived before it re-takes them (default net since 2026-12-13)"},
        {"CRUCIBLE_MKT_PRICED", "probe", "REFUTED (norest and empty both break zzaa / zzqo / zzuc). empty: a priced market order that finds the opposite side empty does not rest; empty_all: zero-price ones too; norest (refuted): no priced market remainder rests"},
        {"CRUCIBLE_MKT_REST", "probe", "REFUTED (zzqo.e: PM holds it at 1e6). record | bottom: where a priced market remainder rests (its record price, or the far end of its side) instead of the top"},
        {"CRUCIBLE_ZZSO_MID", "quirk", "first: zzso's mid reads the first level even at the market price (default skips it since 2026-12-13)"},
        // open probes: columns still under investigation
        {"CRUCIBLE_DECAY_T", "probe", "floor | ceil | round | floor1: the time the Ema read-out decays to"},
        {"CRUCIBLE_ZZIE", "probe", "zzie probes (open)"},
        {"CRUCIBLE_ZZXC", "probe", "zzxc probes (open: zzxc e / f)"},
        {"CRUCIBLE_ZZPK_D", "probe", "pc: zzpk D on the pre close (open: zzpk [0x150])"},
        {"CRUCIBLE_ZZPK_PRE", "probe", "1: zzpk pre-open handling (open)"},
        {"CRUCIBLE_ZZPK_SEED", "probe", "all | nod | ema | 0: what zzpk restores from the .jz (open)"},
        {"CRUCIBLE_ZZYJ", "probe", "prior | lunch: zzyj probes (open: the 11:30 row)"},
        {"CRUCIBLE_ZZUC_DUMP", "probe", "1: zzuc.a..c = day-so-far mean rested order size (both / asks / bids), d..f = sd"},
        {"CRUCIBLE_AOS_GATE", "probe", "pm (default): the zzuc resting-size view counts on local 09:30-11:30 / 13:00-14:57; day = always; auction = also 09:15-09:30; exch = the pm windows on the exchange second"},
        {"CRUCIBLE_AOS_SIZE", "probe", "rem (default): the zzuc resting-size view counts the remainder that rests; qty = the order's full size; all = qty, fully crossed orders too; lvl1 = qty less its first-level cross; multi = qty if it crossed >1 level (flat book)"},
        {"CRUCIBLE_AOS_INT32", "quirk", "0: keep the zzuc resting-size sum (aos_s) in 64 bits; default 1 wraps it as an int32 at 2^31, as PM (PM_QUIRKS 33)"},
        {"CRUCIBLE_ZZFQ_DUMP", "probe", "1: zzfq outputs = the raw V sums (ZZGW field candidates), no table / divisor"},
        {"CRUCIBLE_ZZFQ_HL", "probe", "seconds: zzfq half-life for the ZZGW table dump (with ZZFQ_DUMP=1 only; PM's producer: 300); unset = the cfg zzfq.hl"},
        {"CRUCIBLE_ZZHI_DUMP", "probe", "1: zzhi a..f = raw mean / median resting size (both / asks / bids), g..i = sd over ALL resting orders of the side (ZZVC cd c d), j..l = IQR of the lvlId-level sizes (both / asks / bids); 2: g..i = lvlId-level sd, j..l = order count n per side; 3: a..c sd all orders, d..f sd 2 x lvlId levels, g..i qty-weighted sd, j..l n all, zzpp a..c = raw level order counts; rest 0"},
        {"CRUCIBLE_ZZWA_DUMP", "probe", "1: zzwa a..d = ask_q / Q, bid_q / Q, ask_q / (fs - Q), bid_q / (fs - Q); e..k = ask_q, bid_q, Q, fs, ask amount, bid amount, A"},
        {"CRUCIBLE_ZZAL_DUMP", "probe", "1: zzal a..n = ask / bid resting amount, with sentinel levels, within +-10 % of pref, then tape vol_all amt_all vol_o amt_o vol_loc amt_loc vol amt, o..t = resting qty per side plain / with sentinels / in band (ZZAL an bn, ZZMS q n candidates)"},
        {"CRUCIBLE_ZZDW_DUMP", "probe", "1: zzdw = the raw total resting bid order count at the latest bin"},
        {"CRUCIBLE_ZZIE_DUMP", "probe", "1: zzie terms a / b / c = mean / median / sd of resting-order ages (s) in their levels; 2: p25 / p50 / p75; 3: p10 / p90 / p95; 4 / 5 / 6: a / b / c = both / asks / bids of the mean / sd / p90 (ZZQI ab a b, cd c d, m)"},
        {"CRUCIBLE_ZZIE_DUMP_Q", "probe", "percentile (default 90) of CRUCIBLE_ZZIE_DUMP=6"},
        {"CRUCIBLE_ZZIE_DUMP_PIDX", "probe", "lower (default) | upper | rank | interp | floorn | round: the order statistic CRUCIBLE_ZZIE_DUMP=6 takes"},
        {"CRUCIBLE_ZZQO_DUMP", "probe", "1: zzqo.a = PM's dump value [0x148] (rested qty since the last output), b..f = 0"},
        {"CRUCIBLE_ZZQO_TRACE", "trace", "<sid>:<lsod0>:<lsod1>: one stderr line per order record of that stock in the local window (rested qty, zzqo.c day counts)"},
        {"CRUCIBLE_ZZOR_GATE", "probe", "<exch sod>: zzor counts order sizes from this exchange second instead of trading clock >= 0"},
        {"CRUCIBLE_ZZOR_EMPTY", "quirk", "nan: zzor with no order counted uses the NaN band (output 0), the old rule; default zero (mean 0, var 0: every resting order above)"},
        {"CRUCIBLE_EMPTY_STATS", "quirk", "nan | zugss: the old empty-stats rule for zzor and zzyj when their own knob is unset; default zero"},
        {"CRUCIBLE_ZZYJ_EMPTY", "quirk", "zugss: a zzyj live-band term with no weight yet uses ZZUG's band, the old rule; default the band 0 +- 0"},
        {"CRUCIBLE_ZZYJ_EMPTY0", "quirk", "default 1 (since 2026-12-16): a zzyj live-band term with no weight yet writes 0 for all four outputs (PM's 09:30:00 row; zzyj.d / zzyj2.a exact on 1202 / 1208 / 1210 / 1211); 0 = the band 0 +- 0 outputs"},
        {"CRUCIBLE_ZZYJ_AGE", "quirk", "clamp | exch | local (default): how zzyj ages an order that arrived in the break; unset = CRUCIBLE_BREAK_AGE"},
        {"CRUCIBLE_ZZAG_AGE", "quirk", "clamp | exch | local (default): how zzag ages an order that arrived in the break; unset = CRUCIBLE_BREAK_AGE"},
        {"CRUCIBLE_BREAK_AGE", "quirk", "clamp | exch | local (default): break-time arrivals aged from their true local arrival (zzyj, zzag, zzie); clamp = 11:30:00, the old rule"},
        {"CRUCIBLE_ZZIE_AGE", "quirk", "clamp | exch | local (default): how zzie ages an order that arrived in the break; unset = CRUCIBLE_BREAK_AGE"},
        // traces and dumps
        {"CRUCIBLE_TRACE_OUT", "trace", "file: one line per Ema push of the traced families"},
        {"CRUCIBLE_TRACE_SIDS", "trace", "sid,...: the stocks traced"},
        {"CRUCIBLE_TRACE_NO", "trace", "no,...: a stderr line per fill / cancel of these order numbers (table, book, rem, h2)"},
        {"CRUCIBLE_TRACE_UNMATCHED", "trace", "1 or a price: a stderr line per fill whose number is in neither the order table nor h2 (price = only fills at it; CRUCIBLE_TRACE_SIDS limits the stocks)"},
        {"CRUCIBLE_TRACE_XC", "trace", "<dir>: one line per arrival-cross take to <dir>/<pid>.xc (sid, aggressor no, maker no, px, qty, maker exch s, aggressor exch s, type, maker rem before, aggressor qty)"},
        {"CRUCIBLE_TRACE_AOS", "trace", "<shares>: a stderr line per order that rests with at least that many shares (sid, exch s, no, px, qty, rem, side, type); CRUCIBLE_TRACE_SIDS limits the stocks"},
        {"CRUCIBLE_BOOK_DUMP", "trace", "sid:exch_sod,...: our top 10 levels per side at that stock's first snapshot >= the time (stderr)"},
        {"CRUCIBLE_TRACE_PX", "trace", "all | price: book level trace"},
        {"CRUCIBLE_TRACE_T0", "trace", "trading clock: trace from"},
        {"CRUCIBLE_TRACE_T1", "trace", "trading clock: trace until"},
        {"CRUCIBLE_ZZGH_BINS_T", "trace", "trading clock: dump zzgh's bins at the first output call at or after it"},
        {"CRUCIBLE_ZZPP_DBG", "trace", "sid: zzhi / zzpp debug rows"},
        // performance (no effect on any output)
        {"CRUCIBLE_PROFILE", "perf", "1: per-family time"},
        {"CRUCIBLE_LAT", "perf", "1: per-event latency"},
        {"CRUCIBLE_PIN", "perf", "1: pin worker threads"},
        {"CRUCIBLE_PREFAULT", "perf", "1: prefault the book and buffers"},
        {"CRUCIBLE_FLAT_INC", "perf", "0: rebuild the row's flat book in full (default: unchanged levels copied, same result)"},
        // read only by the Python drivers (research/**.py), passed through to the engine's environment
        {"CRUCIBLE_CHAN_ADJ", "python", "0: lake.prev_channel leaves the bars unscaled"},
        {"CRUCIBLE_CED_STORE", "python", "path: sod.py reads our research/ced Parquet store instead of PM's CEDxr4d netCDF (barra at D-1, daily_sod at D, p{k} lags)"},
        {"CRUCIBLE_EG_OPEN", "python", "0 switches off (default 1): run_cpp writes egopen.bin (lake.eg_open): the day after an ex-date zzeg opens at min / max(seed, yesterday high / low x r)"},
        {"CRUCIBLE_ENGINE_BUILD", "python", "pyengine's build directory"},
        {"CRUCIBLE_DUCKDB_MEM", "python", "duckdb memory limit"},
        {"CRUCIBLE_DUCKDB_THREADS", "python", "duckdb threads"},
        {"CRUCIBLE_EG_OPEN_SRC", "python", "snap (default) | ced | both: lake.eg_open from two days of lake snapshots, or lake.eg_open_ced from the CED EOD rows; both = compute both, print the difference, use snap"},
        {"CRUCIBLE_LAKE_CACHE", "python", "dir of the lake's derived per-day cache (default <lake>_derived); off = no cache"},
        {"CRUCIBLE_FILL_THREADS", "python", "threads of lake._assemble (event records filled in row blocks; default 8, same bytes)"},
        {"CRUCIBLE_DUCKDB_TMP", "python", "duckdb temp directory"},
        {"CRUCIBLE_DATA", "python", "data root"},
        {"CRUCIBLE_SOURCE", "python", "market data source"},
        {"CRUCIBLE_TRADING_DAYS", "python", "trading calendar file"},
        {"CRUCIBLE_SHTCOMMON", "python", "shtcommon checkout"},
        {"CRUCIBLE_BARRA_REPO", "python", "Barra files"},
        {"CRUCIBLE_DB_USER", "python", "database user"},
        {"CRUCIBLE_DB_PASSWORD", "python", "database password"},
        {"CRUCIBLE_WIND_URL", "python", "Wind database URL"},
        {"CRUCIBLE_JY_URL", "python", "JY database URL"},
        {"CRUCIBLE_ZY_URL", "python", "ZY database URL"},
    };
    n = sizeof(t) / sizeof(t[0]);
    return t;
}

inline bool knob_known(const std::string& name) {
    std::size_t n = 0;
    const knob_entry* t = knob_table(n);
    for (std::size_t i = 0; i < n; ++i)
        if (name == t[i].name) return true;
    return false;
}

// 0, or the exit status (3) with one "unknown knob NAME" line per unlisted name in err. Under CRUCIBLE_PARAM_CHECK=warn the
// lines go to stderr and the result is 0; =off skips it.
inline int knob_check(std::string& err) {
    const char* m = std::getenv("CRUCIBLE_PARAM_CHECK");
    const std::string mode = m ? m : "";
    if (mode == "off") return 0;
    std::string lines;
    for (char** e = environ; e && *e; ++e) {
        if (std::strncmp(*e, "CRUCIBLE_", 9) != 0) continue;
        const char* eq = std::strchr(*e, '=');
        const std::string name = eq ? std::string(*e, static_cast<std::size_t>(eq - *e)) : std::string(*e);
        if (!knob_known(name)) lines += "unknown knob " + name + "\n";
    }
    for (const auto& s : variant_specs())
        for (const auto& kv : s.kv)
            if (!knob_known(kv.first)) lines += "unknown knob " + kv.first + " (in CRUCIBLE_VARIANTS " + s.fam + "@" + s.tag + ")\n";
    if (lines.empty()) return 0;
    if (mode == "warn") {
        std::fputs(lines.c_str(), stderr);
        return 0;
    }
    err = lines + "knob check: stopped (CRUCIBLE_PARAM_CHECK=warn to go on, =off to skip; docs/specs/KNOBS.md)";
    return 3;
}

}  // namespace eng
