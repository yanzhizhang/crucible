# Parameter audit -- FACTOR side (crucible, branch feat/pm-repro, read-only inventory 2026-12-09)

Question: "have we extracted every parameter, one to one, including the ones PM does not write in its config?"
Scope: research/engine/cpp (families/*.hpp, rules.hpp, hob.hpp, hob_flat.hpp, runner.hpp, state.hpp, ring_export.cpp,
daytab.hpp) against docs/specs/PARAMS.md, ZZ*.md, PM_QUIRKS.md. No value from any private file appears here; numeric
literals shown are literals of the engine source. Status words are quoted from the code comments / specs, not judged.

Path convention: in Table 1 and in Table 2 parts A and C, paths are relative to research/engine/cpp/ ("families/x.hpp");
in Table 2 part B bare file names (zzja.hpp ...) are under research/engine/cpp/families/.

How keys reach the engine: every `rc("<term>.<key>")` reads the private constants file named by
$CRUCIBLE_RUNTIME_CONSTS (families/decoded.hpp:22-41); an absent key is NaN. `outs::terms(prefix, key)`
(families/outs.hpp:220) discovers term names by key suffix. Prior-day tables come by class name through
`find_table("ZZxx")` / `->field("..")` (daytab.hpp:112), start-of-day scalars through `sod_index("..")` (daytab.hpp:100):
the cfg `ptdata*` / `fn` PATH keys are therefore never read by the engine, only the table they point at.

## Table 1 -- config keys, per family

Legend for "doc": P = docs/specs/PARAMS.md, S = the family's docs/specs/ZZxx.md, - = neither.
Flags: ENGINE-ONLY = a private name that is not a PM cfg key (or not confirmed as one); NOT-READ = documented, no reader
in the engine; DEAD = spec says PM's class never uses it; DEFAULT = engine substitutes a value when the key is absent;
UNDOC = engine reads it, no doc lists it as a key of that class; UNREAD-BINDING = code or spec says the key -> member
binding is not read from the asm.

| family (terms) | key | engine read (file:line) | doc | what it controls | flags |
|---|---|---|---|---|---|
| all (decoded, outs, zzie/zzxc, zzor) | window.t_max | families/decoded.hpp:153; outs.hpp:218; zzie.hpp:55; zzor.hpp:32 | P (engine-only table) | session close on the trading clock for trade / order hooks | ENGINE-ONLY; no default: NaN makes the hooks inert (zzor counts nothing, zzxc off); zzbd hard-codes 14550 instead (families/zzbd.hpp:59) |
| decoded | window.am_open / am_close / pm_open / pm_close | families/decoded.hpp:152 | P (engine-only table) | local-tod snapshot windows of the decoded averages | ENGINE-ONLY; every other family writes the same windows as literals (Table 2) |
| ZZAA (zzaa) | (none) | - | P: "Keys: none named" | - | - |
| ZZAB (zzab, zzab2) | hl | families/zzab_pm.hpp:35, 43 | P: "key names unread" | Ema half-life (trading-clock s) | UNREAD-BINDING (PARAMS: "bin width w / count n (key names unread)") |
| ZZAB | blen | families/zzab_pm.hpp:35, 44 | P: "key names unread" | bin width of the time sampler | UNREAD-BINDING; bin count ceil(14400 / blen) "Assumed (unread)" |
| ZZAB | loadCp | families/zzab_pm.hpp:45 | P (common table lists GH, HX, MH, SA, XU, ZS only) | restore the Ema from yesterday's .jz | UNDOC for this class; absent / 0 = no seed |
| ZZAG (zzag, zzag2) | lvlId | families/zzag.hpp:117, 120 | P, S | levels walked; 0 = moments path, < 0 = all | DEFAULT -1 (all) when NaN (zzag.hpp:120-121) |
| ZZAL (zzal) | hl | families/zzal.hpp:24, 65 | P, S | half-life of the two size Emas | inert when absent |
| ZZAL | ptdata / ptdata2 | table ZZAL fields an, bn, da, db (zzal.hpp:27-31); ZZDS field mb (zzal.hpp:33) | P, S | yesterday's ZZAL / ZZDS rows | path keys not read (table by name) |
| ZZAL | dump | not read | P, S | raw-sum output mode | NOT-READ (dump branch not coded, zzal.hpp:92) |
| ZZAV (zzav, zzav2) | hl | families/outs.hpp:277, 280 | P, S | Ema half-life | - |
| ZZAV | fxs | families/outs.hpp:281 | P, S | first fxs seconds of each minute count | DEFAULT 60 (whole minute) when absent (outs.hpp:178, 282) |
| ZZBA (zzba) | (none) | - (rule half-lives are literals, families/zzba.hpp:12-13) | P: "none named" | - | half-lives hard-coded, not read (Table 2) |
| ZZBD (engine only) | (none) | - (literals, families/zzbd.hpp:19, 44-47) | P | - | half-lives hard-coded |
| ZZBO (zzbo) | hl | families/zzbo.hpp:38, 95 | P, S | half-life of both Emas | inert when absent |
| ZZBO | lvlId | families/zzbo.hpp:38 | P, S | levels in the depth denominator; 0 = raw sums | inert when absent |
| ZZBO | blen | families/zzbo.hpp:38, 94 | P, S | bin width (push cadence) | inert when absent or <= 0 |
| ZZBS (zzbs, zzbs2) | blen | families/zzbs.hpp:35, 45-46 | P, S | bin width of the two samplers | term skipped when absent / <= 0 |
| ZZBS | qbt | families/zzbs.hpp:35, 44 | P, S | number of price cells | term skipped when absent / <= 0 |
| ZZBT (zzbt, zzbt2) | cutoff | families/zzbt.hpp:188, 214 | P, S | quantile fraction X of pass 2 | term discovered by this key |
| ZZBT | hl | families/zzbt.hpp:194 | P, S | total-volume Ema half-life | no default: NaN if cutoff present and hl absent |
| ZZBT | lhl | families/zzbt.hpp:195 | P (engine-only table) | level-Ema half-life [0x168] | ENGINE-ONLY name ("the PM key name is unread"); DEFAULT = the term's hl (zzbt.hpp:195-196) |
| ZZCB (zzcb) | zzcb.r.half | families/decoded.hpp:150 | P (engine-only table) | half-life of the decoded average | ENGINE-ONLY; family status::open |
| ZZDW (zzdw) | hl | families/zzdw.hpp:22, 39 | P, S | Ema half-life | inert when absent |
| ZZDW | blen | families/zzdw.hpp:22 | P, S | bin width (once-per-bin push) | inert when absent / <= 0 |
| ZZDW | ptdata | table ZZHL field n (zzdw.hpp:26) | P, S | yesterday's bid order count per minute | path key not read |
| ZZEB (engine only) | zzeb.p.half / zzeb.r.half | families/decoded.hpp:145-146 | P (engine-only table) | half-lives of the mid average / zzeb.r | ENGINE-ONLY |
| ZZEF (zzef, zzef2) | hl | families/zzef.hpp:28, 36 | P, S | Ema half-life | term needs it |
| ZZEF | lvlIdxList.<j> | families/zzef.hpp:28, 38 | P, S | 0-based level indices summed | entries outside [0, 10) skipped |
| ZZEG (zzeg) | hl | families/zzeg_pm.hpp:31 | - (P: "Keys: none named"; S silent) | Ema half-life of the span average | UNDOC; inert when absent |
| ZZEG | loadCp | families/zzeg_pm.hpp:34 | - | restore the Ema from the .jz | UNDOC |
| ZZEG (zzeg2) | prevDays, blen | not read (code comment families/zzeg_pm.hpp:69: "cfg: prevDays and blen, no hl, no loadCp") | - | days of the prior channel; bin width | NOT-READ and UNDOC in PARAMS; half-life is the literal 300.0 "the ctor default when hl is absent", form "under grade" (zzeg_pm.hpp:79) |
| ZZEL (zzel) | (none) | sod constants only | P | - | - |
| ZZEU (zzeu, zzeu2) | bts | families/outs.hpp:258, 261 | P (engine-only table) | ring length N in snapshots | ENGINE-ONLY name for N |
| ZZEU | lvlIdxList.<j> | families/outs.hpp:263 | P, S | level indices of the depth sums | entries outside [0, 10) skipped |
| ZZFB (zzfb, zzfb2) | blen | families/zzfb_out.hpp:40, 48 | P ("bin width (unread)"), S | bin width of the amount grid | UNREAD-BINDING per PARAMS |
| ZZFB | forH | not read | P ("listed as a zzfb key", role unread) | session check on index records | NOT-READ ("HELD ... forH's session check on index records not applied", zzfb_out.hpp:11) |
| ZZFE (zzfe, zzfe2) | bts | families/outs.hpp:270, 273 | P (engine-only table) | ring length N | ENGINE-ONLY; "to confirm"; ZZFE.md Open: "cfg key behind N" |
| ZZFQ (zzfq) | hl | families/zzfq.hpp:41, 125 | P, S | half-life of a bucket's two Emas | inert when absent |
| ZZFQ | blen | families/zzfq.hpp:41, 124 | P, S | push cadence | inert when absent / <= 0 |
| ZZFQ | ptdata | table ZZGW, six fields (zzfq.hpp:42, 50) | P, S | yesterday's volume-at-price fields | path key not read; inert without the table |
| ZZGH (zzgh, zzgh2) | blen | not read | P, S | bin width / slot grid | NOT-READ: slot counts 948 / 1422 are template literals (families/zzgh.hpp:109, 129) |
| ZZGH | loadCp / dumpCp | not read (seed always applied) | P, S | carry T[] and the offset across days | NOT-READ as a flag |
| ZZHI (zzhi, zzhi2) | lvlId | families/zzhi.hpp:181, 187 | P, S | levels walked; <= 0 = all | DEFAULT -1 when NaN or <= 0 (zzhi.hpp:181-182) |
| ZZHI | ptdata | table ZZVC (zzhi.hpp:185, 222) | P, S | yesterday's order-size stats per bin | path key not read |
| ZZPP (zzpp, ...) | lvlId | families/zzhi.hpp:188-189 | P, S | levels walked; 0 = cbrt(F) path; < 0 = all | DEFAULT -1 when NaN or < 0 (zzhi.hpp:189-190) |
| ZZPP | ptdata | table ZZQI (zzhi.hpp:186) | P, S | yesterday's order counts | path key not read |
| ZZHJ (zzhj) | zzhj.p.half / .step / .count | families/decoded.hpp:141-143 | P (engine-only table) | half-life, slot step, slot count | ENGINE-ONLY |
| ZZHK (zzhk) | hl | families/zzhk.hpp:23, 40 | P, S | > 0 enables the Ema-depth path | UNREAD-BINDING in code ("UNREAD binding: [0x100] <- hl", zzhk.hpp:27) while ZZHK.md:6 gives the store 0xf206a |
| ZZHK | lvlId | families/zzhk.hpp:23, 40 | P, S | clip of the per-side level count | UNREAD-BINDING in code (zzhk.hpp:28) while ZZHK.md:6 gives 0xf2148 |
| ZZHO (zzho, zzho2) | hl | families/zzho.hpp:32, 43 | P, S | half-life of the four Emas | term needs it |
| ZZHT (zzht) | bts | families/outs.hpp:250, 253 | P (engine-only table) | ring length N | ENGINE-ONLY; ZZHT.md Open: "cfg key behind N (DWORD [0x100])" |
| ZZHX (zzhx) | hl | families/zzuc.hpp:52, 142 | P, S | U / D Ema half-life | inert when absent |
| ZZHX | hlf | families/zzuc.hpp:52, 142 | P, S | half-life of EMA(RSI) | inert when absent |
| ZZHX | blen | families/zzuc.hpp:52, 139 | P, S | bin width | inert when absent / <= 0 |
| ZZHX | hlr | not read | P, S (ctor binding listed) | half-life of the abs(RSI - EMA) Emas | NOT-READ (only zzhx.d is produced) |
| ZZHX | factor | not read | P, S | scale of output a | NOT-READ |
| ZZHX | loadCp | not read (seed always applied, zzuc.hpp:61) | P, S | carry uEma / dEma / rEma | NOT-READ as a flag |
| ZZIE (zzie .. zzie5) | lvlId | families/zzie.hpp:50-51 | P, S | levels walked; <= 0 = all | DEFAULT -1 when NaN or <= 0 (zzie.hpp:52) |
| ZZIE | ptb | families/zzie.hpp:51 | P ("cfg key binding listed as open in ZZIE.md") | weight mode: 1 = remaining qty, else 1 per order | UNREAD-BINDING; DEFAULT weight 1 when absent |
| ZZIE | ptdata | table ZZQI fields s, m (zzie.hpp:46-48) | P, S | yesterday's age thresholds | path key not read |
| ZZXC (zzxc) | ptdata | table ZZXC fields q, n (zzie.hpp:54-58) | P, S | yesterday's interval sums | path key not read |
| ZZXC | dump | not read | P ("dump flag (key unread)") | raw-sum mode | NOT-READ |
| ZZJA (zzja) | prevDays | families/zzja.hpp:25, 40 | P, S | days behind the profile H: selects field h<N> / sod key zzja.s<N> | inert when absent or < 1 |
| ZZJA | forH | not read | P, S ("'forH' -> BYTE [0x150] (default when absent; zzja has none)") | session-check flag | NOT-READ (spec: ctor reads it, cfg has none) |
| ZZJA | (table) | table ZZJAH field h<N> (zzja.hpp:28-29); sod zzja.s<N> (zzja.hpp:30) | S ("filled outside ZZJA's term code") | profile H and scale | PARAMS Open: "H's source ... and the scale" |
| ZZJB (zzjb, zzjb2) | blen | not read (rule path, no rc) | P ("blen (engine header)") | slot grid of the carried profile | NOT-READ |
| ZZJX (zzjx .. zzjx3) | blen | families/zzjx.hpp:141, 144 | P, S | bin width | term discovered by this key |
| ZZJX | qbt | families/zzjx.hpp:145 | P, S | number of price cells | DEFAULT 1 when absent or < 1 (zzjx.hpp:148) |
| ZZJX | hl | not read | P, S, PM_QUIRKS #16 | - | DEAD ("hl is not read by ZZJX's ctor") |
| ZZSF (zzsf) | hl | families/zzjx.hpp:159, 204 | P, S | Ema half-life | inert when absent |
| ZZKO (zzko) | hl | families/zzko.hpp:29, 76 | P, S | Ema half-life | inert when absent |
| ZZKO | fxs | families/zzko.hpp:32 | P, S | first fxs seconds of each minute | DEFAULT 60.0 when absent (zzko.hpp:33) |
| ZZOW (zzow, zzow2) | hl | families/zzko.hpp:35, 77-78 | P, S | Ema half-life | term skipped when absent |
| ZZOW | dir | not read as a key | P, S | "s" = log1p(qty) / i, "ns" = count / i | NOT-READ: mode fixed by the term NAME (zzow -> s, zzow2 -> ns; zzko.hpp:6) |
| ZZOW | ls | not read | P ("read by the ctor; role unread"), S | unread | NOT-READ; role unread |
| ZZKP (zzkp) | hl | families/outs.hpp:285, 288 | P, S | half-life of the two notional Emas | term needs it |
| ZZLF (zzlf) | lt | families/zzlf.hpp:67, 80 | P, S | look-back in seconds | inert when absent |
| ZZLF | lvlId | families/zzlf.hpp:66 | P, S | the rung of the ladder | DEFAULT 1 when absent (zzlf.hpp:76; ctor default 1 per ZZLF.md:13) |
| ZZLF | low | families/zzlf.hpp:70 | P, S | quantile code of the size bound (ZZAC column) | absent / <= 0 = no size bound |
| ZZLF | high | not read | S (ZZLF.md:13: "[0x11c] int `high`"); not in P | unread | NOT-READ; spec says the ctor reads it |
| ZZLF | ptdata | tables ZZDS (zzlf.hpp:68), ZZAC fields as.q / bs.q (zzlf.hpp:71-74); sod zzso.vr / zzlf.<field> (zzlf.hpp:53-54) | P, S ("`ptdata` is not read by this ctor's getter calls") | scale and size-bound tables | scale "under grade" |
| ZZLK (zzlk ...) | lvlId | families/zzyj.hpp:68-69 | P, S | levels walked; <= 0 = all | DEFAULT all levels when NaN / <= 0 (zzyj.hpp:70) |
| ZZLK | ptdata | table ZZUGSS (zzyj.hpp:51-54) | P | yesterday's band (m, s) | path key not read |
| ZZMH (zzmh) | hl | families/zzxu_pm.hpp:93 | P, S | Ema half-life of zzmh.r | DEFAULT 10.0 when absent (zzxu_pm.hpp:94) -- ZZMH.md:9 says "ctor default 300" |
| ZZMH | m | families/zzxu_pm.hpp:96 | P, S ("binding inferred") | output divisor C | UNREAD-BINDING; inert when absent |
| ZZMH | s | families/zzxu_pm.hpp:93; rules.hpp:97 | P, S ("binding inferred") | drawdown scale | UNREAD-BINDING; DEFAULT 2.0 at both sites -- ZZMH.md:10 gives the ctor defaults of the two doubles as 1152 and 100 |
| ZZMH | loadCp | not read (seed always applied) | P, S | carry r.* and hm | NOT-READ as a flag |
| ZZMO (zzmo) | lt | families/zzmo.hpp:23, 28 | P, S | look-back in seconds | term discovered by this key |
| ZZMO | lvlId | families/zzmo.hpp:26 | P, S | levels walked | DEFAULT 1 when absent (zzmo.hpp:27; ctor default 1 per ZZMO.md:11) |
| ZZOE (zzoe) | hl / lsq / lvlId | families/zzoe.hpp:26, 61 | P, S | half-life / size-quantile code / level gate N | inert if any absent; lsq not 50 / 90 / 95 falls to column q98 (zzoe.hpp:33) |
| ZZOE | (table) | table ZZAC fields bs.<q> / as.<q> (zzoe.hpp:27, 34-35) | P, S | per-bin size bound | - |
| ZZOP (zzop, zzop2) | hl | families/zzop.hpp:28, 35 | P, S ("default 300") | half-life of the three age Emas | term skipped when absent: the spec's ctor default 300 is NOT substituted |
| ZZOR (zzor, zzor2) | lvlId | families/zzor.hpp:26-27 | P, S | levels walked | DEFAULT -1 when NaN / < 0 (zzor.hpp:28) |
| ZZPE (zzpe) | fn | not read (sod constants) | P, S | barra exposure file | path key not read |
| ZZPK (zzpk) | hl | families/zzpk_pm.hpp:60, 80 | S (ZZPK.md:8); P says "Keys: none named" | Ema half-life | PARAMS stale; inert when absent |
| ZZPK | loadCp | not read (seed always applied; CRUCIBLE_ZZPK_SEED) | S ("binding unread") | carry H / L / D and the Ema | NOT-READ; UNREAD-BINDING |
| ZZPZ (zzpz) | lag.<i> / hl.<i> | families/zzpz.hpp:33, 41-42 | P (engine-only table), S | lag list / bank half-lives | ENGINE-ONLY (PM: rodata 0x17d330 / 0x17d340, cfg entry empty); up to 8 pairs |
| ZZQF (10 terms) | sthspan | families/zzqf.hpp:185 | P, S | kernel window h | terms discovered by this key |
| ZZQF | sOrder | families/zzqf.hpp:186 | P, S | 0 = weighted mean, 1 = local linear | no default (NaN cast to int) |
| ZZQF | jumpval | families/zzqf.hpp:187 | P, S | ZigZag threshold (float) / switch (int) | int term with jumpval <= 0 / NaN: 0.005 until ZZDS h is read (zzqf.hpp:194) |
| ZZQF | jumpval_int | families/zzqf.hpp:188 | P (engine-only table) | 1 = cfg gave jumpval as an int | ENGINE-ONLY; absent = not int |
| ZZQF | ptdata | table ZZDS field h (zzqf.hpp:213-214) | P, S | per-stock price level for the int terms | - |
| ZZQF (zzqf2) | forOut | not read | P, S, INPUTS.md | string list, unread | NOT-READ ("engine reads no strings yet") |
| ZZQO (zzqo) | ptdata | table ZZQO field q (families/zzyg.hpp:62) | P, S | divisor of output d | - |
| ZZQO | dump | not read | P ("key unread") | raw mode | NOT-READ |
| ZZRB (zzrb) | hl / mlc | families/zzrb.hpp:32, 71 | P, S | half-life / fill count at which an order counts | inert if either absent |
| ZZRG (zzrg) | hl | families/zzrg.hpp:25, 84 | P, S | half-life | inert when absent |
| ZZZS (zzzs) | hl | families/zzrg.hpp:25, 85 | P, S | half-life | inert when absent |
| ZZZS | loadCp | not read (seed always applied, zzrg.hpp:31) | P, S | carry three Emas | NOT-READ as a flag |
| ZZRI (zzri, zzri2) | dir | not read as "dir"; engine key `<name>.ns` families/zzri.hpp:26 | P, S | "s" = log1p(qty) weights, "ns" = order count | ENGINE-ONLY override name; DEFAULT by term name (zzri = s, zzri2 = ns) |
| ZZRO (zzro, zzro2) | hl | families/zzro.hpp:88, 91 | P, S | half-life of the three Emas | term discovered by this key |
| ZZRO | lvlId | families/zzro.hpp:92 | P, S | levels in the micro-price | DEFAULT -1 when NaN / < 0 (zzro.hpp:93) |
| ZZSA (zzsa, zzsa2) | hl | families/zzsa_pm.hpp:34, 42 | P, S | Ema half-life | term skipped when absent |
| ZZSA | blen | families/zzsa_pm.hpp:34, 43-44 | P, S | bin width of the high / low samplers | term skipped when absent |
| ZZSA | loadCp | families/zzsa_pm.hpp:45 | P, S | restore the Ema | absent / 0 = no seed |
| ZZSA | dumpCp | not read | P, S | save state | NOT-READ (engine dumps regardless) |
| ZZSO (zzso) | hl / lsq / lvlId | families/zzso.hpp:70, 132 | P, S | half-life / size-quantile code / band N | inert if any absent; lsq not 50 / 90 / 95 falls to q98 (zzso.hpp:81) |
| ZZSO | ptdata | table ZZAC (zzso.hpp:71, 83-84); sod zzso.vr (zzso.hpp:85) | P, S | size bound per bin; vr scale | missing vr = no push |
| ZZTS (zzts) | dump | families/zzts.hpp:25, 38 | P, S | raw-sum mode | absent / 0 = normal mode |
| ZZTS | ptdata | table ZZTS field q (zzts.hpp:23-24) | P, S | yesterday's notional | inert without the table |
| ZZTX (engine only) | zztx.r.half | families/decoded.hpp:144 | P (engine-only table) | half-life | ENGINE-ONLY; family status::open |
| ZZUC (zzuc) | hl / blen | families/zzuc.hpp:37, 139-140 | P, S | half-life / push cadence | inert if absent or blen <= 0 |
| ZZUC | ptdata | table ZZUG, six fields (zzuc.hpp:42-48) | P, S | yesterday's order-size stats | - |
| ZZUI (engine only) | zzui.r.half / .step / .count / .window / .fast / .slow | families/decoded.hpp:147-149, 192-193, 210-211 | P (engine-only table, "guessed") | half-life, slot grid, adaptive-average window and constants | ENGINE-ONLY, guessed; window / fast / slow have no default |
| ZZUP (zzup) | (none) | - (rule literals) | P: "none named" | - | half-lives hard-coded |
| ZZVM (zzvm, zzvm2) | hl | families/outs.hpp:244, 247 | P, S | half-life of the VWAP Ema | term discovered by this key |
| ZZVX (zzvx) | hl | families/zzvx_pm.hpp:24 | - (P: "none named"; S: "Ctor params not re-read") | half-life of the six range Emas | UNDOC; DEFAULT 30.0 when absent (zzvx_pm.hpp:25) |
| ZZWA (zzwa) | ptdata0 / ptdata / ptdata2 | sod zzwa.fs (state.hpp:157); tables ZZWA fields aq, bq, bn, an (zzwa.hpp:49-56), ZZMS field n (zzwa.hpp:50, 57) | P, S | free float, yesterday's profiles | inert without ZZWA / ZZMS |
| ZZWA | dump | not read | P, S | raw mode | NOT-READ |
| ZZWA | useOb (cfg top level) | not read | P, S | full-book walk in slot 7 | NOT-READ (always on) |
| ZZWF (zzwf) | hl / lq | families/zzwf.hpp:33, 81 | P, S | half-life / quantile code into ZZCR | inert if either absent; lq not 50 / 90 / 95 falls to q98 (zzwf.hpp:38) |
| ZZWF | mlc | not read | P, S, PM_QUIRKS #16 | - | DEAD ("read into [0x140] but no slot uses it") |
| ZZWF | pair | no reader found in the engine | P (engine-only table: "ZZWF engine switch") | which ZZCR groups are BUY / SELL | doc names a key the engine no longer reads; the switch is now CRUCIBLE_ZZWF_B / _S (zzwf.hpp:41-42) |
| ZZWF | (table) | table ZZCR, row 0 (zzwf.hpp:48-50) | P, S | per-stock thresholds | - |
| ZZWJ (zzwj) | lb.<i> | families/zzwj.hpp:29 | P (engine-only table), S | lookbacks L_k | ENGINE-ONLY (PM: rodata 0x17e720, cfg has name / type only); up to 8 |
| ZZXO (zzxo) | blen | families/zzxo.hpp:35 | P, S | bin width | DEFAULT 10.0 when absent or <= 0 (zzxo.hpp:30, 36) |
| ZZXO | dump | not read | P ("sentinel flag (never set)") | - | NOT-READ |
| ZZXT (zzxt .. zzxt6) | hl | families/zzxt.hpp:36, 48 | P, S | half-life of the mean / sd Emas | term skipped when absent |
| ZZXT | lvlId | families/zzxt.hpp:36, 47 | P, S | mode: 0 = ZZUG-cd formula, else band count over lvlId levels | term skipped when absent |
| ZZXT | ls | not read | P ("role unread ... probably a pre-open flag"), S | unread | NOT-READ; role unread |
| ZZXT | ptdata | table ZZUGSS fields cd, ab (zzxt.hpp:51) | P, S | prior and divisor | - |
| ZZXU (zzxu) | hl | families/zzxu_pm.hpp:19 | P, S | half-life of both Emas | DEFAULT 300.0 (zzxu_pm.hpp:20; ZZXU.md: "default 300.0, K 17a9d0") |
| ZZXU | tm | families/zzxu_pm.hpp:19 | P, S | band multiplier | DEFAULT 3.0 (zzxu_pm.hpp:21; "K 17af78") |
| ZZXU | loadCp | not read (seed always applied) | P, S | carry high / low / bands | NOT-READ as a flag |
| ZZYG (zzyg, zzyg2) | hls.<i> | families/zzyg.hpp:44, 57 | P, S | bank half-lives | entries until the first absent pair (max 8); per-element loop "not traced" |
| ZZYG | btsList.<i> | families/zzyg.hpp:44, 58 | P, S | lag depth L_i | same |
| ZZYJ (zzyj .. zzyj5) | lvlId | families/zzyj.hpp:61-62 | P, S | levels walked; < 0 = all | DEFAULT all levels when NaN / < 0 |
| ZZYJ | hl | families/zzyj.hpp:63 | P, S | > 0 = Ema band, 0 = ZZUG static band | DEFAULT 0.0 when absent (zzyj.hpp:64) |
| ZZYJ | ptdata | table ZZUGSS fields m, s, ab (zzyj.hpp:51-54) | P, S | band | - |
| ZZZL (zzzl, zzzl2) | blen | families/zzzl.hpp:54 | P, S | bin width | term skipped when absent / <= 0 |
| ZZZL | forH | families/zzzl.hpp:62 | P, S | index records must pass the session check | absent / 0 = ungated |
| ZZZL | prevDays | not read | P, S | number of reference days | NOT-READ: 3 lags are a literal (zzzl.hpp:47-48, 69) |
| ZZZL | hl / lvlIdxList | not read | P, S ("defaults, unset") | - | NOT-READ (unset in cfg) |
| ZZZL | (tables) | table ZZZLM fields s<d>, i<d> (zzzl.hpp:68-73); sod zzzl.x / u / y / v<d>, zzzl.beta (zzzl.hpp:75-80) | S | reference opens / closes / minute prices, beta | - |
| all | name / type | not read as keys (term names are the rc prefixes; class = the family struct) | P | term name, class | - |
| all | dumpCpFile / loadCpFile (policy level) | not read by rc (seed file is a CLI input) | P, STATUS.md | checkpoint paths | - |

## Table 2 -- parameters that are NOT in the config (hard-coded in PM's binary / ctor defaults), per family

Status column: the words of the code comment or spec (READ = from the disassembly, PROBED = runtime probe, GRADED = confirmed by score only, GUESSED / unread / open / under grade as quoted; "none stated" = no evidence word found). Classification prefixes in capitals were added by the reader only where the quoted words make the kind plain.

### Part A -- shared helpers and families zzab .. zzie (paths relative to research/engine/cpp/)


#### shared (state.hpp refs used by this slice, decoded.hpp, outs.hpp, variants.hpp)

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| shared pm_ema | 20.0 | gap over 20 half-lives restarts the Ema (decay factor 0) on push | families/decoded.hpp:53 | "The runtime's half-life average ... a gap over 20 half-lives restarts it" -- none stated (no address) |
| shared pm_ema | 1e-10 | Ema sum snapped to 0 when abs(sum) < 1e-10 after a push | families/decoded.hpp:56 | "tiny sums snap to 0" -- none stated |
| shared pm_ema | max(t_last, now) | Ema time runs through max(): never goes back | families/decoded.hpp:50 | "time runs through max()"; zzbo.hpp:30 cites "The Ema push 0x1329d0 keeps t = max(t', last t)" (READ, in zzbo) |
| shared pm_ema | first push decay 0 / weight 1.0 | first update has d = 0 (state replaced), w = w*d + 1.0 | families/decoded.hpp:53-54 | none stated |
| shared | 0.6931472 (pm_ln2) | ln 2 as PM's short literal, used in every decay | state.hpp:29 (used decoded.hpp:53, outs.hpp:163-170, zzbt.hpp:33) | defined outside this slice; outs.hpp:129 calls exp(-(c * r)) "the coded one" |
| shared carry | 14220.0 | loadCp Ema time = t_saved - 14220 | families/decoded.hpp:72 | PROBED: "PM's dump of a 1204 replay cut at 09:31, 300 stocks: seed.t - dump.t = 14220.0 exactly" |
| shared slot_first | t > 0; k >= count -> no update | slot sampler: first snapshot of each slot, none past the last slot | families/decoded.hpp:87-89 | "the runtime's slot samplers: no update past the last slot" -- none stated; family decoded is status::guessed (decoded.hpp:97) |
| shared ema read-out | r >= 20.0 -> 0 | slot-7 read-out: decayed sum is 0 at/past 20 half-lives (note >= here, > in pm_ema push) | families/outs.hpp:161 | "0 past 20 half-lives" -- none stated; ZZAV.md (spec): "when 0 < r < 20" |
| shared ema read-out | dt <= 0 -> sum unchanged | no negative decay on read-out | families/outs.hpp:159 | ZZAV.md (spec): "unchanged when dt <= 0" |
| shared ema read-out | exp(-pm_ln2 * r), r = dt / hl | floating-point form of the read-out decay factor | families/outs.hpp:170 | "the coded one"; "the vote on the factor's form (DECAY_OUT) left the coded form best, so what is decayed TO is the open point" (outs.hpp:139-140) -- open |
| shared ema read-out | 0.693147180559945309417232121458 | exact-double ln 2, probe form 6 only | families/outs.hpp:168 | probe (CRUCIBLE_DECAY_OUT=6) |
| shared session window | 34199.99999..41550 / 46799.99999..54150 (local sod, both ends inclusive) | snapshot session windows 09:30-11:32:30 / 13:00-15:02:30 (outs::in_window) | families/outs.hpp:298 | none stated at the definition; zzfb_out.hpp:2 "Slot 5: tod windows 09:30-11:32:30 / 13:00-15:02:30" (slots "read 2026-12-04") |
| shared ring gate | 34199.99999 <= tod < 41550 or 46799.99999 <= tod <= 54150, tod = floor of whole seconds | slot-5 ring gate of ZZPZ / ZZYG / ZZWJ (AM end EXCLUSIVE, PM end inclusive) | families/outs.hpp:316-319 | READ: "(0x1052a0..0x105564, read): tod = (int)rec+0x20 + 8 h mod 1 day" |
| shared rec+0x20 clock | exchange stamp | PM's rec+0x20 taken as the exchange second | families/outs.hpp:299-301 | GRADED: "(1202 grade, exchange vs local: zzrb .048 -> .498, zzwj up on all four)" |
| shared rec20_clk | 46800.0 / 34200.0 / 39600.0 | exchange second -> trading clock (s < 46800 ? s - 34200 : s - 39600); no lunch freeze | families/outs.hpp:321 | none stated |
| shared mid_of | 1e-10 | quote validity: side valid when px >= 1e-10; one side -> that side; none -> NaN | families/outs.hpp:294-296 | "PM's snapshot price rule" -- none stated |
| shared one-side | hold / inf / side-as-mid | one-sided book handling (zzro, zzhk.d, zzal.f, zzef, zzqf) | families/variants.hpp:90-98 | GRADED: "graded 2026-12-09: 1208 exact >= .999 144 -> 173, 1204 30 columns up, none down"; PM_QUIRKS #28 |
| zzvm (outs) | t > 0, q > 0, w != 0 else 0.0 | output V / E gate | families/outs.hpp:27 | ZZVM.md (spec): "Zero before the open or when Q <= 0"; spec Open: push time is rec+0x18 receive clock "Engine gap" |
| zzvm (outs) | seed needs q > 0 and a > 0 | loadCp of cumulative pair .c.v / .c.tpv and Ema .c.re.* | families/outs.hpp:230-241 | GRADED: "1204: zzvm exact .0001 -> .669, pearson .9992 (with a fresh Ema instead: pearson .106)" |
| zzht (outs) | 1e-5 | out = 0 when abs(sumA + sumB) <= 1e-5 | families/outs.hpp:56 | none stated |
| zzht (outs) | fill < n -> 0 | no output until the ring is full | families/outs.hpp:54 | ZZHT.md (spec): "while ring A is not yet full (fill [0x124] < N): out = 0"; spec Open: "cfg key behind N (DWORD [0x100])" |
| zzht (outs) | side < 0 = sell (byte 0xff) | side convention | families/outs.hpp:40 | "side byte 0xff" -- none stated |
| zzeu (outs) | V1 = ASK, V2 = BID | side order of the two sums | families/outs.hpp:60-61 | GRADED: "bid first grades pearson -1.0000 on zzeu / zzeu2" |
| zzeu (outs) | level index range 0..9 (10 levels) | lvlIdxList entries accepted only when 0 <= v < 10; up to 10 list slots read | families/outs.hpp:262-264 | none stated |
| zzeu (outs) | 1.7976931348623157e308 | DBL_MAX test: non-finite ratio -> 0; top1 == 0 or top2 == 0 -> 0 | families/outs.hpp:87-89 | none stated |
| zzeu (outs) | missing level = absent | level past the level count is skipped | families/outs.hpp:73 | "PM skips indices past the level count" -- none stated |
| zzfe (outs) | first return = 0 (prev starts at p) | first snapshot pushes a 0 return | families/outs.hpp:102-104 | PROBED: "1203 sid 333, PM -t = 1/sqrt 2 at 09:30:03 and 2/sqrt 3 at 09:30:06 are rings {0, x} / {0, x, x}" |
| zzfe (outs) | fill < 2 -> -0.0; non-finite -> -0.0 | undefined t-stat gives negative zero | families/outs.hpp:120-122 | "-0.0 when undefined" -- none stated |
| zzfe (outs) | (k - 1) | sample variance divisor n - 1 | families/outs.hpp:121 | none stated |
| zzfe (outs) | ring length key bts | which cfg key holds N | families/outs.hpp:270 | "ring length under the cfg key bts (to confirm)"; ZZFE.md Open: "cfg key behind N for zzfe / zzfe2" |
| zzav (outs) | -3.0 / 3.0 | clip of the pushed imbalance | families/outs.hpp:178, 277 | READ: "clip constants 17af70 / 17af78"; "clip fixed at [-3, 3]" |
| zzav (outs) | 60 (default start) / fmod(lsod, 60.0) > start | only first fxs seconds of each minute on LOCAL time; later: clear, no push | families/outs.hpp:178, 180 | READ: "slot 2 (confirmed 0xca5be..0xca790)"; the default 60 itself: none stated |
| zzav (outs) | 1.7976931348623157e308 | non-finite x -> 0 before clip | families/outs.hpp:187 | none stated |
| zzav (outs) | price <= 0 orders still push | SZ market / best-own orders push (0 notional) and clear the minute window | families/outs.hpp:338-342 | GRADED: "1204 grade: zzav exact .410 -> .564, zzav2 .386 -> .585 vs the price > 0 gate" |
| zzav (outs) | out = decayed sum (not mean) | slot-7 value | families/outs.hpp:190 | ZZAV.md Open: "Confirm out = weight-normalised mean vs raw [0x130]" |
| zzkp (outs) | cbrt of decayed sums; s == 0 -> 0 | out = (A - B) / (A + B) | families/outs.hpp:204-205 | GRADED: "1204 pearson 1.0000 (the cumulative notional .58, the Ema mean .24)" |
| zzkp (outs) | SH delete excluded, price > 0 required | which orders push | families/outs.hpp:343 | none stated |
| outs family | status::guessed | family status flag | families/outs.hpp:211 | "guessed" |
| outs trade gate | t > 0 and t <= window.t_max and trade_px > 0 | trade-hook session gate on the trading clock (t_max from the private constants) | families/outs.hpp:332, 340 | "session gate (the trade hook has no local time)" -- none stated |
| outs dump | 14400.0 | zzav dump read-out time | families/outs.hpp:374 | none stated (dump only) |

#### decoded (zzhj.p, zztx.r, zzeb.p/.r, zzui, zzcb.r) -- status::guessed (decoded.hpp:97)

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| decoded window | am/pm open/close inclusive both ends | in_window from window.* keys (private) | families/decoded.hpp:152-154 | none stated; family "guessed" |
| decoded px_of | mid when both quote and ask >= bid, else ask, else bid, else snapshot px (NaN tests, no 1e-10) | "the runtime's price" | families/decoded.hpp:156-162 | none stated; decoded.hpp:244 "Open: PM's px (rec+0x60, else book mid, else rec+0x58) vs our snapshot price" |
| zzhj (decoded) | 16 | default length of yesterday's zzhj.c table | families/decoded.hpp:106 | ".jz loadCp: 152 on 1130; CRUCIBLE_HJ_PREV: 16" -- none stated |
| zzhj (decoded) | 30.0 / 900.0 | quarter-hour index i2 = floor((t + 30) / 900) (acc2 variant) | families/decoded.hpp:171 | none stated (acc2 is a variant; model uses acc1) |
| zzhj (decoded) | 1e-10 | yesterday's value must be > 1e-10 to enter the log | families/decoded.hpp:172-173 | none stated |
| zzhj (decoded) | px > 0 and delta amount > 0 | accumulate gate for x * log(px / v[k]) | families/decoded.hpp:169 | READ (slot): "slot 5 0xe71e0: += delta amount * log(px / v[k]), k = the zzhj.p slot index" |
| zzhj (decoded) | t <= 0 -> 0; w == 0 or mean == 0 -> previous value kept | model column zzhj | families/decoded.hpp:246-252 | READ: "slot 7 0xe5150 (read on screen 2026-12-04)"; "Open: PM's px ... vs our snapshot price" |
| zzhj seed | missing table slot -> 0.0 | NaN entry of zzhj.c.<i> read as 0 | families/decoded.hpp:112 | READ (slot): "slot 5 0xe71e0 reads v[k], vector [0x170]" |
| zzeb (decoded) | -p log2 p, p = px / Ema SUM | zzeb.r input uses the price average's sum (not mean) | families/decoded.hpp:178-181 | comment "the 100 s price average's sum just updated" -- none stated; zzeb.hpp:1 "zzeb.r is open" |
| zzcb (decoded) | default side = ask | level-1 size summed on the ask side | families/decoded.hpp:105, 183 | "side probe; default ask"; slots cited "slots 3 / 5 @ d2760 / d3a00"; zzcb.hpp:1 "zzcb.r fits no clock x half-life x input yet" status::open |
| zzcb (decoded) | side < 0 adds amount | sell amount accumulator | families/decoded.hpp:228 | "zzcb slot 3: side byte 0xff adds price x qty" |
| zzcb (decoded) | q > 0 to add; cb_sell != 0 to push | push gates | families/decoded.hpp:185-189 | none stated |
| zzui (decoded) | 2.0 / (x + 1) | Kaufman fast / slow smoothing constants from window keys | families/decoded.hpp:193 | none stated |
| zzui (decoded) | n + 1 samples; sc squared | Kaufman window holds window+1 samples; kama += sc^2 (px - kama) | families/decoded.hpp:195-204 | none stated |
| zzui (decoded) | push only on a full window | zzui.r takes no push before the window fills | families/decoded.hpp:205 | PROBED: "PM's zzui.r takes no push before 09:31 (1204 cuts: sum / wgt / t exact at 09:30:03 / 09:31)" |
| zzui (decoded) | zzui.k carried; window starts empty | loadCp of the Kaufman level | families/decoded.hpp:133-134 | PROBED: "PM's 1204 dump at 09:30:03: == seed on 300 / 300" |
| zzui (decoded) | "10-value window" | er_lp10 probe variant | families/decoded.hpp:218-220 | probe output (zzui.er|lp10) |
| zztx (decoded) | sell VWAP - buy VWAP, both q > 0 | zztx.r input; gate t > 0, t <= t_max, trade_px > 0 | families/decoded.hpp:227-237 | none stated |
| decoded loadCp | sum / wgt verbatim, t = saved - 14220 | seeds of zzhj.p, zztx.r, zzeb.p, zzeb.r, zzui.r, zzcb.r | families/decoded.hpp:116-132 | PROBED: "Unseeded, the 1204 cuts read zzhj.p.wgt PM / ours x14.9 at 09:30:03, x1.016 at 10:00, x1.0000001 at 11:30 (t exact)" |

#### zzab

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzab (rule) | 300 | rule Ema zzab2.r half-life, snapshot clock, input price | families/zzab.hpp:12 | status::pinned |
| zzab_pm | px = snapshot LAST price; NaN / 0 -> skip | Ema / sampler input | families/zzab_pm.hpp:67-68 | READ + PROBED: "vtable 0x1b1530, slots 5 0xc3400 / 7 0xc3610 / 12 0xc3720, read on screen 2026-12-04"; "1203 capture back-solve zzab_solve.py" |
| zzab_pm | 1.0 | out = B[k] / r - 1 | families/zzab_pm.hpp:88 | READ: "(17aa40 = 1.0)" |
| zzab_pm | NaN outside [0, count) | B[k] out of range | families/zzab_pm.hpp:87 | READ: "B[k] = NaN (17aa20) outside [0, count)" |
| zzab_pm | r <= 0 (or NaN) -> 0; w == 0 -> r = 0; e <= 0 -> 0 | output guards | families/zzab_pm.hpp:77-85 | READ (slot 7 0xc3610) |
| zzab_pm | k = floor(e / blen) | bin index (ZZAB.md says "k = round(clk / w)") | families/zzab_pm.hpp:86 | code: READ; (spec) ZZAB.md:12 says round -- differs |
| zzab_pm | 14400 / blen (ceil) | sampler bin count | families/zzzl.hpp:25 via zzab_pm.hpp:44 | "Assumed (unread): count = ceil(14400 / blen) as zzzl_bins" |
| zzab_pm | byte [0x170] off | pre-open flag | families/zzab_pm.hpp:10 | "Assumed (unread) ... byte [0x170] off" |
| zzab_pm | loadCp for zzab2 only | Ema restored from .jz zzab2.r.* | families/zzab_pm.hpp:9, 45-46 | READ (slot 12 0xc3720); spec Open: "Which reference [0x108] / [0x110] holds", "A formula detail remains (exact ~.71 / ~.37 with pearson >= .9999)" |

#### zzag / zzaa

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzag | lvlId 0 -> moments; < 0 -> all levels; > 0 -> first lvl levels | DWORD [0x190] semantics | families/zzag.hpp:24 | READ: "ZZAG slot 7 read 2026-12-03 (0xc3c70, lambdas 0xc2a40 / 0xc2c00)"; "cmovs INT_MAX" |
| zzag | population variance, no weight | mean' = (1 - 1/n) mean + x / n, var = S2 / n - mean^2 | families/zzag.hpp:25-35 | READ: "slot-7 lambdas 0xc2a40 / 0xc2c00, read 2026-12-03" |
| zzag | sign-preserving sqrt | sd of a negative variance | families/zzag.hpp:38-39 | READ: "0xc4326: andpd abs, sqrtsd, xorpd sign" |
| zzag | 34200.0 (b.now_s > 34200) | band path zero gate on the snapshot's EXCHANGE clock | families/zzag.hpp:51 | GRADED: "zzag.a / .c exact .91 / .79 -> 1.000 on both days. PM quirk (PM_QUIRKS.md #23)"; gate "slot 7: 0x132aa0(first arg) <= 0 -> memset 0 (unless BYTE [0x194])" |
| zzag | 7200 / 5400 | trading clock -> wall seconds: x <= 7200 ? x : x + 5400 (age includes lunch) | families/zzag.hpp:61 | GRADED: "afternoon PM ages exceed the lunch-free ones by up to 5400 s (600066 14:21:55: 12189 vs 8395)" |
| zzag | 34200.0 | now = local second of day - 34200 | families/zzag.hpp:65, 92 | GRADED: "Ages on the exchange clock, at either end, put every zzag2 column at 0 exact" |
| zzag | band = mean +- 1 sd; old: age > hi, young: age < lo (strict) | band edges of the both-sides moments | families/zzag.hpp:88, 95-97 | READ ("0xc40be..") for the output form; edges: none stated |
| zzag | book+0x10 = ASKS, +0x28 = BIDS; out = (B - A) / (A + B) | side mapping | families/zzag.hpp:67, 102 | GRADED: "Grade J samples (2026-12-03): PM c = engine e and PM e = engine c" |
| zzag | d..f = 0 on band path | unwritten outputs | families/zzag.hpp:108-110 | "d..f are not written on this path (keep their initial 0)" |
| zzag | imb 0 when a == 0 and b == 0 | empty-band guard | families/zzag.hpp:37 | none stated; spec Open: "zzag.c: 2 rows in 10,000" |
| zzaa | a = cancel resting-time sum buy - sell, b = cancel count buy - sell; 0 at t <= 0 | all-day sums | families/zzag.hpp:129-137 | "Guessed: ZZAA's outputs are the all-day sums with buy as the "other" side" |

#### zzal

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzal | 1e-10 | quote validity for the reference price | families/zzal.hpp:38 | none stated |
| zzal | fallback tp.last; kept when NaN or 0 | reference price: mid / ask / bid / last | families/zzal.hpp:39-40 | "kept when invalid" -- none stated |
| zzal | 1e-6 (ask) / 1e6 (bid) | sentinel prices skipped in the full-depth sums (exact equality) | families/zzal.hpp:43, 49 | (spec) ZZAL.md Open: "The equality guards (price == 1e-6 / 1e6) as sentinel skips: confirm against the book's empty-level fill value" |
| zzal | side 1 = asks | side mapping (lvlPlain +0x10) | families/zzal.hpp:3-4 | GRADED: "restored 2026-12-03: grade K with c4f0174 (bids) took a..h from .64-.76 (grade J) to 0; grade L tests asks again" |
| zzal | (v1 + v2) / 2 also when one side empty | one-sided book halves the mean price | families/zzal.hpp:79-83 | PROBED: "PM's b sits at ours - ln 2 exactly (603893 1204 10:08:54: -.72223 vs -.02908)"; PM_QUIRKS #1 |
| zzal | f = inf on an empty side | no guard on log(q2 / 0) | families/zzal.hpp:90 | GRADED (variants.hpp:91); PM_QUIRKS #28 |
| zzal | non-finite -> 0 (fin) | output guard for the other columns | families/zzal.hpp:35, 85-92 | none stated |
| zzal | zero weight keeps previous elr / eim | Ema guard | families/zzal.hpp:58 | "a zero weight keeps the previous value" -- none stated |
| zzal | session gate = ZZRO's | slot-5 gate | families/zzal.hpp:4, 37 | "The slot-5 session gate as ZZRO's"; spec Open: "Slot 8 (clock gate): assumed identical to ZZWA's" |
| zzal | table seek on the local second | ZZAL / ZZDS seek time (file header says "latest exchange second") | families/zzal.hpp:74 vs :4 | "table seek on the local second (rec+0x18; TABLES.md)" -- header comment differs |
| zzal | "Ema150 (bid qty), Ema180 (ask qty)" | comment labels (offsets), both use zzal.hl | families/zzal.hpp:17 | none stated |

#### zzba / zzbd

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzba (rule) | 300, 300 | rule Emas zzba.p (snap_px) and zzba.r (hl_mix), clock "both" | families/zzba.hpp:12-13 | status::pinned |
| zzbd (rule) | 100 / 200 / 100 / 200 | rule Emas pEmaS, rEmaS (snap), pEmaT, rEmaT (trade) | families/zzbd.hpp:44-47 | status::pinned |
| zzbd dr_sum | 200 | return Ema half-life hard-coded | families/zzbd.hpp:19 | none stated (header: "log-return (200 s) averages") |
| zzbd dr_sum | prev log p = 0 at day start | first push of the day is log p1 itself | families/zzbd.hpp:17 | PROBED: "1204 cut dumps: sum(09:30:03) - sum(seed) = log(first price) on every stock"; PM_QUIRKS #8; slots "@ cad70 / cab80" |
| zzbd dr_sum | mean read after the push | drSum += abs(r - mean) | families/zzbd.hpp:35 | "(mean read after the push)" -- READ (slots 3 / 5 @ cad70 / cab80) |
| zzbd | 34199.99999..41550 / 46799.99999..54150 | snapshot session window (own literal copy) | families/zzbd.hpp:55 | none stated |
| zzbd | 14550 | trade gate t <= 14550 = 15:02:30 on the trading clock (hard-coded, not window.t_max) | families/zzbd.hpp:59 | "the trade hook has no local time: 15:02:30 on the trading clock" -- none stated |
| zzbd | p > 0 | price gate | families/zzbd.hpp:32 | none stated |

#### zzbo

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzbo | 86400.0 / 12600.0 / 5400.0 / 18000.0 / 10800.0 / 7200.0 | PM's tod -> trading clock applied a second time to the clock (x < 12600 -> x - 5400; x > 18000 -> x - 10800; else 7200) | families/zzbo.hpp:33-36 | READ: "PM's tod -> trading clock 0x132aa0 ... Slot 5 (0xcc180) ... calls it AGAIN on clk (cc28b)"; GRADED: "Pushing at clk instead grades zzbo.a pearson .981 (vs .9999)" |
| zzbo | 0.0 | Ema stored start time 0 (morning pushes clamp to it) | families/zzbo.hpp:44 | (spec) ZZBO.md Open: "The Ema start time 0 is assumed (ctor value not read)" |
| zzbo | cancels of both sides hit S_b | cancel accounting | families/zzbo.hpp:48-50 | "PM's quirk, reproduced" (header line 3) |
| zzbo | trade side 1 -> S_s -= qty; side -1 -> S_b -= qty | trade accounting | families/zzbo.hpp:65-66 | header "closed ead11c2 + 8064ea3" |
| zzbo | cbrt(S / D), 0 when D <= 0; nlvl == 0 -> raw sums | per-bin push values | families/zzbo.hpp:79-86 | (spec) Open: "nlvl == 0 path: the target of the second push (0x198 vs 0x138) is not confirmed" |
| zzbo | c = b - a | sign of the third output | families/zzbo.hpp:105 | GRADED: "(a - b grades pearson -.98)"; "sign from the 1203 grade" |
| zzbo | no session-window gate on snap, only t > 0 | slot-5 gate | families/zzbo.hpp:74 | none stated |
| zzbo | 14400 / blen bins | bin count | families/zzzl.hpp:25 | see zzab ("Assumed (unread)") |

#### zzbs

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzbs | 1e20 | price valid when finite and 0 < P < 1e20 | families/zzbs.hpp:50 | header: "slot 7 tail, input side and a / b read" |
| zzbs | 1e-10 | quote validity in the P fallback | families/zzbs.hpp:69 | none stated |
| zzbs | P = last px; else mid; crossed -> rec+0x58 (tp.pc); one side -> its best | stored price rule | families/zzbs.hpp:66-73 | "Open: rec+0x58's field" (header line 6); spec Open 2: "rec+0x58 / rec+0x60 field names are by offset" |
| zzbs | B1 push 0.0 when last <= 0 | sampler input when the last price is missing | families/zzbs.hpp:76 | none stated |
| zzbs | window [s, k - 1) with m = k | window end k - 1 regardless of sampler last bins | families/zzbs.hpp:86-92 | PROBED + GRADED: "probe, 000001 1204: both window extracts end at k - 1 on 4,737 of 4,737 recomputes"; "Graded 2026-12-09: zzbs2.b .9645 -> .9999" |
| zzbs | s < m - 2 | first in-range B1 bin must leave at least 2 bins | families/zzbs.hpp:100 | READ ("ZZBS.md a / b read") |
| zzbs | cell = min(floor((x - lo) / (hi - lo) * nb) + 1, nb); hi == lo -> cell 1 | price-cell grid (ZZJX helpers) | families/zzbs.hpp:114-115 | (spec) Open 3: "The cell helpers were not re-read for ZZBS (pairing taken from ZZJX)" |
| zzbs | argmin over nonzero V (strict <), argmax strict > starting at cell 0 | tie rules: first wins | families/zzbs.hpp:120-131 | READ (header) |
| zzbs | output on the first row of a new bin only, 0 elsewhere | output cadence | families/zzbs.hpp:152-161 | PROBED: "1204: PM's zzbs.b is non-zero on exactly one row per 30 s per stock ... smallest non-zero abs value 1e-16, so no threshold" |
| zzbs | unreached trade bin reads last pushed value | gap fill | families/zzbs.hpp:103-104 | (spec) Open 1: "The gap-fill rule of 0x133d50 ... is inferred as carry-forward, not read" |

#### zzbt

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzbt | g > 20.0 -> 0 | decayed weight is 0 past 20 half-lives (strict >, vs >= in ema_decayed_sum) | families/zzbt.hpp:33 | "0 past 20 half-lives" -- none stated |
| zzbt | no dt <= 0 guard | decayed() has no negative-dt clamp (ema_decayed_sum has one) | families/zzbt.hpp:30-34 | none stated |
| zzbt | level map price-sorted, never erased | level list | families/zzbt.hpp:27 | READ: "PM: descending, forward = high -> low; 39d96de"; header "closed 2026-12-03" |
| zzbt | pass 1 until first pred-true; pass 2 counts while S < cut W (strict) | 0x134b50 two passes | families/zzbt.hpp:45-66 | READ: "0x134b50 (39d96de)" |
| zzbt | strict >, first wins; no positive weight -> highest price | best-level tie rule as read | families/zzbt.hpp:72-73 | READ: "0x135110" |
| zzbt | >= / <= (level AT the price counts on both sides) | eq mode default | families/zzbt.hpp:78, 87-95 | PROBED + GRADED: "probe, 001280 1208"; "Graded 2026-12-09: zzbt2.h .9793 -> .9979 (1204)" |
| zzbt | fallback = LOWEST price in the map (fb default 2) | no level with positive weight on the asked side | families/zzbt.hpp:108, 162-165 | GRADED: "1204 zzbt2.h pearson: lo .9913, last .9893, zero / first / p .9846, the highest price .5973"; PM_QUIRKS #2 |
| zzbt | h = -log(P / q) of max SELL-weight level BELOW | definition of output h | families/zzbt.hpp:177-179 | GRADED: "1204: equal to PM on .976 of rows; the "above, sell" reading ~0" |
| zzbt | lg = 0 when q == 0 / NaN or p == 0 / NaN | log guard | families/zzbt.hpp:96 | none stated |
| zzbt | P = best-level mid, kept when invalid; initial 0 | slot-5 price | families/zzbt.hpp:28, 202-204 | header (closed) |
| zzbt | BYTE [0x178] off | no pre-open trades; trade gate only t > 0 and px > 0 (no upper bound) | families/zzbt.hpp:207 | "session windows, no pre-open (BYTE [0x178] off)" -- none stated; spec Open: "The Ema push's NaN branch 0x132a98 is not paged" |

#### zzcb / zzdw / zzeb

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzcb | (no code) | family placeholder | families/zzcb.hpp:1, 10 | status::open: "zzcb.r fits no clock x half-life x input yet" |
| zzdw | next = index + 1; fire when k >= next | once-per-bin trigger | families/zzdw.hpp:31-32 | "Guessed: the new-bin trigger fires once per bin (index >= next, next = index + 1)" |
| zzdw | ZZHL 'n' read at tp.ev_lsod | table seek time | families/zzdw.hpp:35 | "Guessed: ... ZZHL read at the latest exchange second" (code uses ev_lsod) |
| zzdw | cbrt(mean), 0 with no weight | output | families/zzdw.hpp:44 | header "complete"; spec Open: "None." |
| zzdw | whole bid side order count | pushed value | families/zzdw.hpp:33-34 | header "complete" |
| zzeb (rule) | 100 | rule Ema zzeb.p half-life, snapshot clock, input mid | families/zzeb.hpp:12 | status::pinned; "zzeb.r is open" |

#### zzef

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzef | 1e-10 | quote validity (both >= 1e-10 and ask >= bid, else NaN) | families/zzef.hpp:48 | header: "slot 5 exact 2026-12-03" |
| zzef | 1e-5 | touch "stands still" when abs(prev mid - mid) < 1e-5, prev mid > 0 | families/zzef.hpp:54 | header: "slot 5 exact 2026-12-03" |
| zzef | 1e-5 | push only when D = abs(dB) + abs(dA) > 1e-5 | families/zzef.hpp:62 | header: "slot 5 exact 2026-12-03" |
| zzef | 10 levels; index 0..9 | level arrays and lvlIdxList range | families/zzef.hpp:24, 37-39, 66 | none stated |
| zzef | level past the depth reads 0 | missing level value | families/zzef.hpp:44 | "the snapshot's own 0" (header) |
| zzef | one-sided quote: the side that is there as the mid | PM keeps pushing at a limit lock | families/zzef.hpp:49-53 | PROBED/GRADED: "603893 1208 at limit-up: PM adds exactly +1 per snapshot"; "Which number PM uses is not read" |
| zzef | no t > 0 gate on snap | slot-5 gate is the session window only | families/zzef.hpp:46 | none stated |
| zzef | out = decayed sum, 0 at t <= 0 | slot-7 | families/zzef.hpp:73 | spec Open: "None." |

#### zzeg

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzeg (rule) | 300 | rule Ema zzeg.c.rEma|c0 half-life, snapshot clock, input span | families/zzeg.hpp:34 | status::pinned |
| zzeg | "previous 3 days + today" | 4-day channel | families/zzeg.hpp:1 | status::pinned |
| zzeg | day high / low = snapshot fields widened by trades | today's extremes | families/zzeg.hpp:14-17 | PROBED: "300502 1204: 210.38 at the 10:45:00 cut from a trade at 10:44:59.05" |
| zzeg | dumped span = last snapshot's push | zzeg.c.span | families/zzeg.hpp:38-40 | PROBED: "300502 1204, the 10:45:00 cut" |
| zzeg_pm | 0.5 | span = (H + L) * 0.5 | families/zzeg_pm.hpp:4 (code zzeg.hpp:28) | READ: "(176480 = 0.5)"; "vtable 0x1b1f10, slots 5 0xdbe20 / 7 0xdc150 read on screen 2026-12-04" |
| zzeg_pm | w == 0 or mean == 0 -> output not written (holds previous) | slot-7 guard | families/zzeg_pm.hpp:63-64 | READ (slot 7 0xdc150); alt "probe CRUCIBLE_ZZEG_W0=mid ... the 11-30 relay's reading" |
| zzeg_pm | e <= 0 -> 0 | open gate | families/zzeg_pm.hpp:62 | READ |
| zzeg_pm | byte [0x179] | pre-open flag (taken as off) | families/zzeg_pm.hpp:2 | READ for the test; value none stated; spec Open: trade high / low vs auction |
| zzeg2_pm | 300.0 | half-life when hl is absent | families/zzeg_pm.hpp:79 | "the ctor default when hl is absent"; whole form "under grade" |
| zzeg2_pm | channel from previous days' high / low (chan.bin, prevDays), Ema starts empty | zzeg2 form | families/zzeg_pm.hpp:69-73, 84 | "This form, under grade"; "Graded so far: today's range with an empty Ema .71 ... zzeg's own carried state .70" |
| zzeg2_pm | 1e300 | "inf" half-life probe value | families/zzeg_pm.hpp:80 | probe |

#### zzfb

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzfb (state) | 711 slots, 0.0 | total-amount grid, last value before each slot's end | families/zzfb.hpp:11 | status::guessed |
| zzfb_pm | 34199.99999..41550.0 / 46799.99999..54150.0 | slot-5 tod windows 09:30-11:32:30 / 13:00-15:02:30 (own literal copy) | families/zzfb_out.hpp:84 | READ: "slots 5 / 6 / 7 read 2026-12-04" |
| zzfb_pm | 41400.0 / 34200.0 / 46800.0 / 39600.0 / 7200.0 | elapsed(): trading seconds since 09:30, frozen at 7200 over lunch | families/zzfb_out.hpp:79-81 | none stated |
| zzfb_pm | 399300 / 399905 (both SZ, market 2) | index instruments A / B | families/zzfb_out.hpp:34 | GRADED/PROBED: "PM's end-of-day bins zzfb.c3 / zzfb.c5 equal the two indices' per-bin cumulative amounts to 1e-9 on 1130"; spec Open: "instrument names behind [0x1d0] / [0x1d8] ... are not read; ... fixed by the grade" |
| zzfb_pm | 800.0 | scale: out = 800 F / (A + B) | families/zzfb_out.hpp:123, 127, 130 | READ (slot 7, "read 2026-12-04") |
| zzfb_pm | B enters term zzfb only | zzfb2 uses A alone | families/zzfb_out.hpp:27, 47 | GRADED: "zzfb2.a grades exact .99934 with A alone (with B its ratio to PM is 1.9)" |
| zzfb_pm | out[1] reads YESTERDAY's bins | loadCp of zzfb.c / c3 / c5 | families/zzfb_out.hpp:125-127 | PROBED: "on 1204, 800 * F_1203[k] / (c3 + c5)[k] equals PM's zzfb.b to 1e-6 at k = 0..3, 355, 356 for 600000" |
| zzfb_pm | index on the RECEIVE clock, v > 0 | slot-6 input | families/zzfb_out.hpp:92-93 | PROBED (c3 / c5 bins, 1130) |
| zzfb_pm | k out of range -> outputs kept; zero sum -> 0; never-pushed bin vector reads 0 | slot-7 guards | families/zzfb_out.hpp:121-130 | READ; "(PM's vectors are plain doubles)" |
| zzfb_pm | F / A / B set before the e > 0 test | pre-09:30 values kept | families/zzfb_out.hpp:87-89, 97-101 | PROBED: "PM has out[0] from the first row after 09:30, from records at e <= 0" |
| zzfb_pm | mkt == 0 treated as SZ | old events.bin compatibility | families/zzfb_out.hpp:94 | engine-side, not PM |
| zzfb_pm | byte flags [0x1e0] on / [0x1e1] off; forH session check not applied | flags | families/zzfb_out.hpp:11 | "HELD: byte flags [0x1e0] (bins on) / [0x1e1] (pre-open) taken as on / off, forH's session check on index records not applied" |
| zzfb_pm | 14400 / blen bins | bin count | families/zzzl.hpp:25 | see zzab ("Assumed (unread)") |

#### zzfq

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzfq | -10.0 / 10.0 | output clip | families/zzfq.hpp:156 | header formula "clip((V_i - F_i) / s, -10, 10)" -- none stated |
| zzfq | bucket key = exact price | no tick rounding | families/zzfq.hpp:53 | READ: "Bucket key = the EXACT price (0xded50, no tick)" |
| zzfq | kl > 0 to push | Emas not pushed in the day's first bin; touched buckets just cleared | families/zzfq.hpp:89-91 | PROBED: "PM's first scored row is exactly -F / s: its bucket sums are still 0 there" |
| zzfq | untouched bucket: no push, keeps mean | bin-change rule | families/zzfq.hpp:102 | PM_QUIRKS #3 ("PM quirk") |
| zzfq | order_type 1 or 3 do not touch | market / best-own orders excluded | families/zzfq.hpp:69-73 | PROBED + GRADED: "PM's zzfq.b at 09:37:00 is reproduced (dV1 +363.4157 against +363.41 needed), and zzfq.b / .e are exact on both days" |
| zzfq | cancel touches the cancelled order's book price | slot-4 effect | families/zzfq.hpp:82 | "Open: the price a cancel touches (here the cancelled order's book price)"; spec Open: "Slot 4 (cancel) effect, not read" |
| zzfq | divisors = day means of ZZGW qab (i < 3) / nab (i >= 3) | s0 / s1 | families/zzfq.hpp:111-120 | "(relay, 1202: exact)"; offsets [0x140] / [0x148] |
| zzfq | no open gate | outputs not zeroed at t <= 0 | families/zzfq.hpp:129 | "No open gate (PM: -F / s at 09:30:00)" |
| zzfq | table seek on the local stamp | ZZGW row time | families/zzfq.hpp:146 | open: "probe CRUCIBLE_ZZFQ_SEEK = exch or exchfloor" |
| zzfq | trade gate t > 0, px > 0 (no upper bound) | slot-3 gate | families/zzfq.hpp:62 | none stated |

#### zzgh / zzgh2 -- status::guessed (zzgh.hpp:16)

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzgh | 948 / 1422 slots | bin counts (blen 15 / 10 over 14220 s) | families/zzgh.hpp:109, 129 | "cfg.json: zzgh blen 15 (948 slots), zzgh2 blen 10 (1422 slots)" -- hard-coded template arg, not read from rc() |
| zzgh | 14220.0 (session) | grid length 09:30-11:30 + 13:00-14:57 | state.hpp:16 (used zzgh.hpp:30-31, 54) | defined outside this slice; family "guessed" |
| zzgh | 34200 <= s < 53820, 0 <= t < session | trade acceptance window (exchange sod 09:30..14:57) | families/zzgh.hpp:30 | none stated; "trades placed by their local trading-clock time (r241: best of local / exchange / snapshot-gated ...)" GRADED |
| zzgh | code cuts 0.6 / 0.2 / -0.2 / -0.6 (strict >) | slot-7 code 0..4 of y = x - offset | families/zzgh.hpp:80 | (spec ZZGH.md slot 7) none stated here |
| zzgh | edges {-0.6, -0.2, 0.2, 0.6}, searchsorted right; empty slot = 2 | day-end bin codes (edge value goes UP; slot-7 uses strict >, edge goes DOWN) | state.hpp:18-19; families/zzgh.hpp:96-100 | "the day-end codes, with empty = 2, matched PM ~97% that way" GRADED |
| zzgh | 25.0 / 5.0 | b = 25 m + 5 c + T[m] | families/zzgh.hpp:86 | "ZZGH slot 7 (docs/specs/ZZGH.md)" -- READ per spec reference |
| zzgh | m -= 1 when fmod(t, w) < (long)w / 2 | half-bin rule (integer division of the width: 7 for w = 15, 5 for w = 10) | families/zzgh.hpp:61 | none stated |
| zzgh | window bins 0 .. m-1 | mean buy / sell window | families/zzgh.hpp:68 | READ: "0x133ca0(B, end = m, start = 0), relay 2026-12-02" |
| zzgh | no-trade bin = 0, bin = trade-amount sum | sampler content | families/zzgh.hpp:50-52 | "Open: the sampler holds the last value pushed and forward-fills skipped bins ... Re-check if zzgh.b disagrees on 97" |
| zzgh | a == 0 or b == 0 or NaN -> 0, 0; m <= 0 or no trade -> 0, 0 | output guards | families/zzgh.hpp:62, 73 | none stated |
| zzgh | offset [0xf8] = yesterday's <name>.nb, constant all day; T[i] = c.<i>, 0 = no entry | slot-12 carry | families/zzgh.hpp:19-25, 37-48 | PROBED: "PM's four cuts match to the last bit"; spec Open: slot 12's per-bin rewrite of T[i] |
| zzgh | dumped nb = x of the latest output call | day-end state | families/zzgh.hpp:21-24, 79 | PROBED: "PM's cuts, 1204: at 09:30:03 the seed is untouched; at 09:30:30 ..." |
| zzgh | nb over slots 0 .. n-2 | zzgh2.nb / nb|slots drop the last slot | families/zzgh.hpp:88-92 | GRADED: "(the last slot dropped, r225b's best)" |
| zzgh | unreached bin keeps yesterday's value in the dump | codes() | families/zzgh.hpp:102-103 | PROBED: "cut dumps: PM == seed there on every stock" |

#### zzhi / zzpp

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzhi | -10.0 / 10.0 | ratio clamp; den == 0 or NaN -> 0 | families/zzhi.hpp:112-116 | none stated |
| zzhi | order size in shares | not lots | families/zzhi.hpp:96 | GRADED: "grade F samples: lots gave engine = PM / 100" |
| zzhi | median = two middles averaged as doubles | weighted median | families/zzhi.hpp:74-80 | PROBED: "688183 1204: PM's median 257.5, an int division 257" |
| zzhi | lvlId <= 0 or NaN -> all levels (-1) | level count mapping | families/zzhi.hpp:180-183 | none stated |
| zzhi | agg = whole-day mean of ZZVC cd / c / d | divisors of outputs g..l | families/zzhi.hpp:201-220 | READ: "(PM 0x1367b0)" |
| zzhi | table seek on the local second | ZZVC seek | families/zzhi.hpp:106 | "(rec+0x18; TABLES.md)"; spec Open: "That the level's second int array is the count of orders of that size" |
| zzhi | 12 outputs zeroed at t <= 0 | open gate | families/zzhi.hpp:88-90 | none stated |
| zzpp | lvlId == 0 -> cbrt(F) only, no book read | special path | families/zzhi.hpp:147-151 | READ + GRADED: "0xffa75 tests DWORD [0x110] (lvlId), je 0xfffb0"; "grade N, 603392 13:30:57" |
| zzpp | lvlId < 0 or NaN -> all levels | level count mapping (differs from zzhi: 0 is kept) | families/zzhi.hpp:188-190 | none stated |
| zzpp | a..c = cbrt(count - F); d..f = diff / F, 0 when F == 0 | outputs | families/zzhi.hpp:167-172 | READ: "0xffdb9 / 0xffddb / 0xffdf8: cbrt of the difference" |
| zzpp | F0..F5 = ZZQI ab, a, b, cd, c, d; side A = asks; per-level int = order count | bindings | families/zzhi.hpp:3-5, 145 | READ: "ZZPP read 2026-12-03 ... (ctor 0x1034ec..0x1036b5)"; spec: "zzpp2 grades to ~1%, not exact"; Open: "The ZZQI row / seek time may be off by a bin" |

#### zzhj

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzhj | 474 | zzhj.c slots dumped (first 16 real, rest 0) | families/zzhj.hpp:26 | status::pinned; "zzhj.c holds 474 slots in PM's .jz" |
| zzhj | 16 (n_hj); sample k*900 + 870 capped at 14190 | 30 s before each quarter-hour end, last at 14:56:30 | state.hpp:20, 25 (used zzhj.hpp:19-20) | GRADED: "r237 (1119): 1.0000 exact on all 16 samples (last-before on the local clock: 0.63; exchange clock first-after: 0.9998)" |
| zzhj | 41400.0 / 34200.0 / 46800.0 / 7200.0 | local sod -> trading clock (no lunch freeze: lunch times map past 7200 backwards) | families/zzhj.hpp:16 | none stated |
| zzhj | FIRST snapshot at or after the sample time, value = mid | sampling rule | families/zzhj.hpp:20-21 | GRADED (r237) |

#### zzhk

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzhk | [0x100] <- hl (> 0 -> Ema path) | ctor binding | families/zzhk.hpp:27 | "UNREAD binding: [0x100] <- hl"; header "HELD: the ctor bindings of [0x100] / [0x168] (coded as hl / lvlId) are unread" |
| zzhk | [0x168] <- lvlId (> 0 -> counts clipped) | ctor binding | families/zzhk.hpp:28 | "UNREAD binding: [0x168] <- lvlId" |
| zzhk | whole side walked, no band | 0x89dc0 walk | families/zzhk.hpp:30 | READ: "(0x89dc0, no band)"; header "confirm reads" |
| zzhk | n = round(Ema mean) (lround) | level count from the Ema | families/zzhk.hpp:62-63 | READ (header) |
| zzhk | 1.7976931348623157e308 | out[0] non-finite -> 0 | families/zzhk.hpp:72 | READ: "(0xed07a..0xed0a7)" |
| zzhk | 1e-6 / qty 0 | best ask skips levels priced exactly 1e-6 or with qty 0 | families/zzhk.hpp:75-77 | READ: "0x89970: levels priced exactly 1e-6 or with qty 0 skipped" |
| zzhk | first max wins (strict >), qmax init -1 | argmax bid level by qty | families/zzhk.hpp:79-84 | "first max wins" -- none stated |
| zzhk | d = log(pb / best_ask); non-finite -> previous finite value | model column zzhk.d | families/zzhk.hpp:86-88 | READ "(0xed152..0xed193)"; hold: "PM keeps the previous value (quirk #28)" GRADED |
| zzhk | out[1], [2], [4], [5] = NaN | outputs not decoded | families/zzhk.hpp:73-74, 89-90 | "not read (unused by the model)"; spec Open 1-2 |
| zzhk | Emas pushed inside the output call | update site | families/zzhk.hpp:59-61 | "per output call" (header) |

#### zzho

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzho | 1.0 start, -0.1 per level, floor 0.1 | walk value x | families/zzho.hpp:48-57, 72-75 | READ: "Slots 2 / 4 (read instruction by instruction)" |
| zzho | 9 (min(pre_k, 9)) | at most nine levels counted | families/zzho.hpp:75 | PROBED: "taking a tenth level ... sets both columns to 0 exact: PM stops at nine"; "PM's runtime, 1204 / 1203: cancels equal push for push; new orders under grade" |
| zzho | own side, strictly better, on the book BEFORE the record is applied | which levels are counted | families/zzho.hpp:67-69 | "new orders under grade"; cancels PROBED |
| zzho | 0.9 | cancel with price <= 0 pushes 0.9 (not walked) | families/zzho.hpp:76-79 | READ + PROBED: "pushes the constant at 0x17c3b0 = 0.9 (probe, 000975 1204: the 5 such cancels of 20,187 ...)" |
| zzho | cancel walked at the cancelled order's price | SZ cancel carries no price | families/zzho.hpp:91-94 | GRADED: "the +.06 level shift against PM on 1204" |
| zzho | session windows on rec+0x18 (local) for slots 2 / 4 / 7 | gates | families/zzho.hpp:95, 98, 103 | READ: "(0xedbc0, read)", "(0xed880, read)" |
| zzho | out outside the window = 0; non-finite -> 0; cached while clk unchanged | slot 7 | families/zzho.hpp:103-113 | READ (header "slots 2 / 4 / 7 read") |
| zzho | S_side = dec(orders) + dec(cancels); trade Ema (+0x90) not used | slot-7 sums | families/zzho.hpp:109 | READ; spec Open 1-3 (side -> map pairing "not re-read", 0xff branch, role of [0x150] = 1.0) |

#### zzie / zzxc

| family | value | what it is | file:line | status |
|---|---|---|---|---|
| zzie | Lo = ZZQI 's', Hi = ZZQI 'm' | threshold fields | families/zzie.hpp:47-48 | "Lo = 's' (asm-confirmed)"; Hi = [0x11c] = 'm' |
| zzie | lvlId <= 0 or NaN -> all levels | level mapping | families/zzie.hpp:52 | none stated |
| zzie | ptb == 1.0 -> weight = remaining qty, else 1 | weight rule | families/zzie.hpp:52, 136 | header (spec) |
| zzie | age on the LOCAL clock both ends, seconds of day | age definition | families/zzie.hpp:112, 135 | GRADED: "zzie.c exact .73 exchange - exchange, .89 local - exchange, .972 local - local" |
| zzie | 7200 / 34200 / 46800 | trading clock -> second of day (tc <= 7200 ? 34200 + tc : 46800 + (tc - 7200)) | families/zzie.hpp:112 | none stated |
| zzie | thresholds sought on the snapshot's EXCHANGE second | ZZQI seek time | families/zzie.hpp:113-118 | GRADED: "zzie*.c exact .972-.997 -> 1.000 on both days" |
| zzie | age < lo young; age > hi old; else mid (strict) | bucket edges | families/zzie.hpp:137-139 | "The bucket edges < / <= make no difference" |
| zzie | A = bids (header) vs "the loop below takes A = asks" | side mapping (header and probe comment disagree) | families/zzie.hpp:3, 61, 129-131 | none stated; probe "swap" |
| zzie | c = YOUNG bucket, a = old | output order | families/zzie.hpp:143-147 | GRADED: "1204: zzie.c pearson -.21 -> .998, zzie3.c .05 -> .999" |
| zzie | empty side-A (bids) vector: b = 0 | guard on output b only | families/zzie.hpp:142, 146 | "an empty side-A vector: a = b = 0, c computed" -- none stated (code zeroes b only) |
| zzie | t <= 0 -> 0; NaN lo / hi -> 0 | gate | families/zzie.hpp:123 | "slot 7 has no open gate in the spec; PM is nonzero on the 09:30:00 row" (probe nogate) |
| zzxc | no time gate on trades (09:25 auction counts) | slot-3 gate | families/zzie.hpp:69 | READ: "(relay, 0x128ef0)" |
| zzxc | interval from scored row to scored row | reset inside the output call | families/zzie.hpp:81-101 | GRADED: "1203 / 1204: zzxc.a / .b exact .9988 -> 1.0000" |
| zzxc | c = AMOUNT imbalance | output c | families/zzie.hpp:90-93 | GRADED: "1204 exact .47 -> .9999" |
| zzxc | d = amount difference / n^2 | output d | families/zzie.hpp:94-96 | PROBED: "PM's (Ab - As) / d is constant inside a table bar to 2.5e-8 and equals n * n on every bar" |
| zzxc | e = (Ab - As) / F1, f = c | outputs e / f | families/zzie.hpp:99-100 | "Guessed (not model columns)"; spec Open 1-2 |
| zzxc | on only when window.t_max present and table ZZXC exists | enable | families/zzie.hpp:55 | none stated; ZZXC.md: slot 8 "Assumed to be the usual clock gate (not read)" |
| zzxc | table seek on the local second | ZZXC seek | families/zzie.hpp:87 | "(rec+0x18; TABLES.md)" |


### Part B -- families zzja .. zzzl (bare file names are under research/engine/cpp/families/)


| family | value | what it is | file:line | status (quoted) |
|---|---|---|---|---|
| ZZJA | 60, +15 | minute index k = floor(t / 60) + 15 (minutes from 09:15) | zzja.hpp:49 | "solved 2026-12-04 on the 1203 capture"; header describes slot 7 |
| ZZJA | 256 | k <= 256 else output held | zzja.hpp:50 | header "k <= 256" (slot 7 description); none stated beyond |
| ZZJA | t <= 0 -> 0 | pre-open output zero | zzja.hpp:45 | header slot 7 "t <= 0 -> 0" |
| ZZJA | h == 0 / NaN -> held | skip (hold last) when profile is 0 / NaN | zzja.hpp:55 | header "output skipped (held)" |
| ZZJA | ssqrt | out = sign(x) sqrt abs(x) | zzja.hpp:60 | header "out = ssqrt(C / h * S)"; "Fit on 1203: H at median max-dev 6.6e-8" |
| ZZJA | NaN cum amount -> snapshot amount | fallback for C | zzja.hpp:36 | none stated |
| ZZJB | 0.97 | code 0 when first slot price < 0.97 x prev close, else 4 | zzjb.hpp:23, 37 | "r239 (1119): 0 mismatches on all 300 x 948 and 300 x 1422 codes" |
| ZZJB | -0.03, 4 / 0 | b = 4 if return > -0.03 else 0 | zzjb.hpp:32 | "Term output (slot 7 @ f5a60)"; "the -0.01 / 0.01 / 0.03 branches ... never fire" |
| ZZJB | 25, 5 | value = 25 idx + 5 b + code[idx] | zzjb.hpp:33 | "slot 7 @ f5a60" |
| ZZJB | 948 / 1422 | slot counts (blen 15 / 10 over the session) hard-coded as template args | zzjb.hpp:43, 48 | "cfg.json: zzjb blen 15 (948 slots), zzjb2 blen 10 (1422 slots)"; status::pinned |
| ZZJB | 41400, 34200, 46800, 7200 | local trading clock: sod < 11:30 -> sod - 09:30, else sod - 13:00 + 7200 | zzjb.hpp:15 | none stated |
| ZZJB | session = 14220 | slot step = session / N (session ends 14:57) | zzjb.hpp:17, 28 (state.hpp:16) | "09:30-11:30 + 13:00-14:57 on the trading clock" |
| ZZJX | 1e20 | bin price valid: finite, > 0, < 1e20 | zzjx.hpp:27 | none stated |
| ZZJX | 14400 | bins = ceil(14400 / blen) (4 h trading clock) | zzjx.hpp:149 | none stated |
| ZZJX | gate = 2 | no output until two bins are in the list | zzjx.hpp:43, 78 | "1203 / 1204: with it and the last-price bins all four columns are at pearson 1.00000, exact .9999" (graded) |
| ZZJX | done = true (last - 1) | only completed bins count | zzjx.hpp:45, 51 | "1204: all four columns up"; "CRUCIBLE_ZZJX_BINS=all is the probe" |
| ZZJX | lag = 0, skip0 = 0 | no extra held-back bins; first bin enters | zzjx.hpp:43 | "probes" |
| ZZJX | binv = 0 | a bin keeps its LAST value | zzjx.hpp:37, 40 | "(default) the last value pushed in the bin"; graded per line 41-42 |
| ZZJX | x = log(pre close), once | reference stored once while x == 0 | zzjx.hpp:180-184 | "(0xfb058..0xfb281, read)" |
| ZZJX | px_src = 0 | binned price and P = snapshot LAST price, not mid | zzjx.hpp:137, 166-173 | "PM's bin prices sit on the tick grid (002074 1204 ...)" (probed/graded) |
| ZZJX | cell = min(floor((v - lo)/(hi - lo) * nb) + 1, nb); hi == lo -> 1 | price-cell rule | zzjx.hpp:98 | spec "complete"; none stated at line |
| ZZJX | first min / first max (strict < / >) | tie rule nearest / farthest | zzjx.hpp:108-109 | none stated |
| ZZJX | 34200, 53820, 41400, 46800 | freeze() only for s in [09:30, 14:57) excluding (11:30, 13:00) | zzjx.hpp:186 | "the history update stands in for slot 7's faba0 on scored-window snapshots" |
| ZZJX | outputs 0 | when t <= 0 / empty / x unset | zzjx.hpp:78-87 | none stated |
| ZZSF | floor 0; opposite best | distance (ask - px)/ask for cancelled buy, (px - bid)/bid for sell, max(0, .) | zzjx.hpp:195-196 | "1204 pearson: 1.0000 / 1.0000 (from the mid .996; from the own touch .985)" (graded) |
| ZZSF | r > 0 | skip when opposite best is not > 0 | zzjx.hpp:196 | none stated |
| ZZKO | 60 | fmod(local second, 60) > fxs clears both sums | zzko.hpp:46 | header (spec ZZKO.md); "rings5: drift with exchange s" |
| ZZKO | 60.0 | fxs default when key absent | zzko.hpp:33 | none stated |
| ZZKO | -3, 3 | clip of x | zzko.hpp:55 | header "clip [-3, 3]" |
| ZZKO | DBL_MAX 1.7976931348623157e308 | non-finite x -> 0 | zzko.hpp:54 | header "non-finite -> 0" |
| ZZKO | decayed raw sum | slot 7 reads sum decayed to now, not mean | zzko.hpp:83 | header "ZZKO's slot 7 reads the raw sum decayed to now" |
| ZZOW | 1 / i, log1p(qty) or count | level weight (best = 1), all levels (-1) | zzko.hpp:61-63 | "ctor 0xfed1f..0xfed66, read" (mode binding) |
| ZZOW | zzow = log1p mode, zzow2 = count mode | dir "s" / "ns" hard-wired per term name | zzko.hpp:34 | "(ctor 0xfed1f..0xfed66, read)" |
| ZZOW | (S_bid - S_ask) | side order | zzko.hpp:71 | "lvlPlain +0x10 = asks, +0x28 = bids (read)"; "Held: the x = 0 pre-open path and the both-empty NaN branch" |
| ZZLF | 10 | rung = s * lvlId / 10 | zzlf.hpp:106, 123 | "PM's rung edges (slot 7 0xf7cc0..0xf7e31, read)" |
| ZZLF | 240 | s = sqrt(vr / 240) | zzlf.hpp:91 | "the scale is ZZSO's ... (the ctor's label is "vr"; PM's runtime)"; header "Scale under grade" |
| ZZLF | relative reach (m * ...) | reach form | zzlf.hpp:38-40, 106 | "The reach form ... is the relative one until slot 7's literals are read"; header "Scale under grade" |
| ZZLF | eps = 1e-5 | price compare slack on the rung edge | zzlf.hpp:106, 127 | none stated |
| ZZLF | lvl default 1 | lvlId absent -> 1 | zzlf.hpp:76 | none stated |
| ZZLF | sfield "vr30" | scale field = ZZDS 30-min sampler vr (sod key zzso.vr) | zzlf.hpp:38, 53 | "under grade"; "(probe)" on k30 |
| ZZLF | book mid | mid = live book best avg, not snapshot quote | zzlf.hpp:41-45, 96 | "probe, 600183 1204: PM's 0x1337e0 returns the average of the live book's best levels" |
| ZZLF | rem >= qlow | size bound inclusive | zzlf.hpp:133 | none stated (probe "gt" is the alternative) |
| ZZLF | arrival >= t - lt | age test on local trading clock | zzlf.hpp:133 | header (spec, slot 7 0xf7bc0) |
| ZZLF | 0 on zero sum / s <= 0 / t <= 0 | output zero rules | zzlf.hpp:97, 142, 145 | header |
| ZZLF | "cfg high is unset" | upper size bound not used | zzlf.hpp:6-7 | header |
| ZZMH (rule) | 10 | hl 10 s for zzmh.r rule Ema | zzmh.hpp:12 | "cfg hl=10"; status::pinned |
| ZZMH (pm) | 10.0 | hl default when zzmh.hl absent | zzxu_pm.hpp:94 | none stated |
| ZZMH (pm) | 2.0 | k (zzmh.s) default: d = k (hm - px) / hm, pushed d^2 | zzxu_pm.hpp:91, 108 | none stated (file header of zzmh.hpp: "(2 x drawdown from it)^2") |
| ZZMH (pm) | ssqrt(mean / m), 0 pre-open / no weight | slot 7 | zzxu_pm.hpp:111-114 | "slot 7: y = mean / m, sign(y) sqrt abs(y)" |
| ZZMH (pm) | session only, t > 0 | push gate | zzxu_pm.hpp:106-107 | "PM makes no push before 09:30 (cut dumps: 1 push by 09:30:03)" (probed) |
| ZZMO | lvl default 1 | lvlId absent -> 1 | zzmo.hpp:18, 27 | "cfg lvlId (default 1)" |
| ZZMO | 0 when t <= 0 or lvlId <= 0 or zero sum | output zero rules | zzmo.hpp:38, 54 | header "slot 7 0xf8490" |
| ZZMO | t_order >= t - lt | recency test (inclusive) | zzmo.hpp:49 | header |
| ZZOE | 50 / 90 / 95 / other -> q50 / q90 / q95 / q98 | lsq -> quantile column | zzoe.hpp:33 | "Table mapping confirmed (0x7fbb0)" |
| ZZOE | -5, 5 | output clip of decayed sum | zzoe.hpp:66 | header "clipped to [-5, 5]" ("slot 2 exact ad95df8") |
| ZZOE | 1e-9 | price match eps for the order's level index | zzoe.hpp:45 | "0x88230, read for the +0xf8 map"; "UNREAD: the +0x100 twin ..., whether the book already holds the order, rec+0x20's stamp" |
| ZZOE | N >= c or N < 0 | level gate | zzoe.hpp:55 | header; "UNREAD" items above |
| ZZOE | q > 0 and qty > q (strict) | size test | zzoe.hpp:54 | header |
| ZZOE | +1 / -1 | pushed value by side | zzoe.hpp:56 | header |
| ZZOP | t = 0 prior update | each Ema seeded with one update at t = 0 with ZZSQ prior | zzop.hpp:40-46 | "zzop.i / j exact on 1202"; "zzop2 uses the same file (unread: its own ptdata)" |
| ZZOP | age = exchange second of trade - order's | age definition, order time read BEFORE fill | zzop.hpp:58-64 | "1204: zzop.a .973 -> 1.0000 exact .992" (graded) |
| ZZOP | no pre-open zeroing | outputs not zeroed at t <= 0 | zzop.hpp:84 | "the spec gives no pre-open zeroing for ZZOP" |
| ZZOP | 0 when mean == 0 | d..g zero guards | zzop.hpp:91-94 | none stated |
| ZZOR | population var = ssq / n - mean^2; sd = sign(var) sqrt abs(var) | band | zzor.hpp:46-47 | "0x135ec0"; "(relay asm 2026-12-02)" |
| ZZOR | !(p > hi) = inside | NaN band -> every order INSIDE | zzor.hpp:63-64 | "x86's unordered compares" (relay asm) |
| ZZOR | t >= 0, t <= window.t_max, vol > 0, adds only | slot 2 gate | zzor.hpp:33 | "SH deletes are kept out of slot 2 (the relay's reading of the dispatcher ...; to confirm by the capture)" |
| ZZOR | nlvl -1 when lvlId absent or < 0 | all levels | zzor.hpp:28 | none stated |
| ZZOR | t >= 0 (not > 0) | output zero only when t < 0 | zzor.hpp:54 | header "Zero before the open" |
| ZZPK (rule) | 300 | hl 300 s for zzpk.p rule Ema | zzpk.hpp:12 | status::pinned |
| ZZPK (pm) | 2 (H - L) - abs(C - D), / Ema mean | slot 7 formula | zzpk_pm.hpp:89-93 | "slots 5 0xfddc0 / 7 0xfdfa0 read on screen 2026-12-04" |
| ZZPK (pm) | H == 0 / L == 0 / D == 0 sentinels, > 0 tests | first-value rules | zzpk_pm.hpp:67-76 | same (read) |
| ZZPK (pm) | zero weight divides by 0 (engine: 0 divisor unless NaN) | no guard | zzpk_pm.hpp:92 | "a zero weight divides by 0 (no guard)" |
| ZZPK (pm) | t > 0 unless byte [0x150] | pre-open gate | zzpk_pm.hpp:65 | "UNREAD bindings, probes: byte [0x150]" |
| ZZPK (pm) | D = first open (not prev close) | D seed source | zzpk_pm.hpp:68 | "UNREAD bindings ... the key zzpk.loadCp (CRUCIBLE_ZZPK_D=pc ...)" |
| ZZPK (pm) | seed mode "all" | loadCp restores H / L / D + Ema from .jz | zzpk_pm.hpp:30-34 | "Probe CRUCIBLE_ZZPK_SEED = all (default)" |
| ZZPZ | ring = 10 | 10-snapshot ring | zzpz.hpp:28 | header (spec ZZPZ.md); none stated at line |
| ZZPZ | 10 levels | book depth stored | zzpz.hpp:29, 48 | header |
| ZZPZ | prev = (c + 9) % 10; row_b = (prev - L + 10) % 10 | row arithmetic | zzpz.hpp:62 | header |
| ZZPZ | 1e-5 | price match eps | zzpz.hpp:71 | header "(1e-5 ...)" |
| ZZPZ | 2.0 | ind = r >= 2.0 | zzpz.hpp:86 | header |
| ZZPZ | n <= 1 -> r = 1, ind = 0 | short-walk rule | zzpz.hpp:80-83 | header |
| ZZPZ | r = last / first | ratio form | zzpz.hpp:85 | "1204: c exact on every row" (graded) |
| ZZPZ | DBL_MAX / NaN -> 0 | fin() | zzpz.hpp:88 | header |
| ZZPZ | max 8 entries (4 output pairs a..h) | entry cap | zzpz.hpp:33, 92 | none stated |
| ZZPZ | lag / hl | "have no cfg key: private constants zzpz.lag.<i> / zzpz.hl.<i>" | zzpz.hpp:7-8 | header (values private; not printed) |
| ZZPZ | bank1 <- BID ind, bank2 <- ASK ind | side binding | zzpz.hpp:103-104 | "(LEVELS.md)" |
| ZZQF | 5 | zzqf_nc: fixed number of c / d outputs | zzqf.hpp:34 | "ZZQF+0xf8" |
| ZZQF | 6 = nc + 1 | list kept to 6 points; > 6 -> NaN ("invalid len") | zzqf.hpp:142-149 | "DG+0x8 + 1 = 6"; "PM throws "invalid len"" |
| ZZQF | 0.75 (1 - u^2), u <= 1 | Epanechnikov kernel | zzqf.hpp:51 | "0x1070e0"; "the "m1" tricube kernel is never configured" |
| ZZQF | front time <= t - h | window eviction (inclusive) | zzqf.hpp:56-57 | "0x107184" |
| ZZQF | 1e-10 | determinant guard abs(d) < 1e-10 | zzqf.hpp:67 | "0x107571..0x1075e8" (operation order read) |
| ZZQF | win.size() > 2 | local-linear needs > 2 points | zzqf.hpp:67 | none stated |
| ZZQF | first direction by sign | second point sets direction | zzqf.hpp:91 | "0x106f60 not read: assumed by sign" |
| ZZQF | pos = 1 - 2 (ext - v)/thr etc. | retracement position | zzqf.hpp:112, 124 | "0x106920" |
| ZZQF | 0.01 / h | threshold for int-jumpval terms, h = ZZDS 'h' | zzqf.hpp:194, 216 | "PM's runtime: the ctor's value read uses key "h" on every call" (probed); PM_QUIRKS #20 |
| ZZQF | 0.005 | fallback threshold when jumpval <= 0 (before / without h) | zzqf.hpp:194 | none stated ("the fallback below stands until then") |
| ZZQF | 34199.99999, 54150 | slot 5 window: 09:30:00 .. 15:02:30, lunch INCLUDED | zzqf.hpp:208 | "PM's runtime, 1204: 181 points at t == 7200 on an SH stock" (probed); PM_QUIRKS #18 |
| ZZQF | 41400, 34200, 46800, 7200 | clock tc_of: lunch clamped to 7200 | zzqf.hpp:202 | same |
| ZZQF | 1e-10 | quote validity a, b >= 1e-10 and a >= b | zzqf.hpp:223-224 | none stated |
| ZZQF | one-sided -> present side as mid | PM quirk #28 | zzqf.hpp:223-225 | "Which value PM adds is not read; the present side fits the direction" |
| ZZQF | list head = current smoothed point | a = largest leg incl. current point | zzqf.hpp:136-141 | "1204: zzqf.q.a pearson .915 -> .997" (graded) |
| ZZQF | jj = k + 1 (head's neighbour skipped) | c_k / d_k index | zzqf.hpp:156-160 | "1204, PM's c1 within 1e-9: rows ... .81 / .80 / .82" (graded) |
| ZZQF | exchange clock | smoother clock = rec+0x20 | zzqf.hpp:173 | "exchange time (record+0x20) by default"; family status::guessed (zzqf.hpp:171) |
| ZZQJ (rule) | 30 | hl 30 s trade-clock Ema of running VWAP | zzqj.hpp:12 | status::pinned; "(all / noclose / loc = rejected variants)" |
| ZZRB | 1.0 | FIFO eviction when clk - last >= 1.0 s | zzrb.hpp:56 | "slot 3 + formula-first exact 1381000" |
| ZZRB | flag -1 -> 0, +1 / -1 | one push per order at count >= mlc | zzrb.hpp:64-66 | same |
| ZZRB | bid order > ask order -> buy | aggressor key rule | zzrb.hpp:41-42 | "Same order-number mapping as ZZWF (rec+0x30 = bid)" |
| ZZRB | -5, 5 | output clip | zzrb.hpp:75 | header |
| ZZRG | m = Ema1 mean AFTER push; (P - m)^2 / m; ssqrt | formula | zzrg.hpp:57-59, 95 | "closed 2026-12-02 (ce55a56c)" |
| ZZZS | 0 sentinels (H, L, F0), no > 0 test | running high / low replace a stored 0 | zzrg.hpp:65-69 | "closed 2026-12-02 (ce55a56c)" |
| ZZZS | F0 + H + p + L > 0 | stop rule | zzrg.hpp:70-71 | same |
| ZZZS | p <= 0 -> 0 | "rec+0x60 as recorded (the tape keeps <= 0 as NaN)" | zzrg.hpp:63 | same |
| ZZZS | loadCp keys zzzs.c / h / r | seeded Emas (always seeded when zs_on; no loadCp key read) | zzrg.hpp:31-44 | "in slot 12's save order" |
| ZZRI | 1e-6, 1e6 | level price validity p > 1e-6 && p < 1e6 | zzri.hpp:38 | none stated |
| ZZRI | floor(sum w i / sum w), i from 1 | depth | zzri.hpp:44-51 | "0x1441d0"; "closed add9243" |
| ZZRI | zzri = "s" (log1p), zzri2 = "ns" (count) | default dir per term | zzri.hpp:25 | header "(cfg <name>.ns overrides)" |
| ZZRI | ref = OTHER side's best; ask > bid | reference / validity | zzri.hpp:72-74 | "read 0x111cf8 / 0x111d74"; "0x111b0f"; "rings5 samples" |
| ZZRI | out e = 0.0 | fifth output constant 0 | zzri.hpp:79 | header |
| ZZRO | f0 = qty, f1 = price | level field order | zzro.hpp:3, 28-32 | "Guessed: the level field order ... spec open 1" |
| ZZRO | one side empty -> NaN D, outputs held | PM quirk #28 | zzro.hpp:37, 66-68 | variants.hpp: "graded 2026-12-09" |
| ZZRO | prev_d != 0 | first log-change needs a previous D | zzro.hpp:49 | none stated |
| ZZRO | population var, ssqrt | f output | zzro.hpp:78-79 | "running stats S@0x1b8" |
| ZZRO | nlvl -1 when lvlId absent / < 0 | all levels | zzro.hpp:93 | header "negative = all levels" |
| ZZSA | P = LAST price Ema; H / L = day high / low bins | formula | zzsa_pm.hpp:67-72, 95-96 | "per the 1203 capture back-solve"; "This overrides the spec's "P = mid" and "q = [0x198] constant" readings"; "Unread: the exact bin rule ..., the r <= 0 / NaN branch (here 0, as zzab), loadCp seeding" |
| ZZSA | r <= 0 -> 0 | zero branch | zzsa_pm.hpp:89 | "Unread: ... the r <= 0 / NaN branch (here 0, as zzab)" |
| ZZSA | k = floor(t / blen) | bin index (current bin) | zzsa_pm.hpp:94 | "Unread: the exact bin rule (zzzl_bins as zzab)" |
| ZZSO / ac_grid | 300.0 | default bin width when table has < 2 labels | zzso.hpp:32 | none stated |
| ZZSO / ac_grid | 34260 (60 s) / 34500 (300 s) start; 54000 end inclusive | grid from 09:31 / 09:35 to 15:00:00 | zzso.hpp:33-34 | "ZZSO.md GRID TIME / GRID LOOP / ROW PLACEMENT, read" |
| ZZSO / ac_grid | tod > grid[cur + 1]; value = row of grid[cur + 1] | cursor rule | zzso.hpp:46, 56 | "PM's runtime, 1204: the size test agrees on .9995 / .99997 ... with that row, .988 with grid[cur]" (probed); PM_QUIRKS #17 |
| ZZSO / ac_grid | 34200 - 1e-5, 41550, 46800 - 1e-5, 54150 | slot's own gate literals (comment) | zzso.hpp:53-54 | "literals ... in the slot's own gate" |
| ZZSO | 240 | vr = sqrt(v / 240) | zzso.hpp:104 | "ctor: divsd 240.0, sqrtsd" |
| ZZSO | 10 | delta = N vr / 10 | zzso.hpp:105 | header "slot 2 exact" |
| ZZSO | 1e-6 | book_mid: px != 1e-6 | zzso.hpp:89-90 | "0x1337e0 (read): ... px != 1e-6 never excludes a level" |
| ZZSO | a < b or b <= 0 -> NaN; one side -> that side | book_mid rules | zzso.hpp:91-93 | "mid read (0x1337e0)" |
| ZZSO | 50 / 90 / 95 / other -> q50 / q90 / q95 / q98 | lsq map | zzso.hpp:81 | "Table mapping read (0x7fbb0)" |
| ZZSO | -5, 5 | output clip | zzso.hpp:138 | "PM's column sits at +-5 on 9 % of rows" (graded) |
| ZZSO | vol > q strict; price >= lo / <= up | tests | zzso.hpp:118-125 | "slot 2 exact" |
| ZZTS | reset after every output | BUY / SELL / TOT zeroed at each output | zzts.hpp:53, 63 | "slot 3 exact cedd207"; "PM's column has no memory, acf lag 1 = .22"; PM_QUIRKS #9 |
| ZZTS | q == 0 / NaN -> 0 | zero rule | zzts.hpp:62 | header |
| ZZTS | "q" read twice, F1 = F2 | single seek | zzts.hpp:61 | "(0x117768..0x1177dd)" |
| ZZTX | (no code) | - | zztx.hpp:1, 10 | "fits no clock x half-life x input yet; no code"; status::open |
| ZZUC | -10, 10 | clip of (M - F) / D | zzuc.hpp:113 | spec "complete" |
| ZZUC | cbrt | a..c = cbrt(R1 mean) | zzuc.hpp:148 | spec "complete" |
| ZZUC | M = 0 when no order rested | empty AOS -> 0 | zzuc.hpp:100 | none stated |
| ZZUC | table seek on local second | F at rec+0x18 | zzuc.hpp:88-89 | "The exchange second is refuted (zzuc exact .997 -> .39)" |
| ZZUC | D = whole-day mean of yesterday's cd / c / d | D source | zzuc.hpp:90-95 | "ctor 0x11f21b / 0x11f26f / 0x11f2c3 -> 0x1367b0" |
| ZZHX | k >= 2; 1e20 | new bin gate: mid finite, 0 < mid < 1e20, k >= 2 | zzuc.hpp:125 | "ZZHX caller of 0x133790, 0xee647..0xee768" |
| ZZHX | 1e-7; 100 | D < 1e-7 -> RSI 100; RSI = 100 - 100 / (1 + U / D) | zzuc.hpp:133 | spec "complete for d" |
| ZZHX | d = last PRICE bins k-1 minus k-2 | difference source | zzuc.hpp:126-128 | "1204 cuts ...: uEma / dEma sums bit-exact on 300 / 300 stocks; the mid's difference matched 0..7%" (graded) |
| ZZHX | loadCp keys zzhx.uEma / dEma / rEma | seeded Emas (always when hx) | zzuc.hpp:61-74 | none stated |
| ZZUI (old grid) | 10 slots x 10 s ending 14:57:00 (53820) | price grid | zzui.hpp:8; zzxo.hpp:16 | "(guess; the lead is a ~45 s price average)"; status::guessed |
| ZZUP (rule) | 300, 600 | fast / slow hl of snapshot price Emas | zzup.hpp:12-13 | "column zzup exact"; status::pinned |
| ZZVM (rule) | 300 | hl of trade-clock VWAP Ema | zzvm.hpp:12 | status::pinned |
| ZZVX (rule) | 30 (x6) | hl of the six rule Emas | zzvx.hpp:13-18 | status::pinned; col_a "stand-in, wrong scale" |
| ZZVX (pm) | 30.0 | hl default when zzvx.hl absent | zzvx_pm.hpp:25 | "else 30 s (the span that matches PM's day-end file)" (graded) |
| ZZVX (pm) | H == 0 / L == 0 sentinels; r > 0; h > 0 && l > 0 | chain gates | zzvx_pm.hpp:53-59 | "slots 5 0x121700 / 7 0x121cc0" |
| ZZVX (pm) | outputs swapped vs spec | zzvx = mean(rEmaD), zzvx.a = mean(rEmaO) | zzvx_pm.hpp:72-76 | "the two outputs trade places against the spec's order" (PM's value exactly 1 on most rows) |
| ZZVX (pm) | H / L carried across days | seed zzvx.high / low when carry_day | zzvx_pm.hpp:40-43 | header |
| ZZWA | 5 leading zeros | lag ring value list starts with FIVE zeros | zzwa.hpp:29 | "read from PM's runtime on every call (1204, 55830 calls, 12 rings)" (probed) |
| ZZWA | t_k + W <= t | eviction rule | zzwa.hpp:31 | "R_W = 0x142780" |
| ZZWA | W = 10, 10, 10, 300, 60, 60 | ring windows f / g / h / i / j / k | zzwa.hpp:42 | "Rings: f / g / h W = 10, i W = 300, j / k W = 60" (runtime); header "Open: its call cadence (rings5 / 6 disagree)" |
| ZZWA | 0.75, 1.75 | d = clip01((x - 0.75) / 1.75) | zzwa.hpp:111 | none stated (spec "ctor bindings 91cf21b") |
| ZZWA | 0.7, 1.8 | e = clip01((y - 0.7) / 1.8) | zzwa.hpp:112 | none stated |
| ZZWA | -25, 25 | clip of w / r300 - 1 | zzwa.hpp:121 | none stated |
| ZZWA | 1e-6, 1e6 | level price validity | zzwa.hpp:97, 100 | none stated |
| ZZWA | 1e-10 | quote validity for P | zzwa.hpp:71 | none stated |
| ZZWA | P fallback chain: mid, one side, last, rec+0x58 (pre close) | zzwa.hpp:72-76 | header "Slot 5: P (mid, one side, last, rec+0x58)" |
| ZZWA | x / 0 = 0 | dv() | zzwa.hpp:60 | header "every x / 0 = 0" |
| ZZWA | larger-amount pair (ta > sa) | Q selection | zzwa.hpp:102-103 | header |
| ZZWA | table seek on local second | rec+0x18 | zzwa.hpp:104 | "TABLES.md"; header "Open: the tables' label -> time conversion" |
| ZZWF | 50 / 90 / 95 / other -> q50 / q90 / q95 / q98 | lq -> column | zzwf.hpp:38 | none stated |
| ZZWF | groups "ab" (buy) / "as" (sell) | threshold column groups | zzwf.hpp:43-44 | "the best pair by grade" (GRADED) |
| ZZWF | 5.0 | entries idle 5 s erased, after the update | zzwf.hpp:75 | "(0x1235c8)"; "PM's runtime trace (1204 ...: every one of PM's 3262 pushes reproduced" |
| ZZWF | second trade on | size test skipped on first trade | zzwf.hpp:69 | PM_QUIRKS #19; runtime trace |
| ZZWF | int32 truncated add | cum is an int in PM | zzwf.hpp:20, 67 | "an int in PM (truncated add)" |
| ZZWF | -5, 5 | output clip | zzwf.hpp:85 | header |
| ZZWF | row 0 | ZZCR one row per stock | zzwf.hpp:50 | header |
| ZZWF | NaN threshold -> 0 | missing threshold | zzwf.hpp:51-52 | none stated |
| ZZWF | mlc | "mlc is read and unused" (dead key) | zzwf.hpp:3 | PM_QUIRKS #16 |
| ZZWJ | 10 levels; levels 0..4 summed | book depth / step range | zzwj.hpp:39, 61, 66 | "every branch read" |
| ZZWJ | N = max(lb) + 1 | ring rows | zzwj.hpp:38 | header |
| ZZWJ | 60 | per-output ring cap, pushed BEFORE the max | zzwj.hpp:113-114 | "(0x129843 < 0x129900)" |
| ZZWJ | M = max(0, ring) | denominator | zzwj.hpp:115-116 | header |
| ZZWJ | DBL_MAX / NaN -> 0 | output guard | zzwj.hpp:118 | header |
| ZZWJ | zero fill past level count | z() | zzwj.hpp:43 | "the copy zero-fills past the level count" |
| ZZWJ | max 8 lookbacks | cap on lb entries | zzwj.hpp:28 | "lookbacks rodata 0x17e720" (values private keys zzwj.lb.<i>) |
| ZZWJ | outputs 0 outside tod windows, no ring push | slot 7 gate | zzwj.hpp:98 | "(read)" |
| ZZXO (old grid) | 30 slots x 10 s ending 53820 (14:57:00) local | price grid | zzxo.hpp:16, 23 | "(guess)" in header; struct status::pinned |
| ZZXO | n = 30 | window length | zzxo.hpp:31 | "hard-coded in the ctor"; spec "complete" |
| ZZXO | w = 10.0 | blen default | zzxo.hpp:30, 36 | "10 if absent" |
| ZZXO | 1440 / ceil(14400 / w) | bin count | zzxo.hpp:32, 37 | none stated |
| ZZXO | bins zero-initialised; forward fill | bin init | zzxo.hpp:32, 54 | header |
| ZZXO | -(sum i x_i) / (sum x_i), s0 == 0 -> -0.0 | formula | zzxo.hpp:77 | spec "complete" |
| ZZXO | -(n/2) sentinel flag [0x108] | "never set in PM's code" | zzxo.hpp:29 | header |
| ZZXT | n0 = 1, sum0 = ab, ssq0 = ab^2 | prior pseudo-observation | zzxt.hpp:63-67 | "002074 1204, PM's first call: ... to the last bit" (probed) |
| ZZXT | Ema push at t = 0 of ab / cd | Ema prior | zzxt.hpp:72-78 | "probe, 000001 1204: PM's weight and weighted sums reproduced to 1e-8 over the first 40 calls" |
| ZZXT | mean = mean (1 - a) + x a, a = 1 / n | running-mean form | zzxt.hpp:92-93 | "probe, 000001 1204: bit-equal on 167,102 of 167,102 updates" |
| ZZXT | rem > m + s (strict) | count test | zzxt.hpp:113, 123 | header |
| ZZXT | lvlId == 0 -> (mean - m) / cd | mode-0 output | zzxt.hpp:139 | "the best match so far, not exact" |
| ZZXT | t >= 0 | output zero only for t < 0 | zzxt.hpp:106 | header says "t <= 0 -> 0" (code uses t >= 0); none stated |
| ZZXT | six term names zzxt, zzxt2..6 | fixed list | zzxt.hpp:34 | header |
| ZZXU (old) | band_mult = 3.0; mults 1, 1.5, 2, 2.5, 3; 300 (x3) | candidate search | zzxu.hpp:15-17, 24-26 | "SUBJECT TO CHANGE"; status::pinned; col_a / col_b "stand-in, wrong scale" |
| ZZXU (pm) | 300.0 | hl default | zzxu_pm.hpp:20 | "Config: zzxu.hl (default 300)"; spec "complete" |
| ZZXU (pm) | 3.0 | tm default (band multiplier) | zzxu_pm.hpp:17, 21 | "zzxu.tm (default 3)" |
| ZZXU (pm) | 60.0 | band update at most once per 60 s trading clock | zzxu_pm.hpp:58 | spec "complete" |
| ZZXU (pm) | band ratchet / off-side rewrite | dir rule | zzxu_pm.hpp:61-71 | "09:35 cut, 300 stocks: PM's upper is reset on .96 of the dir +1 stocks, its lower on every dir -1 stock" (probed) |
| ZZXU (pm) | t >= 0 push gate, session windows | gate | zzxu_pm.hpp:49 | "PM makes ~4 pushes between 11:29:57 and 13:00:03" (probed) |
| ZZXU (pm) | hh == 0 / ll == 0 sentinels | first-value rule | zzxu_pm.hpp:54-55 | none stated |
| ZZXU (pm) | "[0x128] is not carried" | gate_t restarts at 0 each day | zzxu_pm.hpp:23 | header of seed() |
| ZZYG | ring = 50 | 50-row ring | zzyg.hpp:28 | "instruction-level 44d0e42 + ec31608" |
| ZZYG | 1e-5 | price match eps | zzyg.hpp:72 | "K 176b00" |
| ZZYG | k = 0..L (current snapshot included) | walk range | zzyg.hpp:68 | "1204 zzyg2.0.b exact .000 -> 1.000" (graded) |
| ZZYG | n > 2; m = n / 3 | thirds | zzyg.hpp:83-84 | header |
| ZZYG | v[2m - 1] + S3 > S2 | up's second sum starts one element early | zzyg.hpp:92 | "0x131ccf / 0x131ebf: begin + 2m - 1, both sides" |
| ZZYG | c advances last | after walks and pushes | zzyg.hpp:117 | "0x1321a0" |
| ZZYG | max 8 entries per term; terms zzyg, zzyg2 | caps | zzyg.hpp:41-42 | none stated |
| ZZYG | DBL_MAX / NaN -> 0, still pushed | fin() | zzyg.hpp:95, 112-113 | header |
| ZZQO | reset at every output; day counts never reset | accumulators | zzyg.hpp:32-36, 153 | "GUESSED from the store survey (which entries, which reset) -- grade to confirm"; later comment "1204 grade: a / c / d pearson 1.0000, e .9999, b / f .996" |
| ZZQO | rested remainder only (hob::aff) | what an order adds | zzyg.hpp:121-123 | "Every other form graded lower" (GRADED) |
| ZZQO | always on (qo = true) | no config key | zzyg.hpp:61 | "ZZQO needs only the order stream" |
| ZZQO | no table -> raw net qty | d fallback | zzyg.hpp:150 | none stated |
| ZZYJ | 7200, 5400 | wall(): trading clock -> wall clock (adds lunch 5400 after 7200) | zzyj.hpp:86 | "ZZAG grade J samples (same field o+0x10)" |
| ZZYJ | below rem < lo, inside lo <= rem <= hi, above rem > hi | buckets | zzyj.hpp:114-116 | header |
| ZZYJ | hl default 0.0 -> ZZUG band | absent hl | zzyj.hpp:64 | none stated |
| ZZYJ | hl > 0, no weight yet -> ZZUG band | fallback | zzyj.hpp:98 | "(no weight yet: ZZUG, unverified)" |
| ZZYJ | imbalance bid - ask | sign | zzyj.hpp:120-124 | "grade F samples (2026-12-03): PM = -engine ..." (graded) |
| ZZYJ | nlvl: < 0 / absent -> all | level rule | zzyj.hpp:64 | "ZZYJ: < 0 = all levels" |
| ZZYJ | 41400, 46799.99999 | lunch probe bounds (off by default) | zzyj.hpp:37 | probe "lunch" |
| ZZLK | rem > ZZUG m (strict); lvlId <= 0 -> all levels | count rule | zzyj.hpp:70, 138 | "ZZLK: 0 = all levels"; "docs/specs/ZZLK.md" |
| ZZLK / ZZYJ | row 0 of ZZUGSS | table row | zzyj.hpp:82 | none stated |
| ZZZL | 14400 | bins = ceil(14400 / w) (zzzl_bins, shared with ZZAB / ZZSA / ZZUC / ZZHX) | zzzl.hpp:25 | "0x133d50: k = floor(t / w), the last value per bin, skipped bins forward-filled" |
| ZZZL | 60, +15 | minute m = floor(t / 60) + 15 | zzzl.hpp:118 | spec "complete" |
| ZZZL | 3 | lags 1..3 days | zzzl.hpp:47-48, 69 | header |
| ZZZL | 1e-10 | quote validity | zzzl.hpp:85 | none stated |
| ZZZL | px fallback: last, mid, one side, pre close | P source | zzzl.hpp:86-90 | none stated |
| ZZZL | f = 0 if any input 0 or log NaN | zero rule | zzzl.hpp:105-107 | header |
| ZZZL | forH gate | index records must be in session when cfg forH set | zzzl.hpp:43, 101 | "(0x1336f0)"; "1204: zzzl2 (no forH) has values on the first scored row of all 300 stocks" |
| ZZZL | t >= 0 | on_snap / output gate (not > 0) | zzzl.hpp:83, 122 | none stated |
| ZZZL | terms zzzl, zzzl2 | fixed names | zzzl.hpp:53 | none stated |


### Part C -- rules / state / book / runner / ring_export / daytab (paths relative to research/engine/cpp/)


#### 1a. Ema core (state.hpp) -- all families

| family-or-area | value | what it is | file:line | status |
|---|---|---|---|---|
| Ema (all) | 0.6931472 | decay constant, decimal literal instead of ln 2 (`pm_ln2`) | state.hpp:28-29 | READ: "8 bytes at 0x17afa0 = 0x3FE62E43096A0C0D"; PM_QUIRKS #4 |
| Ema (all) | 20.0 | gap over 20 half-lives drops the state (decay factor 0) | state.hpp:40 | READ: "PM's shared update 0x1329d0 ... a gap over 20 half-lives drops the state"; PM_QUIRKS #11 |
| Ema (all) | max(t_last, now) | time never runs back; no decay while now <= t_last | state.hpp:36-37 | READ: "PM's shared update 0x1329d0" |
| Ema (all) | 1e-10 | abs(sum) below it snaps to 0 | state.hpp:43 | (spec) ZZBT.md "K 1790b8"; PM_QUIRKS #11 |
| Ema (all) | (dt / hl) * c order | operation order: divide first, then times constant ("differs by 1 ulp" otherwise) | state.hpp:38-39 | "operation order as PM's" (no address) |
| Ema (all) | first push d = 1.0 (w = 1, s = x) | first update has no decay | state.hpp:40 | none stated |
| Ema carry (rule Emas) | 14220.0 | loadCp: t = saved t - 14220, sum / wgt verbatim | runner.hpp:1106-1113 | (spec) INPUTS.md: ".rodata 0x17bd98, read at 0x133bd2"; "at load ... t = t_saved - 14220.0 exactly ... 300 / 300 stocks" (PROBED); PM_QUIRKS #12 |
| Ema seed tags (variants only) | c<N> / w<N> / wt<N>: exp(-N * ln2/half); wt sets t = 0 | tagged seed variants of rule Emas ("for the tagged seed variants only") | state.hpp:181-193 | none stated (engine-side variants, not PM's loadCp) |
| session length | 14220.0 | `session`: 09:30-11:30 + 13:00-14:57 on the trading clock | state.hpp:16 | (spec) INPUTS.md "14220 is PM's trading-day length ... .rodata 0x17bd98" |
| last_before grid | step = session / n; slot = last value strictly before (i+1)*step | generic slot grid helper | state.hpp:49-61 | none stated |

#### 1b. Family constants declared in state.hpp

| family-or-area | value | what it is | file:line | status |
|---|---|---|---|---|
| zzjb | 0.0304 | `jb_drop`: 0 when slot price this far below previous close | state.hpp:17 | none stated |
| zzgh | -0.6, -0.2, 0.2, 0.6 | `gh_edges` code cuts | state.hpp:18 | none stated |
| zzgh | 2 | `gh_empty` code for an empty bin | state.hpp:19 | none stated |
| zzgh | 948 | `n_gh` number of bins (14220 / 15) | state.hpp:21 | none stated |
| zzhj | 16 | `n_hj` samples per day | state.hpp:20 | none stated |
| zzhj | k*900 + 870, capped 14190 | sample k = 30 s before each quarter-hour end, last at 14:56:30 | state.hpp:24-25 | none stated (comment only describes) |
| tape | lv row = 40 doubles (10 ask px, 10 bid px, 10 ask qty, 10 bid qty) + [40] cum qty (rec+0x28) + [41] cum amount (rec+0x30) | snapshot depth layout, ten levels | state.hpp:149-161 | offsets "rec+0x28" / "rec+0x30" quoted, no status word |
| tape | order_type 1 market / 2 limit / 3 best-own (SZ); 0 on SH | order type codes | state.hpp:143 | none stated |
| zzwa | sod key zzwa.fs -> FS [0x140] | freeshare member | state.hpp:157 | offset quoted, no status word |
| zzop | sod keys zzop.h / i / j -> priors ab / a / b | ZZOP priors | state.hpp:138, runner.hpp:1122-1124 | none stated |
| zzeg | member [0x138] = last pushed span | zzeg.c.span state key | state.hpp:147 | offset quoted, no status word |

#### 1c. rules.hpp (rule-table Emas: zzba / zzbd / zzeb / zzup / zzqj / zzvm / zzvx / zzxu / zzmh / zzgh / zzeg rule path)

| family-or-area | value | what it is | file:line | status |
|---|---|---|---|---|
| clock (all) | 34200 / 41400 / 46800 / 7200 | trading clock tc(s): s-34200 until 11:30, clamped 7200 over lunch, then s-46800+7200 | rules.hpp:23 | none stated ("dcp_build.tc" in ring_export.cpp:143) |
| clock mod "wall" | t > 7200 -> t + 5400 | clock without lunch removal | rules.hpp:27 | none stated (rule-table modifier) |
| clock mod "o930" | s >= 34200 | event updates only from exchange 09:30 | rules.hpp:29 | none stated |
| clock default | t > 0 else no update | "PM pushes no Ema before 09:30" | rules.hpp:30 | PROBED: "(cut dumps: snapshot Emas 1 push by 09:30:03, no call-auction trades)"; PM_QUIRKS #13 |
| snapshot gate (rule Emas) | [34199.99999, 41550] or [46799.99999, 54150] on local sod | snapshot pushes only inside session windows 09:30-11:32:30 / 13:00-15:02:30 | rules.hpp:171-173 | PROBED: "PM makes ~2 pushes after 11:29:57 and 1 by 13:00:03 on zzbd / zzeb / zzup / zzba, none over lunch (lunch cut dumps)"; (spec) ZZFB.md K 17a998 / 17a9a0 / 17a9a8 / 17a9b0 |
| "both" clock (zzba) | trades count only after first in-session snapshot (`sess_snap`) | gate on clock code 2 | rules.hpp:253-257 | PROBED/GRADED: "1204 cuts 09:30:03 / 09:31: zzba wgt ours - PM = 0..11+ whole pushes before, 0 on 299 / 300 and 300 / 300 after; the same gate on zzbd.pEmaT / zzqj.r / zzvm.c.re wgt: 1.000 -> .11" |
| zzmh (hm) | s >= 34200, no end | day high from snapshots, SH closing snapshot counts | rules.hpp:165 | "(R193)" |
| lm (hl_sp) | 34200 <= s < 53820 | snapshot low only inside session | rules.hpp:166 | none stated |
| zzmh.r | 2.0 | default s when zzmh.s absent: (s x drawdown)^2 | rules.hpp:96-97 | "s = cfg zzmh.s (2 when the private file lacks it)" -- no status word |
| snapshot fields | price / bid / ask / hi / lo > 0 else NaN; op, pc kept only when > 0 | validity of snapshot scalars | rules.hpp:153-164 | none stated |
| mid (rule path) | (b1 + a1)/2 when both > 0, else snap price | rule-path mid fallback | rules.hpp:156 | none stated |
| zzgh.nb variants | 34200 <= s < 53820 | order / trade imbalance accumulation window (exchange) | rules.hpp:185, 225, 245 | none stated ("variants") |
| zzgh.nb / session trades | s >= 34200 | st.vol / st.amt accumulate from exchange 09:30, no end | rules.hpp:242-244 | none stated |
| zzqj.v / tpv variants | 34200 <= s < 54000 | "the day without the close auction" variant | rules.hpp:234 | none stated ("variants") |
| zzqj.v / tpv variants | 0 <= t < 14220 | local-clock session variant | rules.hpp:238 | none stated ("variants") |
| c_high / c_low (hl_cont) | 34200 <= s < 53820 | session-trade range | rules.hpp:218 | none stated |
| hl0 / price0 | NaN -> 0.0 | value kinds that push 0 instead of skipping | rules.hpp:82, 91 | none stated |
| price_pc | NaN -> previous close | fallback value kind | rules.hpp:92 | none stated |
| pymax / pymin | first argument stays unless second strictly better | tie rule of range max / min | rules.hpp:15-17 | "Python max(a, b)" (port note, no PM status) |
| clock codes | 0 snap / 1 trade / 2 both / 3 bothn / 4 all / 5 bothc / 6 tradec | which events push each rule Ema | state.hpp:71, rules.hpp:176-260 | none stated |

#### 1d. book (hob / hob_flat)

| family-or-area | value | what it is | file:line | status |
|---|---|---|---|---|
| book | no price cage; cross at order time | rule of the book | hob.hpp:1-8 | READ: "misc::ob: order entry 0x887a0, trade entry 0x871d0, cancel 0x88020, reduce 0x87310"; PM_QUIRKS #14 |
| book | exchange tod >= 34200 (09:30:00) | `cross_now` gate: before 09:30 an order only rests; "No lunch / 14:57 gate" | hob.hpp:210-211; runner.hpp:376 | READ: "slot 3 0x898e0 sets it per record, 0x887a0 tests it before the cross" |
| book | 1e6 | market BUY rides the limit path at 1e6 | hob.hpp:272-275; hob_flat.hpp:197, 691 | READ: "buy 1e6 (0x176488)" |
| book | 1e-6 (stored as 1 tick = 1e-4) | market SELL price; "kept here as one tick, the smallest price the tick grid holds" | hob.hpp:272-275; hob_flat.hpp:691 | READ: "sell 1e-6 (0x176490; kept here as one tick ...)" -- engine stores 1e-4, not 1e-6 |
| book | best-own = own side's best, else market price | SZ 'U' order pricing | hob.hpp:273-276; hob_flat.hpp:692 | READ context (same comment); PM_QUIRKS #24 |
| book | 1e4 | price tick scale (1e-4 yuan), llround | hob.hpp:69-70; hob_flat.hpp:219-220 | none stated (engine representation) |
| book | 1e-9 | "remaining qty is zero" epsilon (o.rem <= 1e-9, h2 <= 1e-9) | hob.hpp:279, 302-305, 323, 344, 371, 386; hob_flat.hpp:696, 713-716, 735, 756, 782, 797 | none stated |
| book | h2[no] drain first | trade / cancel first drains pre-matched qty; unknown number with no h2 dropped | hob.hpp:316-345, 346-387 | READ: header "trade entry 0x871d0", "A cancel (slot 4 0x88020) is a trade without a counterparty" |
| book | level removed when order count reaches 0 | level erase rule | hob.hpp:165-167 | header rule (READ context) |
| book purge | mode 1 (default): a TRADE record that empties a level erases all BETTER levels of that side | purge_better | hob.hpp:90-104, 161-167; hob_flat.hpp:493-557 | PROBED/GRADED: "002384 1204 09:38:39 ... With it the order-time crosses of the day equal PM's for all 306,008 aggressors (33 differed)"; PM quirk #22 |
| book ahead | mode 1 (default): TRADE record on order X drops every order queued ahead of X in its level | drop_ahead | hob.hpp:107-141, 339; hob_flat.hpp:503-529, 751 | PROBED/GRADED: "000988 1203 09:45:32.5 ... equals PM take for take on both days and zzuc.c / d / f, zzqo.c reach 1.000 (PM_QUIRKS-style behaviour: reproduced, not corrected)"; PM_QUIRKS #24 |
| book | stale * 2 > queue size | lazy queue compaction threshold (affects re-used order numbers reviving) | hob.hpp:168; hob_flat.hpp:558 | none stated (engine mechanism; hob_flat.hpp:6-9 explains it must match hob.hpp) |
| book / ZZHO | 10 | pre_k / pre_ko / pre_kw level counts "capped at 10" | hob.hpp:212-215, 244, 253; hob_flat.hpp:661, 672 | "ZZHO's count ... capped at 10" -- no status word |
| book / ZZHO | strictly better, own side; taken BEFORE the record is applied | pre_k definition, for a new order and a cancel alike | hob.hpp:212-215, 260, 363 | "(PM's slots run before the book's)" -- no status word |
| book / ZZSO | yuan(px) != 1e-6 | pre_bid / pre_ask skip levels at "the market-order prices" (note: sell market rests at 1 tick = 1e-4, buy market at 1e6; the test compares with 1e-6 only) | hob.hpp:217-227; hob_flat.hpp:628-634 | "as ZZSO's mid does" -- no status word |
| book | 1e-9 | pre_lvl price match tolerance | hob.hpp:232; hob_flat.hpp:643, 649 | none stated |
| book / AOS | (int32) truncation of resting size | misc::hob::AOS pushes sizes truncated to int; [1] sells, [2] buys, [0] both; matches push nothing | hob.hpp:51-61; hob_flat.hpp:207-211 | GRADED: "1204: zzuc.c / d / f pearson 1.0000, exact .993" |
| book / AOS | [34200, 41400] or [46800, 53820] on LOCAL sod (both ends inclusive) | AOS session window | runner.hpp:1169 | READ: "AOS 0x7e210 gate" |
| book / ZZAA | cancel qty = min(qty, rem) (rem when qty <= 0); age = s - arrival s | slot-4 cancel statistics | hob.hpp:49-50, 354-366 | "ZZAA slot 4 (docs/specs/ZZAA.md)" -- no status word |
| book | cancel does not purge | cancel record never triggers purge_better | hob.hpp:94 | "A cancel record does not purge." (with the purge PROBED note) |
| book session helper | [34200, 41400) or [46800, 53820) on exchange s | `hob_cont` continuous-session test | hob.hpp:481-482 | "tickaudit base/Session.h" (not PM) |
| hob_flat | g_step 100, 0.5x..2x grid, max_dense 2^20, px > 4000000000 excluded, grow_at 48 | storage grid sizing | hob_flat.hpp:192-197, 362-395 | "never changes results" (engine-only) |
| runner prefault | pc * 0.69 .. pc * 1.31 | book band sizing "the widest daily band is 30 %" | runner.hpp:1047 | engine-only ("no effect on any output") |

#### 1e. runner / clock / rows

| family-or-area | value | what it is | file:line | status |
|---|---|---|---|---|
| rows | 34200.0 .. 53820.0 (exchange s, lo inclusive, hi exclusive) | scored-row window 09:30:00 .. 14:57:00 | runner.hpp:739, 1209 | "PM's alpha window ends 14:56:59" -- no status word |
| rows | 41400 < s < 46800 | lunch break: no scored row, except the first snapshot stamped >= 11:30:00 | runner.hpp:1201-1210 | PROBED: "1202 capture: all 250 PM-only rows were at 11:30:00"; "(clock clamped to 7200; 601319 1204, PM's runtime)" |
| rows | amount, bid1 qty, ask1 qty all equal previous snapshot -> not scored; first snapshot compared with zeros; NaN counts as 0 | scored-row dedup rule | runner.hpp:1211-1223 | PROBED: "PM's runtime, 1204 / 1203, two stocks: this separates the scored from the unscored snapshots exactly"; PM_QUIRKS #21 |
| rows (probe) | 3.0 | 3-second bin of CRUCIBLE_ROW_GRID | runner.hpp:1255-1260 | "probe"; "PM's slot 7 runs on a 3-second grid and skips ~1-2 % of the snapshots" |
| rows | sod columns: 0 while tm <= 0, NaN for a missing stock | start-of-day constants as columns | runner.hpp:153-154, 703 | "0 before the open (slot 8)" -- no status word |
| event counts | t >= 0 | cnt[kind] counts events from 09:30 local clock | runner.hpp:1151 | none stated |
| end of day (probe, default off) | end_sh / end_sz default 1e300 | L3 records after a local second are not handled | runner.hpp:1001-1003, 1145-1148 | "probe"; "(PM's probes: no SH record after about 14:57:00 local, no SZ record after about 15:00:00; docs/specs/BOOK.md)"; PM_QUIRKS #26 -- default = NOT applied |
| end of day | sid 600000..699999 = Shanghai | market from the code for end_cut | runner.hpp:1131 | none stated |
| day state | no start-of-day reset: seed's zzvm.c.v / tpv, zzqj.v / tpv, zzmh.hm carry in when > 0 | carried day totals | runner.hpp:1077-1084 | "PM has no start-of-day reset ... (docs/specs/INPUTS.md)"; PM_QUIRKS #5 |
| zzeg channel | starts from seed zzeg.c.high / low when > 0 (else chan.bin, previous 3 days) | running max / min seed | runner.hpp:95, 1086-1095 | PROBED: "dump == max(seed, today) on 1.000 of stocks" |
| ex-rights | abs(pc / last - 1) > 1e-6 triggers rescale by pc / carried close | ex-rights detection tolerance | runner.hpp:951-999 (991) | "(docs/specs/EX_RIGHTS.md)"; PM_QUIRKS #27 -- no status word in code |
| ex-rights | 24-pattern key list (zzxu.last / high / low / upper / lower / a.sum / p.sum, zzpk.open / high / low / p.sum, zzvx.high / low / trEmaO.sum / trDEmaO.sum / trEmaD.sum / trDEmaD.sum, zzmh.hm, zzeg.c.low, zzup.pf.sum / ps.sum, zzhj.c.*, zzxo.last, zzxo.r.*) | fixed list of price-like seed keys rescaled (zzeg.c.high is NOT in the list) | runner.hpp:957-960 | none stated in code; CRUCIBLE_EXR_KEYS "adds patterns to the list (probe)" |
| zzba out | B / A when both weighted and A > 0, else whichever has weight, else 0 | slot-7 rule | runner.hpp:329-337 | "ZZBA slot 7 (docs/specs/ZZBA.md)" -- no status word |
| zzeg out (old path) | mid / rEma; mid itself when mean 0 / NaN / no weight; 0 when tm <= 0 | legacy slot-7 rule (only under CRUCIBLE_ZZEG_OLD) | runner.hpp:339-347 | "ZZEG slot 7 (docs/specs/ZZEG.md)" |
| zzcb out | mean, 0 with no weight | slot-7 rule | runner.hpp:349-353 | "ZZCB slot 7 (docs/specs/ZZCB.md)" |
| zzup out | fast (zzup.pf) / slow (zzup.ps); 0 before open or zero weight / mean | slot-7 orientation | runner.hpp:355-362 | GUESSED: "Guessed orientation: fast (zzup.pf) over slow (zzup.ps), the earlier fit; the spec's member order is not mapped yet." |
| zzjb.b / zzjb2.b | snapshot last price / pre close - 1; 0 only when tm < 0 (row at clock 0 carries the value) | slot-7 out[1] | runner.hpp:624-633 | READ + PROBED: "slot 7 (0xf5a60) out[1] = r = [0xf8] / [0x100] - 1"; "PM 0.010487 for both on 1202"; "differ by whole ticks (2:1, 2:3, 14:11 on 1204)" |
| zzgh.nb | (buy - sell) / (buy + sell), NaN when sum 0 | ratio() | runner.hpp:471 | none stated |
| held families | list of 32 stems | columns forced NaN "until every guessed detail is confirmed from the asm": zzqo zzoe zzso zzbs zzwf zzxt zzbo zzwa zzzl zzow zzhi zzpp zzuc zzro zzag zzaa zzal zzgh zzdw zzie zzxo zzyj zzlk zzfb zzui zzqf zzmh zzef zzop zzpk zzhj zzab | runner.hpp:474-480 | "HELD ... (user, 2026-12-03: \"no guesses, just facts\")"; "flagged guess till solved"; "ZZOP intraday: lookup moment / side offset / age unit to grade; ZZEF: re-check its slot 5 against LEVELS.md before unholding" |
| exact columns | zzbt.a zzbt2.a zzzl.d zzzl.f zzzl2.b..g,i zzxo zzvm2 zzop.h/i/j | exempt from hold | runner.hpp:481-483 | "already grade bit-exact against PM (rings7, 1202 capture): solved by evidence, not held" |
| book event | f[3] 1 add / 2 delete; f[4] 1 market / 3 best-own / else limit; side 0 order not added | event -> book mapping | runner.hpp:366-378 | none stated |
| zzhj seed | 16 values per stock (CRUCIBLE_HJ_PREV file) | yesterday's zzhj.c.0..15 | runner.hpp:288-304, 1101-1102 | none stated |
| day table seek | first label > 34200 (09:30:00) => END-labelled: read first label >= now; else last label <= now; row 0 before first label | prior-day table lookup rule | daytab.hpp:1-3, 41-63 | READ for base rule: "PM's 0x136170, mode 0"; GRADED for end-labelled default: "(grade U, 1202)" |
| day table | exact label match by name | field lookup | daytab.hpp:21-23 | READ: "0x8cb60, unordered_map<string, int>::find" |
| day table | at_row: row = minute from 09:15 | minute tables by row index | daytab.hpp:64 | none stated |

#### 1f. ring_export / merge

| family-or-area | value | what it is | file:line | status |
|---|---|---|---|---|
| ring_export | 54150.0 | default `--stop` local second of day (15:02:30); records after it dropped | ring_export.cpp:193, 271, 333, 364 | none stated |
| ring_export | +28800 | local sod = UTC ns + 8 h | ring_export.cpp:142 | "lake.py sod()" |
| ring_export | tc(): 41400 / 46800 / 7200 | trading clock of LOCAL sod | ring_export.cpp:143 | "dcp_build.tc" |
| ring_export | exchange time as epoch double D0 + ms/1000, then fmod | L3 exchange second carries an epoch's ulp (2.4e-7 s) | ring_export.cpp:148-163 | PROBED: "PM's rec+0x20 is an EPOCH double ... (PM's runtime, 1204: bit-equal on every order / trade record probed)"; snapshots "hold the exact ms / 1000 clock in PM" |
| ring_export merge | same receive ns: L3 record before snapshot (rank trade 1, order 2, cancel 3, snapshot 3.5, index 4) | tie rule | ring_export.cpp:437-456 | PROBED + GRADED: "probe, 000988 1204 10:11:39.326486765 ... the one exact tie goes to the tick"; "Graded 2026-12-09: 1204 198 / 185 -> 203 / 193 ... no column down" |
| ring_export merge | sort key (sid, local ns, kind rank, kind, sequence, exchange s) | event order | ring_export.cpp:446-456; header :4 | "as lake.py sorts" |
| ring_export | SH trade side: flag B/S, else later order number; SZ: larger appl seq = aggressor | aggressor side rule | ring_export.cpp:381-384 | none stated |
| ring_export | SZ cancel = trade record function_code 'C', price 0, side from bid_order != 0 | cancel mapping | ring_export.cpp:370-376 | "(ZZBO slot 4)" -- no status word |
| ring_export | SH order kinds 'A' / 'D' only; SZ '1' market, '2' limit, 'U' best-own | order type mapping | ring_export.cpp:344-354 | none stated |
| ring_export | 399300 (SZ) | default index whose level feeds kind-4 events | ring_export.cpp:194, 272 | none stated |
| ring_export / ZZFB | 399300.SZ, 399905.SZ, 000300.SH | index amount codes of ZZFB slot 6 | ring_export.cpp:195-197 | "CSI 300 / CSI 500 SZ copies (r246) + the SH CSI 300" |
| ring_export | index = SH sid < 1000, SZ 399000..399999 | index vs stock test | ring_export.cpp:180 | none stated |
| ring_export | market codes 3553 / 3554 | SSE / SZSE ids | ring_export.cpp:114 | "lake.py's SSE / SZSE" |
| ring_export | snapshot f[] = bid1, ask1, high, low, open, pre close, amount, bid1 qty, ask1 qty; 42-wide level row | record layout handed to the engine | ring_export.cpp:288-299 | "PM rec+0x28" / "rec+0x30" offsets quoted |


### Absent-key defaults and inert-when-absent conditions (supports the DEFAULT flags of Table 1)


Defaults substituted:

| key | default when absent / NaN | file:line |
|---|---|---|
| zzav*.fxs | start = 60 (whole minute) | families/outs.hpp:178, 281-282 |
| zzbt*.lhl | the term's own hl (tot.half) | families/zzbt.hpp:195-196 |
| zzag*.lvlId | -1 (all levels); < 0 -> -1 | families/zzag.hpp:120-121 |
| zzhi*.lvlId | NaN or <= 0 -> -1 (all levels) | families/zzhi.hpp:181-182 |
| zzpp*.lvlId | NaN or < 0 -> -1 (all levels); 0 kept | families/zzhi.hpp:189-190 |
| zzie*.lvlId | NaN or <= 0 -> -1 (all levels) | families/zzie.hpp:51-52 |
| zzie*.ptb | absent -> weight 1 per order (by_qty false) | families/zzie.hpp:51-52 |
| zzab*.loadCp | absent or 0 -> no seed / no dump | families/zzab_pm.hpp:45-46 |
| zzeg.loadCp | absent or 0 -> no seed / no dump | families/zzeg_pm.hpp:34-35 |
| zzeg2 hl (no key read at all) | 300.0 hard-coded | families/zzeg_pm.hpp:79 |
| zzeu*.lvlIdxList.<j> / zzef*.lvlIdxList.<j> | missing or out of [0, 10) entries skipped (empty list possible for zzeu) | families/outs.hpp:262-264; families/zzef.hpp:37-39 |
| zzui.window / .fast / .slow | no default: NaN cast to size_t (undefined) if the step/count keys exist but these do not | families/decoded.hpp:192-193, 210-211 |
| zzbt*.hl | no default: NaN half-life if cutoff is present and hl absent | families/zzbt.hpp:194 |
| zzht*/zzeu*/zzfe*.bts | discovered by key, so always present | families/outs.hpp:250-275 |
| zzgh / zzgh2 blen | not read: 948 / 1422 slots hard-coded | families/zzgh.hpp:109, 129 |
| zzfb (rule grid) | not read: 711 slots hard-coded | families/zzfb.hpp:11 |
| zzab2.r / zzba / zzbd / zzeb.p / zzeg rule half-lives | not read: 300 / 300 / 100, 200 / 100 / 300 hard-coded | zzab.hpp:12, zzba.hpp:12-13, zzbd.hpp:19, 44-47, zzeb.hpp:12, zzeg.hpp:34 |

Inert when absent:

| family / term | condition | file:line |
|---|---|---|
| every rc() key | CRUCIBLE_RUNTIME_CONSTS unset or file missing -> rc() = NaN for all | families/decoded.hpp:22-23, 38-42 |
| decoded (zzhj.p, zztx.r, zzeb, zzui, zzcb) | constants map empty -> on = false, no pushes, no dump | families/decoded.hpp:98, 164, 227, 256 |
| decoded slot samplers | zzhj.p.step / zzui.step NaN -> take() false | families/decoded.hpp:87 |
| decoded windows | window.* NaN -> in_window false; window.t_max NaN -> trade hook returns | families/decoded.hpp:152-154, 227 |
| outs trade / order hooks (zzvm, zzht trades, zzav, zzkp) | window.t_max NaN -> !(t <= t_max) returns | families/outs.hpp:218, 332, 340 |
| zzvm / zzav / zzkp terms | discovered by <term>.hl; none -> no term | families/outs.hpp:244, 277, 285 |
| zzht / zzeu / zzfe terms | discovered by <term>.bts | families/outs.hpp:250, 258, 270 |
| zzab_pm | term needs .hl and .blen | families/zzab_pm.hpp:35 |
| zzag | terms discovered by .lvlId (zzaa.a / .b columns always emitted) | families/zzag.hpp:117, 127-130 |
| zzal | zzal.hl NaN -> off, no columns | families/zzal.hpp:24-25, 65 |
| zzbo | needs hl, lvlId, blen > 0 | families/zzbo.hpp:38-39, 94-95 |
| zzbs | term needs blen > 0 and qbt > 0 | families/zzbs.hpp:35-36 |
| zzbt | term needs .cutoff | families/zzbt.hpp:188-189, 214 |
| zzdw | needs hl and blen > 0 (out_names tests hl only) | families/zzdw.hpp:22-23, 39 |
| zzef | term needs .hl and .lvlIdxList.0 | families/zzef.hpp:28 |
| zzeg_pm | zzeg.hl NaN -> off (unless CRUCIBLE_ZZEG_HL set) | families/zzeg_pm.hpp:31-33 |
| zzeg2_pm | no key: always on | families/zzeg_pm.hpp:78-91 |
| zzfb_pm | term needs .blen | families/zzfb_out.hpp:40 |
| zzfq | needs hl, blen > 0 and table ZZGW | families/zzfq.hpp:41-44, 124-125 |
| zzhi / zzpp | terms discovered by .lvlId | families/zzhi.hpp:187-188 |
| zzhk | needs hl and lvlId | families/zzhk.hpp:23-25, 40 |
| zzho | term needs .hl | families/zzho.hpp:32 |
| zzie | terms discovered by .lvlId; zzxc needs table ZZXC and window.t_max (zzxc columns always emitted, 0 when off) | families/zzie.hpp:50, 55, 107, 149 |


| family | key | when absent / NaN | file:line |
|---|---|---|---|
| ZZJA | zzja.prevDays | inert (also if < 1, or table ZZJAH / sod key zzja.s<N> missing) | zzja.hpp:26, 31 |
| ZZJX | <term>.blen | term not listed (outs::terms("zzjx","blen")) | zzjx.hpp:141 |
| ZZJX | <term>.qbt | default 1 cell (also when < 1) | zzjx.hpp:148 |
| ZZSF | zzsf.hl | inert | zzjx.hpp:160 |
| ZZKO | zzko.hl | inert | zzko.hpp:30 |
| ZZKO | zzko.fxs | default 60.0 | zzko.hpp:33 |
| ZZOW | zzow.hl / zzow2.hl | that term skipped | zzko.hpp:36 |
| ZZLF | zzlf.lt | inert (also when table ZZDS missing) | zzlf.hpp:69 |
| ZZLF | zzlf.lvlId | default 1 | zzlf.hpp:76 |
| ZZLF | zzlf.low | no size bound (needs > 0 and table ZZAC) | zzlf.hpp:71 |
| ZZMH (pm) | zzmh.m | inert (mh_on false) | zzxu_pm.hpp:96-97 |
| ZZMH (pm) | zzmh.hl | default 10.0 | zzxu_pm.hpp:94 |
| ZZMH (pm) | zzmh.s | default 2.0 | zzxu_pm.hpp:91, 95 (also rules.hpp:97) |
| ZZMO | <term>.lt | term not listed | zzmo.hpp:23 |
| ZZMO | <term>.lvlId | default 1 | zzmo.hpp:27 |
| ZZOE | zzoe.hl / lsq / lvlId | inert if any absent (or ZZAC missing) | zzoe.hpp:28 |
| ZZOE | zzoe.lsq not 50 / 90 / 95 | column q98 | zzoe.hpp:33 |
| ZZOP | zzop.hl / zzop2.hl | that term skipped | zzop.hpp:28 |
| ZZOR | <term>.lvlId | term listed by this key; NaN or < 0 -> -1 (all levels) | zzor.hpp:26-28 |
| ZZOR | window.t_max | NaN -> gate !(t <= NaN) true -> no order ever counted | zzor.hpp:32-33 |
| ZZPK (pm) | zzpk.hl | inert | zzpk_pm.hpp:60-61 |
| ZZPK (pm) | zzpk.loadCp | NOT read by the engine (seed always applied; env CRUCIBLE_ZZPK_SEED) | zzpk_pm.hpp:7, 30-34 |
| ZZPZ | zzpz.lag.<i> / zzpz.hl.<i> | entries counted until first absent pair (max 8); none -> inert | zzpz.hpp:33 |
| ZZQF | <term>.sthspan | terms enumerated from keys starting "zzqf" ending ".sthspan"; none -> inert | zzqf.hpp:21-30 |
| ZZQF | <term>.sOrder | NaN cast to int (undefined; no default) | zzqf.hpp:186 |
| ZZQF | <term>.jumpval | non-int term: thr = NaN (no default); int term with jumpval <= 0 / NaN: 0.005 until ZZDS h is read | zzqf.hpp:194 |
| ZZQF | <term>.jumpval_int | absent -> treated as not int | zzqf.hpp:188 |
| ZZRB | zzrb.hl / zzrb.mlc | inert if either absent | zzrb.hpp:33 |
| ZZRG | zzrg.hl | inert | zzrg.hpp:26 |
| ZZZS | zzzs.hl | inert | zzrg.hpp:27 |
| ZZRI | <name>.ns | default: zzri -> false ("s"), zzri2 -> true ("ns"); family is never inert | zzri.hpp:25-27 |
| ZZRO | <term>.hl | term not listed | zzro.hpp:88 |
| ZZRO | <term>.lvlId | NaN or < 0 -> -1 (all levels) | zzro.hpp:93 |
| ZZSA | <term>.hl / <term>.blen | term skipped if either absent | zzsa_pm.hpp:34 |
| ZZSA | <term>.loadCp | absent / 0 -> no seed | zzsa_pm.hpp:45-46 |
| ZZSO | zzso.hl / lsq / lvlId | inert if any absent (or ZZAC missing) | zzso.hpp:76 |
| ZZSO | zzso.lsq not 50 / 90 / 95 | column q98 | zzso.hpp:81 |
| ZZSO | sod key zzso.vr | missing / <= 0 -> no push | zzso.hpp:102-103 |
| ZZTS | zzts.dump | absent / 0 -> normal (one-output) mode; inert only when table ZZTS missing | zzts.hpp:25-26, 23 |
| ZZUC | zzuc.hl / zzuc.blen | inert if either absent or blen <= 0 | zzuc.hpp:38 |
| ZZHX | zzhx.hl / hlf / blen | inert if any absent or blen <= 0 | zzuc.hpp:53 |
| ZZVX (pm) | zzvx.hl | default 30.0; family always on | zzvx_pm.hpp:25 |
| ZZWA | (no rc key) | inert when table ZZWA or ZZMS missing | zzwa.hpp:51 |
| ZZWF | zzwf.hl / zzwf.lq | inert if either absent | zzwf.hpp:34 |
| ZZWF | zzwf.lq not 50 / 90 / 95 | column q98 | zzwf.hpp:38 |
| ZZWF | zzwf.mlc | not read by the engine (spec: read and unused by PM) | zzwf.hpp:3 |
| ZZWJ | zzwj.lb.<i> | list ends at first absent (max 8); none -> inert | zzwj.hpp:28-30, 37 |
| ZZXO | zzxo.blen | default 10.0 (also when <= 0) | zzxo.hpp:30, 36 |
| ZZXT | <term>.hl / <term>.lvlId | term skipped if either absent | zzxt.hpp:36 |
| ZZXU (pm) | zzxu.hl | default 300.0; family always on | zzxu_pm.hpp:20 |
| ZZXU (pm) | zzxu.tm | default 3.0 | zzxu_pm.hpp:17, 21 |
| ZZYG | <term>.hls.<i> / <term>.btsList.<i> | entries until first absent pair (max 8) | zzyg.hpp:44 |
| ZZQO | (no rc key) | always on; table ZZQO missing -> d = raw net qty | zzyg.hpp:61, 150 |
| ZZYJ | <term>.lvlId | term listed by this key; NaN / < 0 -> all levels | zzyj.hpp:61-64 |
| ZZYJ | <term>.hl | default 0.0 (= ZZUG static band) | zzyj.hpp:64 |
| ZZLK | <term>.lvlId | term listed by this key; NaN / <= 0 -> all levels | zzyj.hpp:68-70 |
| ZZZL | <term>.blen | term skipped if absent or <= 0 | zzzl.hpp:55 |
| ZZZL | <term>.forH | absent / 0 -> ungated (pre-open index records count) | zzzl.hpp:62-63 |

Rule-path families in this slice (zzjb, zzmh.hpp, zzpk.hpp, zzqj, zzup, zzvm, zzvx.hpp, zzxu.hpp, zzui, zzxo grid) read no rc key: their half-lives / slot counts are literals in the source (listed in section 1).


| key | default when absent / NaN | file:line |
|---|---|---|
| zzmh.s | 2.0 ("2 when the private file lacks it") | rules.hpp:97 |
| window.t_max (read in families, noted here because runner's zzie / zzor gating depends on it) | no default in this slice | - |
| (seed keys) zzvm.c.v, zzvm.c.tpv, zzqj.v, zzqj.tpv, zzmh.hm | not carried unless > 0 (st.hm becomes NaN when absent) | runner.hpp:1078-1083 |
| (seed keys) zzeg.c.high / low | chan.bin value kept when seed absent or <= 0 | runner.hpp:1086-1094 |
| (seed keys) <rule>.sum / .wgt / .t | rule Ema not seeded when any of the three is NaN | runner.hpp:1109-1110 |
| --rows-window | 34200.0, 53820.0 | runner.hpp:739 |
| --stop (ring_export) | 54150.0 | ring_export.cpp:193 |
| --index / --index-amt | 399300; {399300.SZ, 399905.SZ, 000300.SH} | ring_export.cpp:194-197 |
| CRUCIBLE_END_SH / _SZ | 1e300 (no cut) | runner.hpp:1001-1003 |

No other rc() call exists in this slice (only rules.hpp:97).

## Table 3 -- probe knobs still in the code (CRUCIBLE_* and knob() / improve() names)

Read through std::getenv or through knob() (families/variants.hpp:28-32: a CRUCIBLE_VARIANTS override, else the environment). Classification = the comment's words.

| name | file:line | what it switches | default | classification (comment words) |
|---|---|---|---|---|
| CRUCIBLE_RUNTIME_CONSTS | families/decoded.hpp:22 | path of the private key/value constants file | unset = all rc() NaN | configuration input ("kept off git; without it the family is inert") |
| CRUCIBLE_ZZCB_SIDE (=bid) | families/decoded.hpp:105 | zzcb.r level-1 side bid instead of ask | ask | open candidate: "side probe; default ask" (family zzcb status::open) |
| CRUCIBLE_DECAY_OUT (1..7) | families/outs.hpp:133 | floating-point form of the read-out decay factor | 0 = exp(-(c * r)) | probe, vote done: "the vote on the factor's form (DECAY_OUT) left the coded form best" (kept for reference) |
| CRUCIBLE_DECAY_T (floor, ceil, round, floor1; comment also lists max) | families/outs.hpp:143 | the time the read-out decays to | fractional row clock | open candidate: "what is decayed TO is the open point". Note: comment lists "max", code parses "floor1" and has no "max" |
| CRUCIBLE_RINGGATE (local, open) | families/outs.hpp:309 | slot-5 ring gate of ZZPZ / ZZYG / ZZWJ: local second / every snapshot | read gate on the exchange second | open candidate / grade test: "Grade tests for PM's ring having rows before 09:30:00 at its first output" |
| CRUCIBLE_IMPROVE (via improve()) | families/variants.hpp:39 | named improvements over PM's behaviour | unset = PM's behaviour | improvement toggle ("Unset = PM's behaviour everywhere, the reproduction") |
| improve("zzal_one_side") | families/zzal.hpp:23 | one-sided book uses the non-empty side's mean price | off | improvement toggle (PM_QUIRKS #1) |
| improve("zzbt_no_level") | families/zzbt.hpp:106 | no level with weight on the asked side -> 0 | off | improvement toggle (PM_QUIRKS #2) |
| improve("zzfq_decay") | families/zzfq.hpp:46 | untouched bucket pushed 0 at a bin change | off | improvement toggle (PM_QUIRKS #3) |
| CRUCIBLE_TRACE_OUT / CRUCIBLE_TRACE_SIDS | families/variants.hpp:53-54 | push trace file and traced sids | off | debug-trace |
| CRUCIBLE_ONE_SIDE (=0) | families/variants.hpp:96 | one-sided book handling as PM | on (PM handling) | restore-old-behaviour switch: "=0 restores the engine's earlier handling (0 / no push)" |
| CRUCIBLE_VARIANTS | families/variants.hpp:137 | extra instances of a family with knob overrides | none | sweep mechanism (not a decision) |
| CRUCIBLE_ZZAG (=one) | families/zzag.hpp:47 | both slot-7 times on the local time | two times (exchange for band) | restore-old-behaviour switch: "puts both on the local time (the earlier reading)" |
| CRUCIBLE_ZZBS_K (=0) | families/zzbs.hpp:52 | window end m = min(k, last1, last2) | m = k | restore-old-behaviour switch: "CRUCIBLE_ZZBS_K=0 = the min form" (graded worse) |
| CRUCIBLE_ZZBT_EQ (=0) | families/zzbt.hpp:93 | strict > / < for the level at the price | >= / <= | restore-old-behaviour switch: "=0 = strict" |
| CRUCIBLE_ZZBT_FB (hi, zero, first, last, p) via knob() | families/zzbt.hpp:105 | fallback level when none has weight | lowest price | refuted probes kept: "hi / zero / first / last / p are probes"; "(CRUCIBLE_ZZBT_FB=p) was graded too and loses rows on every day" |
| CRUCIBLE_ZZEG_HL (=snap) | families/zzeg.hpp:19 | day high / low from the snapshot's fields alone | widened by trades | restore-old-behaviour switch (no label; "= the snapshot's fields alone") |
| CRUCIBLE_ZZEG_HL (numeric) | families/zzeg_pm.hpp:32 | overrides zzeg_pm half-life | rc zzeg.hl | "probe: the rule path's 300 s". NOTE: same env name as zzeg.hpp:19 with a different meaning (atof("snap") = 0 there) |
| CRUCIBLE_ZZEG_W0 (=mid) | families/zzeg_pm.hpp:27 | w == 0 / mean == 0 -> output the span | hold previous | refuted / superseded reading: "the 11-30 relay's reading" |
| CRUCIBLE_ZZEG_ALL | families/zzeg_pm.hpp:53 | push on every snapshot (no window / clock gate) | gated | "probe: every snapshot, as the rule path" |
| CRUCIBLE_ZZEG2_HL (number or inf) | families/zzeg_pm.hpp:80 | zzeg2 half-life | 300.0 | open candidate: form "under grade" |
| CRUCIBLE_ZZFQ (trade, nocx, rawcx) via knob() | families/zzfq.hpp:47 | which records touch a bucket / cancel price | orders + trades + cancels at book price | open candidate: "CRUCIBLE_ZZFQ probe"; "Open: the price a cancel touches" |
| CRUCIBLE_ZZFQ_SEEK (exch, exchfloor) | families/zzfq.hpp:145 | ZZGW seek on the exchange second | local stamp | open candidate: "probe CRUCIBLE_ZZFQ_SEEK" |
| ZZGH_PROBE | families/zzgh.hpp:121 | dump per-bin buy / sell amounts (zzghb.c / zzghs.c) | off | debug-trace (no CRUCIBLE_ prefix) |
| CRUCIBLE_ZZPP_DBG (=sid) | families/zzhi.hpp:156 | prints zzpp parts per mark to stderr | off | debug-trace: "debug" |
| CRUCIBLE_ZZHO (nocx, cxone, cxopp, cxhit, post, cx1) via knob() | families/zzho.hpp:36 | cancel handling / walk variants | pre-apply own-side count, 0.9 for priceless cancels | "probes"; post: "probes the old walk on the applied book" (restore-old); cx1: "keeps the old 1.0" (restore-old); new-order walk "under grade" |
| CRUCIBLE_ZZXC (dseq) | families/zzie.hpp:42 | d divides by n twice instead of n * n | n * n | probe: "the last digit" |
| CRUCIBLE_ZZIE (swap, nogate) | families/zzie.hpp:64 | side A = bids / no zeroing at t <= 0 | A = asks in the loop, gate on | probe tokens; nogate: "slot 7 has no open gate in the spec; PM is nonzero on the 09:30:00 row" (open) |
| CRUCIBLE_ZZJX_PX (knob) | zzjx.hpp:140 | binned price / P source: last / mid / pmid | last | "CRUCIBLE_ZZJX_PX = mid restores the mid for both" (restore-old-behaviour) |
| CRUCIBLE_ZZJX_BINS (knob) | zzjx.hpp:146 | "all" = unfinished bin counts | completed only | "CRUCIBLE_ZZJX_BINS=all is the probe" |
| CRUCIBLE_ZZJX_LAG (knob) | zzjx.hpp:152 | N more bins held back | 0 | "probes" |
| CRUCIBLE_ZZJX_SKIP0 (knob) | zzjx.hpp:153 | day's first bin never enters | 0 | "probes" |
| CRUCIBLE_ZZJX_GATE (knob) | zzjx.hpp:154 | bins required before output | 2 | "probe CRUCIBLE_ZZJX_GATE = N"; default set by grade |
| CRUCIBLE_ZZJX_BINV (knob) | zzjx.hpp:155 | bin value: last / first / hfirst | last | "probe" |
| CRUCIBLE_ZZJX (knob) | zzjx.hpp:158 | reference x: pre close / bid / ask / mid / live | pre close | "CRUCIBLE_ZZJX probes"; "live (... all outputs 0)" (refuted) |
| CRUCIBLE_ZZLF_S (knob) | zzlf.hpp:52 | scale field (vr30 / ms30 / msr30 / mb30 / ZZDS field) | vr30 | "Scale under grade" (open candidate) |
| CRUCIBLE_ZZLF_MULT (knob) | zzlf.hpp:56 | scales the reach | 1.0 | "(probe)" |
| CRUCIBLE_ZZLF_ABS (knob) | zzlf.hpp:57 | absolute reach instead of relative | 0 | "under grade" (open candidate) |
| CRUCIBLE_ZZLF_NLV (knob) | zzlf.hpp:58 | first N levels, no price reach | 0 (off) | probe |
| CRUCIBLE_ZZLF_TICK (knob) | zzlf.hpp:59 | reach = lvlId * K * 0.01 yuan | 0 (off) | probe |
| CRUCIBLE_ZZLF (knob; flags noq gt swapq cnt smid best tex) | zzlf.hpp:60-64 | size-bound / mid / age-clock variants | none | "smid (the snapshot's mid, the old default)" (restore-old); others probes |
| CRUCIBLE_ZZPK_PRE | zzpk_pm.hpp:28 | pre-open snapshots update too | off | "UNREAD bindings, probes: byte [0x150]" (open candidate) |
| CRUCIBLE_ZZPK_D | zzpk_pm.hpp:29 | D seeded with prev close instead of first open | open | "UNREAD bindings, probes" (open candidate) |
| CRUCIBLE_ZZPK_SEED | zzpk_pm.hpp:33 | loadCp seed: all / nod / ema / 0 | all | "Probe" |
| CRUCIBLE_ZZQF_CLOCK | zzqf.hpp:174 | "local" = receive-time clock | exchange | "probes the receive time" |
| CRUCIBLE_ZZQF_THR_MULT | zzqf.hpp:177, 180 | scales every term's threshold | 1 | "unit probes" |
| CRUCIBLE_ZZQF_H_MULT | zzqf.hpp:180 | scales every term's window | 1 | "unit probes" |
| CRUCIBLE_ZZQF_CAP | zzqf.hpp:181 | keep only newest N confirmed swings | 0 (keep all, "as decoded") | "probe" |
| CRUCIBLE_ZZQF_NODE_WINDOW | zzqf.hpp:182 | drop swings older than now - h | off | "probe" |
| improve("zzqf_no_lunch") | zzqf.hpp:178 | lunch snapshots not fed to smoother | off (PM behaviour) | "improvement" (PM_QUIRKS #18) |
| CRUCIBLE_ZZSO (knob; flags tloc ge mid noband qother nowin amt) | zzso.hpp:72-75 | clock / size test / mid / band / side / window / amount variants | none | "probe knobs" |
| CRUCIBLE_ZZSO_Q (knob) | zzso.hpp:82 | quantile column override (q5 .. q98) | per lsq | "probe" |
| CRUCIBLE_ZZWA (knob; flags hbid hinv hsum htq kq kta ksa) | zzwa.hpp:45-48 | alternative forms of outputs h and k | none | "probe knobs"; header "Open: its call cadence" |
| CRUCIBLE_ZZWF_B / CRUCIBLE_ZZWF_S (knob) | zzwf.hpp:41-42 | threshold group for buy / sell (pb / ps / ab / as) | ab / as | "the best pair by grade; ... probe the others" (open candidate / graded) |
| improve("zzwf_first_trade") | zzwf.hpp:32 | size test also on first trade | off (PM behaviour) | "improvement" (PM_QUIRKS #19) |
| CRUCIBLE_ZZXT (knob) | zzxt.hpp:41 | "pre": pre-open orders count in running stats | off | "(probe)" |
| CRUCIBLE_ZZXT_PRIOR (knob) | zzxt.hpp:42 | 0 = no ZZUGSS ab pseudo-observation | on | "CRUCIBLE_ZZXT_PRIOR=0 starts from nothing (the old form)" (restore-old) |
| CRUCIBLE_ZZXT0 (knob) | zzxt.hpp:43 | lvlId == 0 output form: sd / n1 / half / ab / mab / dab | (mean - m) / cd | "probes"; default is "the best match so far, not exact" (open candidate) |
| CRUCIBLE_ZZXT_EMA0 (getenv) | zzxt.hpp:72 | 0 = no t = 0 prior push into the Emas | on | "CRUCIBLE_ZZXT_EMA0=0: no push" (restore-old) |
| CRUCIBLE_ZZYJ (getenv; flags prior lunch) | zzyj.hpp:56-59 | prior pseudo-observation; drop orders stamped in lunch | both off | "probes" (open candidates: "this class's ctor reads `ab` too"; "PM drops the one order of 601727") |
| CRUCIBLE_BOOK_PURGE | hob.hpp:95-104; hob_flat.hpp:493-500 | off = no purge; trade = purge on every trade-record reduction; default = purge when a trade record empties the level | 1 (purge on emptied level) | open candidate for "trade": "no day seen so far separates it from the default"; "off" = restore-old-behaviour |
| CRUCIBLE_BOOK_AHEAD | hob.hpp:107-121; hob_flat.hpp:503-510 | off = none; px = only when trade price differs from the order's book price | 1 (always drop ahead) | open candidate for "px": "grades the same as the default on 1203 / 1204"; "off" = restore-old-behaviour |
| CRUCIBLE_TRACE_PX | hob.hpp:173-185; hob_flat.hpp:567-573 | trace one price level / all | off | debug-trace |
| CRUCIBLE_TRACE_T0 / _T1 | runner.hpp:1177-1178 | local-time window of the level trace | all day | debug-trace |
| CRUCIBLE_HOB_NODE (compile flag) | hob.hpp:425 | build on the node book instead of hob_flat | flat | operational ("readable reference") |
| CRUCIBLE_TAB_AHEAD | daytab.hpp:28-30, 40 | read the row AFTER the last label <= now | off | "probe"; "Grade P ... PM reads the next minute's row" (superseded by the end-labelled default) |
| CRUCIBLE_TAB_CEIL / CRUCIBLE_TAB_FLOOR | daytab.hpp:31-32, 44-48 | force first label >= now / last label <= now per table | by label convention | "force either seek for a probe" |
| CRUCIBLE_TAB_GT | daytab.hpp:52-56 | strict > instead of >= in the ceil seek | >= | "for a probe"; "On the local stamp a strict > gives the same rows (1203 / 1204: no column moved)" -- open (not separated) |
| CRUCIBLE_HJ_PREV | runner.hpp:288-304 | file of yesterday's zzhj.c.0..15 | unset | operational input |
| CRUCIBLE_ROW_DEDUP | runner.hpp:308, 1224-1247 | not score a snapshot equal to the previous in price / volume / ten levels | off | "probe" (earlier dedup hypothesis; superseded by the amount / bid1 / ask1 rule) |
| CRUCIBLE_ROW_ALL / improve("score_all") | runner.hpp:309-310, 1221 | score every in-window snapshot | off | restore-old-behaviour ("the old behaviour") and improvement toggle "(PM_QUIRKS.md #21)" |
| CRUCIBLE_ROW_GRID | runner.hpp:306-315, 1255-1260 | one scored row per 3-second bin of local / exch / lsod clock | 0 | "probe" |
| CRUCIBLE_ZZEG_OLD | runner.hpp:341 | zzeg output from the rule path instead of zzeg_pm | off | restore-old-behaviour |
| CRUCIBLE_UNHOLD | runner.hpp:492 | do not NaN the held families | off | "port tests only: check the held code against its reading" |
| CRUCIBLE_ZZJB | runner.hpp:624-631 | =trade: trade-stream price and the > 0 gate | snapshot price | restore-old-behaviour ("restores the trade-stream price and the > 0 gate") |
| CRUCIBLE_NOSEED / CRUCIBLE_NOSEED_CHAN | runner.hpp:837-850 | listed stocks start without carried state (and channel / band) | unset | "probe ... the ex-rights day hypothesis" |
| CRUCIBLE_ALLCOLS | runner.hpp:905 | skip the column-cut plan (compute every ema column) | off | operational |
| CRUCIBLE_PROFILE | runner.hpp:512, 923 | per-block timing | off | operational |
| CRUCIBLE_SEED_SCALE | runner.hpp:924-950 | multiply chosen seed keys of a stock by a ratio (0 = NaN) | unset | "probe" |
| CRUCIBLE_EXR | runner.hpp:951-956 | =0 disables the ex-rights rescale | on | restore-old-behaviour ("On by default (CRUCIBLE_EXR=0 = off)") |
| CRUCIBLE_EXR_KEYS | runner.hpp:961 | extra key patterns for the rescale | unset | "(probe)" -- the key list is open |
| CRUCIBLE_LAT | runner.hpp:526, 1000 | latency histograms | off | operational |
| CRUCIBLE_END_SH / CRUCIBLE_END_SZ | runner.hpp:1001-1003, 1145-1148 | drop L3 records after a local second per market | 1e300 (off) | "probe" -- open candidate: PM_QUIRKS #26 behaviour is NOT applied by default |
| CRUCIBLE_END_SNAP | runner.hpp:1004, 1148 | with the above, drop snapshots too | off | "probe" |
| CRUCIBLE_PREFAULT | runner.hpp:1005-1007; main.cpp:76-78 | pre-size / prefault the book, keep freed memory | off | operational ("a jitter knob, no effect on any output") |
| CRUCIBLE_DAY_RESET | runner.hpp:1008, 1069-1090 | start-of-day reset of day totals / channel / zzvx seed | off | "only for grading against 224's .jz" |
| CRUCIBLE_PIN | main.cpp:73-79 | pin workers to CPUs | off | operational ("Jitter knobs, no effect on any output") |
| CRUCIBLE_EXCH_EXACT | ring_export.cpp:148-155 | =1: L3 exchange second = exact hms() instead of the epoch-rounded value | off | restore-old-behaviour ("restores hms() for these too") |
| CRUCIBLE_TIE | ring_export.cpp:437-445 | =snap: snapshot before L3 record on equal receive ns | tick first | restore-old-behaviour ("restores kind order, the snapshot first") |

## Gaps

### (a) Config keys with no reader or no doc

- Documented, no reader in the engine: zzhx.hlr, zzhx.factor; zzlf.high (ZZLF.md says the ctor reads it; not in
  PARAMS.md); zzow.dir (mode fixed by the term name) and zzow.ls; zzxt.ls; zzri.dir (engine reads its own `.ns`);
  zzzl.prevDays (3 is a literal), zzzl.hl / lvlIdxList; zzja.forH; zzfb.forH ("HELD"); zzqf2.forOut; zzgh.blen and
  zzjb.blen (slot counts 948 / 1422 are literals); zzeg2 prevDays / blen; dump of zzal / zzwa / zzxo / zzqo / zzxc;
  useOb; dumpCp; loadCp as a FLAG for zzgh, zzhx, zzmh, zzxu, zzzs, zzpk, zzvx (the seed is applied unconditionally;
  only zzab / zzeg / zzsa read it).
- Dead keys (PM never uses them, PM_QUIRKS #16): zzjx.hl, zzwf.mlc. Neither is read by the engine.
- Read by the engine, not documented as keys of that class: zzeg.hl, zzeg.loadCp, zzvx.hl (PARAMS: "Keys: none named");
  zzab.loadCp; zzpk.hl is in ZZPK.md but PARAMS says "none named".
- Read under a name whose PM key is unread: zzab hl / blen, zzfb blen, zzbt lhl, bts of zzht / zzeu / zzfe ("to
  confirm"), zzie ptb, zzmh m / s ("binding inferred"), zzhk hl / lvlId (code "UNREAD binding", ZZHK.md gives store
  addresses).
- PARAMS.md lists `zzwf.pair` as an engine name; no rc() reads it (now CRUCIBLE_ZZWF_B / _S).
- Defaults that disagree with the spec's ctor default: zzmh.hl 10.0 (zzxu_pm.hpp:94) vs ZZMH.md "ctor default 300";
  zzmh.s 2.0 (zzxu_pm.hpp:95, rules.hpp:97) vs ZZMH.md defaults 1152 / 100; zzop.hl has no default in the engine (spec:
  300). Defaults with no stated source: fxs 60 (outs.hpp:282, zzko.hpp:33), zzxo.blen 10.0, zzjx.qbt 1, zzyj.hl 0.0,
  zzvx.hl 30.0.
- How the "documented, no reader" items are handled since param_check.hpp (PARAMS.md section 2b):
  - zzzl.prevDays: checked against the literal 3; a different value stops the run.
  - zzgh.blen / zzgh2.blen, zzjb.blen / zzjb2.blen: checked against 14220 / 948 and 14220 / 1422.
  - zzeg2 prevDays (any zzeg*.prevDays): checked against 3, the day count of the chan.bin exporter. zzeg2 blen: still
    unread and unchecked (zzeg2_pm has no bin grid; its form is under grade).
  - zzlf.high: present and non-zero stops the run (no upper bound is implemented).
  - zzow.ls, zzxt.ls: present at all stops the run (absent from PM's config today).
  - loadCp of zzgh, zzhx, zzmh, zzxu, zzzs, zzpk, zzvx: present and 0 stops the run (the seed is always applied).
  - zzhx.hlr, zzhx.factor: report only (they enter output a, which the engine does not produce; zzhx.d uses neither).
  - dump (zzal / zzwa / zzxo / zzqo / zzxc), dumpCp, useOb, zzqf2.forOut: deliberately ignored, no factor value.
  - zzow.dir, zzri.dir, zzja.forH, zzfb.forH: READ by PM by name (byte search + code references, 2026-12-09; the first
    `strings` pass that called them dead was wrong). Not wired in the engine: dir is fixed per term name, ZZJA's and ZZFB's
    forH are not applied. dir is a string and cannot go through param_check; to be handled with the ctor reads (R-B).
  - zzzl.hl / lvlIdxList: unset in PM's config, not checked.
- The engine reads zzzl.forH (zzzl.hpp:62), zzrb.mlc (zzrb.hpp:32), zzmh.m and zzmh.s (zzxu_pm.hpp:93-96, rules.hpp:97).
  forH is read by PM too; mlc is probably unused by PM; m / s cannot be judged from the library's strings (one letter):
  ZZMH's ctor decides. Left unchanged; open.

### (b) Implicit parameters whose status is GUESSED / unread / open / under grade

- zzeg2: the whole form and its 300.0 half-life, "under grade" (families/zzeg_pm.hpp:69-79).
- zzhk: ctor bindings "UNREAD binding" (zzhk.hpp:27-28); out[1], [2], [4], [5] "not read".
- zzab / zzsa / zzbo / zzfb / zzzl bin count ceil(14400 / blen): "Assumed (unread)" (zzab_pm.hpp:10, zzzl.hpp:25);
  zzab byte [0x170]; zzsa "Unread: the exact bin rule", the r <= 0 branch (zzsa_pm.hpp:89, 94).
- zzfb: flags [0x1e0] / [0x1e1] "HELD ... taken as on / off" (zzfb_out.hpp:11); index instruments 399300 / 399905 "not
  read ... fixed by the grade".
- zzpk: byte [0x150] and the D seed, "UNREAD bindings, probes" (zzpk_pm.hpp:7, 28-29).
- zzlf: scale sqrt(vr / 240), field vr30 and the relative reach, "Scale under grade" (zzlf.hpp:38-57, 91).
- zzdw: bin trigger and table seek time "Guessed" (zzdw.hpp:31-35). zzaa outputs "Guessed" (zzag.hpp:129). zzxc e / f
  "Guessed". zzro level field order "Guessed" (zzro.hpp:3). zzqo accumulators "GUESSED from the store survey"
  (zzyg.hpp:32). zzup orientation "Guessed" (runner.hpp:355). zzui (window / fast / slow, 10 x 10 s grid) "guess".
- status::guessed families: decoded, outs, zzfb (711 slots), zzgh, zzqf, zzui; status::open: zzcb, zztx.
- zzoe: "UNREAD: the +0x100 twin ..., rec+0x20's stamp" (zzoe.hpp:45). zzho new-order walk "under grade". zzfq cancel
  price "Open". zzxt lvlId == 0 form "the best match so far, not exact". zzbs gap fill "inferred ... not read"; zzbo
  Ema start time 0 "assumed (ctor value not read)". Read-out decay target time: "the open point" (outs.hpp:139).
- No status word at all: jb_drop 0.0304, gh_edges +-0.2 / +-0.6, gh_empty 2, zzhj 870 / 14190 (state.hpp:17-25); zzgh
  half-bin rule (zzgh.hpp:61); 53820 / 54000 exchange windows in rules.hpp; book 1e-9 epsilons; ex-rights key list and
  its 1e-6 trigger (runner.hpp:957-991); --stop 54150.
- 32 stems are still on `held_families` ("flagged guess till solved", runner.hpp:474-480).
- PM_QUIRKS #26 (end-of-day L3 cut) is NOT applied by default (CRUCIBLE_END_SH / _SZ = 1e300).

### (c) Same PM constant, different literals

- Morning window end: `<= 41550` (families/outs.hpp:298, zzbd.hpp:55, zzfb_out.hpp:84, rules.hpp:173) vs `< 41550`
  (families/outs.hpp:319, the READ ring gate).
- Afternoon / session end: 54150 local (outs.hpp:298, rules.hpp:173, zzqf.hpp:208) vs 53820 (zzjx.hpp:186,
  zzgh.hpp:30, rules.hpp:166, runner.hpp:739, AOS gate runner.hpp:1169) vs 54000 (rules.hpp:234, zzso.hpp:34) vs
  trading clock 14550 literal (zzbd.hpp:59) vs rc("window.t_max") (outs.hpp:218, zzor.hpp:32) vs no upper bound
  (zzbt.hpp:207, zzfq.hpp:62, zzbo.hpp:64).
- Session start: 34199.99999 (outs.hpp:298, rules.hpp:173) vs 34200 (zzjx.hpp:186, runner.hpp:1169, rules.hpp:165).
  Lunch upper bound 46800 (zzjx.hpp:186) vs 46799.99999 (zzyj.hpp:37).
- Pre-open gate `t > 0` (most) vs `t >= 0` (zzor.hpp:33, zzxt.hpp:84, zzxu_pm.hpp:49, zzzl.hpp:83).
- Quote validity: `>= 1e-10` (outs.hpp:294, zzal.hpp:38, zzef.hpp:48, zzqf.hpp:223) vs `> 0` (rules.hpp:153-158,
  zzjx.hpp:171, zzsa_pm.hpp:68) vs NaN tests only (decoded.hpp:157).
- 20 half-lives: `> 20.0` on push (state.hpp:40, decoded.hpp:53, zzbt.hpp:33) vs `>= 20.0` on read-out (outs.hpp:161).
- Market-sell sentinel: PM 1e-6 per the comment, book stores 1e-4 (hob.hpp:275, hob_flat.hpp:691), while skips compare
  with 1e-6 (hob.hpp:225-227, zzal.hpp:43, zzhk.hpp:77, zzso.hpp:89).
- Price-match epsilon 1e-5 (zzpz.hpp:71, zzyg.hpp:72, zzlf.hpp:106) vs 1e-9 (zzoe.hpp:45, hob.hpp:232).
- Day length: 14400 (zzzl.hpp:25, zzjx.hpp:149) vs 14220 (state.hpp:16, decoded.hpp:72, runner.hpp:1113).
- zzgh code cuts: strict `>` (zzgh.hpp:80) vs "edge goes up" searchsorted (zzgh.hpp:100, state.hpp:18).
- Trading-clock map written in several places with different lunch handling (rules.hpp:23, ring_export.cpp:143, zzbo.hpp:33,
  zzfb_out.hpp:79, zzhj.hpp:16, outs.hpp:321, zzjb.hpp:15, zzqf.hpp:202).
- Rule path vs pm path duplicates: zzmh hl 10 (zzmh.hpp:12 / zzxu_pm.hpp:94), zzvx 30, zzxu 300 / 3.0, zzpk 300
  (zzpk.hpp:12) vs no default (zzpk_pm.hpp:60).
- Doc vs code: ZZAB.md "k = round(clk / w)" vs floor (zzab_pm.hpp:86); env CRUCIBLE_ZZEG_HL has two meanings
  (zzeg.hpp:19, zzeg_pm.hpp:32); CRUCIBLE_DECAY_T comment lists "max", code parses "floor1" (outs.hpp:138, 145).

### Full lists of same-constant-different-literal candidates (as collected per slice)


1. Session window written three times as literals: outs::in_window families/outs.hpp:298; families/zzbd.hpp:55;
   families/zzfb_out.hpp:84 (identical numbers, separate copies). The ring gate families/outs.hpp:319 uses the same numbers
   but an EXCLUSIVE AM end (tod < 41550) on whole seconds. decoded uses private window.* keys instead
   (families/decoded.hpp:152-154), inclusive both ends.
2. Trade-clock session end: zzbd hard-codes t <= 14550 (families/zzbd.hpp:59) while outs / decoded use rc("window.t_max")
   (families/outs.hpp:218, 332; families/decoded.hpp:153, 227); zzbt / zzfq / zzbs / zzbo trade hooks have no upper bound
   (families/zzbt.hpp:207, families/zzfq.hpp:62, families/zzbs.hpp:56, families/zzbo.hpp:64); zzgh uses exchange sod
   34200 <= s < 53820 and t < 14220 (families/zzgh.hpp:30); zzxc has no gate at all (families/zzie.hpp:69).
3. Decay cutoff at 20 half-lives: pm_ema push g > 20.0 (families/decoded.hpp:53) and zzbt decayed g > 20.0
   (families/zzbt.hpp:33) vs read-out r >= 20.0 (families/outs.hpp:161). zzbt's decayed() also lacks the dt <= 0 guard of
   families/outs.hpp:159.
4. ln 2: pm_ln2 = 0.6931472 (state.hpp:29) everywhere; the full-precision literal appears only in probe form 6
   (families/outs.hpp:168).
5. Quote validity: >= 1e-10 in outs::mid_of (families/outs.hpp:294), zzal (families/zzal.hpp:38), zzbs
   (families/zzbs.hpp:69), zzef (families/zzef.hpp:48); but decoded::px_of uses NaN tests only, no epsilon
   (families/decoded.hpp:157); zzhj table validity uses > 1e-10 (families/decoded.hpp:172). Crossed-quote handling also
   differs: zzef -> NaN (zzef.hpp:48), zzbs -> rec+0x58 (zzbs.hpp:70), outs::mid_of -> plain mid (outs.hpp:295), decoded
   -> ask (decoded.hpp:158-159).
6. Small-number thresholds: 1e-10 (Ema sum snap, families/decoded.hpp:56) vs 1e-5 (zzht zero-sum test
   families/outs.hpp:56; zzef touch / D tests families/zzef.hpp:54, 62).
7. Book sentinel prices: zzal skips ask == 1e-6 and bid == 1e6 (families/zzal.hpp:43, 49); zzhk skips ask == 1e-6 or
   qty 0 and has no bid sentinel (families/zzhk.hpp:77, 80-84).
8. Trading clock <-> second of day, four hand-written maps with different lunch handling: zzbo clock2
   (families/zzbo.hpp:33-36, 7200 over lunch), zzfb elapsed (families/zzfb_out.hpp:79-81, 7200 over lunch, boundaries
   41400 / 46800), zzhj tclock (families/zzhj.hpp:16, no freeze), outs::rec20_clk (families/outs.hpp:321, no freeze,
   split at 46800); inverse maps zzag wall (families/zzag.hpp:61, +5400 past 7200) and zzie lso
   (families/zzie.hpp:112).
9. Day length: 14400.0 (sampler bin count families/zzzl.hpp:25; dump read-out families/outs.hpp:374) vs 14220.0 used both
   as the zzgh session (state.hpp:16) and as the loadCp time shift (families/decoded.hpp:72) vs 14550 (zzbd trade end,
   families/zzbd.hpp:59).
10. Imbalance code cuts: slot-7 code uses strict > on 0.6 / 0.2 / -0.2 / -0.6 (families/zzgh.hpp:80) while the day-end
    codes use gh_edges with "a value on an edge goes up" (families/zzgh.hpp:100, state.hpp:18): opposite edge rule.
11. Output clip +-10: zzfq (families/zzfq.hpp:156, min / max) and zzhi (families/zzhi.hpp:115, clamp); zzav clips +-3
    (families/outs.hpp:178).
12. Level-count mapping of lvlId differs per family: zzag 0 = moments path, < 0 = all (zzag.hpp:121); zzhi / zzie <= 0 =
    all (zzhi.hpp:182, zzie.hpp:52); zzpp 0 = cbrt(F) path, < 0 = all (zzhi.hpp:190); zzbo 0 = raw sums (zzbo.hpp:79);
    zzhk lvlId = clip, > 0 only (zzhk.hpp:54).
13. Table seek time: local second (zzal.hpp:74, zzhi.hpp:106, 143, zzie.hpp:87 for ZZXC, zzfq.hpp:146, zzdw.hpp:35) vs
    exchange second (zzie.hpp:117-118 for ZZQI thresholds).
14. Env name CRUCIBLE_ZZEG_HL has two meanings: "snap" switch (families/zzeg.hpp:19) and numeric half-life override
    (families/zzeg_pm.hpp:32).
15. Doc / code mismatch noted in passing: ZZAB.md:12 "k = round(clk / w)" vs code floor (families/zzab_pm.hpp:86);
    zzal header "tables read at the stock's latest exchange second" (zzal.hpp:4) vs code "local second" (zzal.hpp:74);
    CRUCIBLE_DECAY_T comment lists "max" but code implements "floor1" (families/outs.hpp:138, 145).


- Session window, morning end: outs::in_window uses <= 41550 inclusive (outs.hpp:298) while outs::ring_gate uses < 41550 exclusive on floor(tod) (outs.hpp:319); zzjx freeze uses its own s >= 34200 && s < 53820 minus (41400, 46800) (zzjx.hpp:186); zzqf uses 34199.99999 .. 54150 with lunch included (zzqf.hpp:208).
- Session start: 34199.99999 (outs.hpp:298, zzqf.hpp:208) vs 34200 exact (zzjx.hpp:186, zzjb.hpp:15, zzso.hpp ac_grid starts 34260 / 34500).
- Afternoon end: 54150 (outs.hpp:298, zzqf.hpp:208) vs 53820 = 14:57 (zzjx.hpp:186, zzxo.hpp:16 grid, state.hpp:16 session 14220 used by zzjb.hpp:17) vs 54000 (ac_grid end zzso.hpp:34) vs rc("window.t_max") (zzor.hpp:32).
- Trading-clock conversion written four ways: zzjb.hpp:15 (sod < 41400 ? sod - 34200 : sod - 46800 + 7200, no lunch clamp); zzqf.hpp:202 (s <= 41400, lunch clamped to 7200); outs.hpp:321 rec20_clk (split at 46800, s - 39600; a lunch stamp gives > 7200); zzyj.hpp:86 wall() inverse (x <= 7200 ? x : x + 5400).
- Lunch bounds: (41400, 46800) open interval in zzjx.hpp:186 and zzqf.hpp:209; (41400, 46799.99999) in zzyj.hpp:37.
- Quote validity epsilon: 1e-10 (zzqf.hpp:223-224, zzwa.hpp:71, zzzl.hpp:85, outs.hpp:294) vs "> 0" tests (zzjx.hpp:171, zzsa_pm.hpp:68, zzxu_pm.hpp:51, zzuc.hpp:85) vs 1e-6 sentinel px != 1e-6 (zzso.hpp:89-90) vs level validity 1e-6 < px < 1e6 (zzri.hpp:38, zzwa.hpp:97, 100).
- Price-match epsilon: 1e-5 (zzpz.hpp:71, zzyg.hpp:72 "K 176b00", zzlf.hpp:106) vs 1e-9 (zzoe.hpp:45).
- Upper sanity bound: 1e20 (zzjx.hpp:27, zzuc.hpp:125) vs 1e6 (zzri.hpp:38, zzwa.hpp:97).
- Pre-open gate: t > 0 in most families vs t >= 0 in zzor.hpp:33, 54; zzxt.hpp:84, 106; zzxu_pm.hpp:49; zzzl.hpp:83, 122 (zzxt's header says "t <= 0 -> 0", code tests t >= 0).
- "Non-finite -> 0" written as DBL_MAX compare 1.7976931348623157e308 (zzko.hpp:54, zzpz.hpp:88, zzwj.hpp:118, zzyg.hpp:95) vs std::isfinite (zzro.hpp:58, zzlf.hpp:145, zzxt.hpp:141).
- Running mean form: mean += (x - mean) / n (zzor.hpp:35, zzro.hpp:53) vs mean = mean (1 - a) + x a (zzxt.hpp:93, "bit-equal") vs sum / n (zzyj.hpp:44) -- three forms for what the comments call the same PM running stats ("as ZZOR", "as ZZXT's").
- ZZMH scale k default 2.0 appears twice: zzxu_pm.hpp:91 and rules.hpp:97 (same value, two sites); ZZMH hl 10 appears as rule literal (zzmh.hpp:12) and as default (zzxu_pm.hpp:94).
- Half-life defaults duplicated between rule path and pm path: zzpk 300 (zzpk.hpp:12) vs rc("zzpk.hl") with no default (zzpk_pm.hpp:60); zzvx 30 (zzvx.hpp:13-18) vs default 30.0 (zzvx_pm.hpp:25); zzxu 300 (zzxu.hpp:24-26) vs default 300.0 (zzxu_pm.hpp:20); band multiplier 3.0 (zzxu.hpp:15) vs tm default 3.0 (zzxu_pm.hpp:17).
- lsq / lq quantile map duplicated verbatim in zzoe.hpp:33, zzso.hpp:81, zzwf.hpp:38 (same literals; three sites).
- Bin-count literal 14400 in zzjx.hpp:149, zzxo.hpp:37, zzzl.hpp:25 (same), with zzxo.hpp:32 also carrying a hard 1440 initial size.


1. Morning snapshot-window end, inclusive vs exclusive: rules.hpp:173 `lsod <= 41550` (also families/outs.hpp:298, zzbd.hpp:55, zzfb_out.hpp:84) vs families/outs.hpp:319 `tod < 41550`.
2. Session end on the EXCHANGE clock, 53820 (14:57:00) vs 54000 (15:00:00) vs no end: rules.hpp:166 / 185 / 218 / 225 / 245 use `s < 53820`; rules.hpp:234 uses `s < 54000` (variant); rules.hpp:165 (hm) and rules.hpp:242 (st.vol / st.amt) have no end.
3. Session start literal: rule-path snapshot gate `34199.99999` on local sod (rules.hpp:173) vs `34200` on exchange s everywhere else in rules.hpp (165, 166, 185, 218, 225, 234, 242) and vs the AOS gate `34200 <= lsod` on LOCAL sod (runner.hpp:1169). Afternoon likewise `46799.99999` (rules.hpp:173) vs `46800` (runner.hpp:1169).
4. Afternoon end on LOCAL sod: snapshot gate 54150 (rules.hpp:173; ring_export.cpp:193 --stop) vs AOS gate 53820 inclusive (runner.hpp:1169) vs trading-clock variant `t < 14220` (rules.hpp:238, exclusive, = 14:57:00).
5. Morning end on LOCAL sod: snapshot gate 41550 (rules.hpp:173) vs AOS gate 41400 inclusive (runner.hpp:1169).
6. Lunch break bounds: runner.hpp:1208 `s > 41400 && s < 46800` (exchange) vs families/zzyj.hpp:37 `ev_lsod > 41400.0 && ev_lsod < 46799.99999` (local) vs hob.hpp:482 `s < 41400` exclusive.
7. Market SELL price: the comment says PM's constant is 1e-6 (0x176490) but the book stores 1 tick = 1e-4 yuan (hob.hpp:275, hob_flat.hpp:691); the pre_state skip tests `yuan(px) != 1e-6` (hob.hpp:225-227, hob_flat.hpp:632), which no stored level can equal (and the buy market price 1e6 is not skipped though the comment says "levels priced exactly at the market-order prices skipped").
8. "Zero" epsilons: Ema sum snap 1e-10 (state.hpp:43, families/decoded.hpp:56) vs book remaining-qty 1e-9 (hob.hpp:279 etc.) vs price-match 1e-9 (hob.hpp:232) vs ex-rights ratio 1e-6 (runner.hpp:991); quote validity elsewhere is `>= 1e-10` (families) while the rule path uses `> 0` (rules.hpp:153-158).
9. Two Ema implementations: state.hpp:31-47 `ema` (first push d = 1.0, NaN x skipped) vs families/decoded.hpp:42-60 `pm_ema` (first push d = 0.0, NaN `now` also skipped, NaN-t restart rule). Same constants (20, 0.6931472, 1e-10), different first-push literal (no numeric effect while s = w = 0).
10. Trading-day length 14220: `session` constant (state.hpp:16) vs the bare literal 14220.0 (runner.hpp:1113) vs zzhj's last sample 14190.0 (state.hpp:25).
11. zzmh.s: rule path defaults to 2.0 when absent (rules.hpp:97) vs families/zzxu_pm.hpp:93 reading `rc("zzmh.s")` (check there for whether the same default is applied).
12. Trading clock function duplicated: rules.hpp:23 `tc` and ring_export.cpp:143 `tc` (identical literals today; two copies).
13. Row window end 53820 exclusive (runner.hpp:739 "PM's alpha window ends 14:56:59") vs default-off end-of-day L3 cut "about 14:57:00 local" SH / "about 15:00:00" SZ (runner.hpp:1145-1148): PM_QUIRKS #26 behaviour exists only behind CRUCIBLE_END_SH / _SZ.
