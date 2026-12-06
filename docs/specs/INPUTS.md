# Data inputs per class (what the engine needs, where it comes from, whether it is read yet)

Paths are relative to the prod mirror root `<prod>` (97: `/work/pmrun/<D>/prodfiles` or `prodfiles_shift`); `{D}` = the
replayed trading day, `<D-1>` = the latest folder before D. "Engine" = the engine reads it today (sod.py / run_cpp.py /
the family). "On 97" is filled by the relay from a listing of the mirror (names / shapes only, never values).
Any NEW copy from 224 or 2.23 needs the user's own yes in the relay session.

## Shared, every day
| input | source | used by | engine | on 97 |
|---|---|---|---|---|
| L2 snapshots (price, best levels, 10-level depth, cumulative volume / amount, high / low / open / pre-close) | DataYes shm ring `datayes_shares_buffer` (MarketData 568 B), ring_export -> events.bin + levels.bin (CRULV002) | all snapshot families | yes || yes (/mnt/huge, 19 GB; holds the latest day only -- rolls) |
| L3 orders / trades / SZ cancels (order numbers, side, qty, price) | DataYes ring `datayes_shares_order_transaction_buffer` (120 B) | book (hob, rule in BOOK.md), all order / trade families | yes || yes (/mnt/huge, 129 GB; rolls daily) |
| index snapshots 399300.SZ (level), index amounts 399300.SZ / 399905.SZ / 000300.SH | same ring, event kind 4; keyed by Wind code (code + market, bea2f8d); lake rebuilds take --index with Wind codes, SH from tick/XSHG/sse_ua3113 (2f0f9ba, units verified on 1203) | ZZZL, ZZFB | yes || yes (raw ring; lake rings since 2f0f9ba) |
| runtime constants (half-lives, windows, lists flattened `<term>.<key>.<i>`) | private `runtime_consts.tsv` + `flatten_lists.py` from `/work/exec/cfg.json` | all | yes | yes |
| yesterday's carried state | PM `.jz`: sod/p1_intrading_dcp/<D>.jz = end of D-1 (PM_DAILY_PIPELINE.md); via `--prev` | ZZXU (seeded), ZZGH, ZZXO (seeded); ZZMH (NOT seeded: .t rebase rule open) | partial || yes: prodfiles 20261130.jz, prodfiles_shift 20261201.jz |
| prior days' snapshot high / low (zzeg.c) | lake merged sse_tick / XSHE partitions -> chan.bin, only when run_cpp gets `--lake` (or `--chan-hist`) | ZZEG | yes || yes: /work/tickaudit_lake (63 days from 20260901); every run must pass --lake (1203 without it: 0 channel rows) |

Clock: PM's record time is the LOCAL RECEIVE time, MD timestamp_s + timestamp_ns (rec+0x18) and the OT record's localtime, not
exchange_time or update_time. Check: 1204 real rings, PM's dumped Ema .t (zzba.p.t, zzab2.r.t ... 28 keys; zzqj.r.t, zzbd.*EmaT.t)
equals the last in-window MD record's timestamp_s + ns (trade keys: the last trade's localtime) to 1e-6 on 000001 / 000002 / 300750 /
600000 / 600036; the exchange clocks are whole seconds and differ.

Day-level keys carry across days in every PM replay. In a replay (dc_day, cp1204: real 1204 rings) PM's dumped day-level keys keep
yesterday's value: zzqj.v / tpv and zzvm.c.v / tpv = seed + today; zzpk / zzvx / zzxu high, zzmh.hm = max(seed, today); their lows =
min(seed, today); zzpk.open = the seed's; zzfb.c5 = the seed's bins unchanged (1.000 of 300 stocks each). zzeg.c.high = max(seed,
today's traded high) on 1.000, zzeg.c.low = min(seed, today's traded low) on .997 (1203 replay, today = datayes tick-layer trades;
/tmp/zz/eg.py on 97); 224's end-of-1203 zzeg.c is neither (high == max(seed, today) .763, == today .237; sid 1: seed 12.47, today
12.20, 224 12.32): the upstream job rebuilds the channel.
The end-of-day .jz on 224 (p1_intrading_dcp/<D>.jz, written ~19:30 by the upstream job, PM_DAILY_PIPELINE S9) shows day-level
keys of D only (its end-of-1203 zzqj.v equals the engine's today-only 1203 volume).
Nothing in PM's code resets them at a day change:
- The policy's OnSwitchTradingDay / OnEndTradingDay (policy vtable 1b57c8 +0x78 / +0x80) are the shared empty stub 0x8c440.
  qtapi's PolicyThreadProc handles message 500 (IPolicy::SwitchTradingDay) by writing IGlobal::g_TradingDay, calling
  SwitchTradingDayToTraders and then that stub.
- g_TradingDay is set only by an account login (policyserver CPolicyServer::Load -> CAcctCenter::Load; the BTE mock account
  writes strftime(localtime(time()))). policyserver.xml has no account, hence "[ERR] Failed to initialize trading day! []";
  libCtePolicyBTE never reads g_TradingDay (it fills YYYYMMDD in paths from cfg "date").
- The policy's time / localtime / strftime / clock_gettime calls are quill logging (file names, timestamps, rdtsc calibration).
So the reset in 224's .jz comes from how the upstream job runs: seeded, with day-level keys cleared at its start (not unseeded).
Evidence, 1203 (PM replay dc/20261203 on lake rings, seed = 224's end-of-1202, dumpCp on; vs 224's end-of-1203; /tmp/dc/q30 on 97):
- seeded state agrees: Ema .t keys .9733 exact, Ema sum / wgt of zzab2 / zzba / zzeb / zzcb / zzbd.p,rEmaS / zztx / zzui med rel
  1e-7 .. 3e-5; zzfb.c3, zzhj.c, zzjb.c, zzui.k / er exact 1.0000.
- additive day keys are exactly today-only: 224's zzqj.v / tpv and zzvm.c.v / tpv == replay - seed on 300 / 300 stocks (1e-6).
- extremes / opens are today's: zzpk / zzvx / zzxu high (replay == 224 .42, replay == seed .62) and low (.57 / .48),
  zzmh.hm (.43 / .61), zzpk.open (.03 / .997), zzfb.c5 bins (0 / 1.000: the replay never writes them), zzeg.c.high (.76 / .85).
- not yet explained, large gaps on every stock: zzbd.drSumS / drSumT (med rel .41 / .34), zzvx.trDEmaO / trEmaO.sum (.27),
  zzxu.a.sum (.27), zzmh.r.sum (.37); their wgt keys agree to 1e-5.
Test (zeroed-seed replays, dc/<D>strip, /tmp/sr on 97): PM hangs in a family ctor when day keys are missing from the seed, so
they are set to 0. Seed = the day's seed with zzqj.v / tpv, zzvm.c.v / tpv, zz{pk,vx,xu}.high / low, zzpk.open, zzmh.hm,
zzeg.c.high / low, zzbd.drSumS / T and zzfb.c5.# = 0. 1203 end state vs 224's end-of-1203:
- every zeroed day key except drSum and c5 equal on 1.0000 of stocks;
- the sums fed by them now agree to the lake-ring level of the other Emas: zzxu.a.sum med rel .27 -> 2.3e-6, zzmh.r.sum .37 ->
  1.1e-6, zzvx.trEmaO / trDEmaO.sum .27 -> 1.4e-5;
- zzbd.drSumS / T still apart (med rel .30 / .54): neither today-only nor seed + today;
- zzfb.c5 stays as seeded (here 0): the replay never writes c5, while 224's file holds today's bins.
So the day-key list (the job's clearing rule) is: zzqj.v, zzqj.tpv, zzvm.c.v, zzvm.c.tpv, zzpk.high, zzpk.low, zzpk.open,
zzvx.high, zzvx.low, zzxu.high, zzxu.low, zzmh.hm, zzeg.c.high, zzeg.c.low. drSum and c5 are open.
1204 alpha vs 224's sig alpha (PIPELINE S10): zeroed-seed replay exact 0, corr .868 (09:30-10:00 .63); carry replay
exact 0, corr .885 (.72). Clearing the day keys does not explain the sig alpha.
1202 live (224 sig/20261201, stale cfg date, PIPELINE S3) vs the shifted-mirror lake replay seeded with 224's end-of-1130
(/work/pmrun/20261202/exec_lake): carry exact 0, corr .683 (09:30-10:00 .31); the same run with the 14 day keys zeroed
(dc/20261202zero) exact 0, corr .673 (.27), lower in every half hour; zeroed vs carry corr .981. On both live days 97 can
replay (1202, 1204) the zeroed seed is further from live than the carry seed, and both are far off, so another input
dominates the gap. No 15:10 live day with a matching seed is left (224 sig/20261130 is now 1175 B; seeds start at 1125).
A live morning run loads that .jz with this binary, which has no start-of-day reset, so by the code live day D carries D-1's
day totals as a replay seeded with the same .jz does; no live alpha on 97 confirms or refutes it. The clearing seen in 224's
.jz happens inside the upstream job. The engine carries the same way (main.cpp, at seeding): volume / amount start from the
seed's zzvm.c.v / tpv (zzqj.v / tpv for the zzqj variants), the session high from zzmh.hm; zzpk and zzxu load their own
high / low / open in their families. The shared trade high / low stay today-only (zzba's range reads them and is today's
in PM); zzeg's channel starts from the seed's zzeg.c.high / low (in place of chan.bin when the seed has them); zzvm's term
loads its cumulative pair and VWAP Ema (outs.hpp). zzvx's own carried high / low are not carried yet.
CRUCIBLE_DAY_RESET=1 skips the carry, for grading the engine's state against 224's .jz only.

Ema carry (every <name>.sum / .wgt / .t of the seed; PM replays of 1204 on its rings cut at 09:15, 09:30:03, 09:30:30, 09:31,
09:35, 09:45, 10:00, seed = 224's sod/20261204.jz, dumpCp; research/pm_daily/cut_day.sh + cut_ema.py, 300 stocks, all 28 Emas):
- at load, before any push (09:15 cut): t = t_saved - 14220.0 exactly, sum and wgt verbatim, on 300 / 300 stocks per Ema.
- the update keeps t = max(t_last, clock) (0x1329d0), so until the session clock passes the loaded t there is no decay: wgt grows
  by whole pushes on 1.000 of stocks (snapshot Emas 1 / 10 / 20 pushes by 09:30:03 / 09:30:30 / 09:31, none before 09:30;
  trade Emas zzba, zzbd.*T, zzqj, zztx, zzvm.c.re 8..24 by 09:30:03). Saved t is the clock of the last push (15:01:30..15:02:30
  for snapshot Emas, 15:00:01..15:00:10 for trade Emas), so decay starts near 09:35:10 / 09:33:04. zzui.r is not pushed before 09:31.
- the decoded families' own Emas load the same way (families/decoded.hpp seed_emas): zzhj.p, zztx.r, zzeb.p, zzeb.r, zzui.r,
  zzcb.r. zzui also carries its Kaufman level zzui.k (== seed on 300 / 300 at 09:30:03); its sample window starts empty and
  zzui.r takes a push only once it is full (hence none before 09:31). (zzui.r.0..9 in the dump is the day's price grid,
  families/zzui.hpp, all 0 at 09:30:03.) Cut grades on 1204 (cut_engine.sh, 300 stocks): these Emas' sum / wgt / t exact at 09:30:03 and 09:31.
- 14220 is PM's trading-day length, 7200 (09:30-11:30) + 7020 (13:00-14:57, before the closing call): .rodata 0x17bd98, read
  at 0x133bd2 by a bin-grid init 0x133bc0(this, n) (bins = (int)(14220.0 / n)). The rebase maps yesterday's 14:57 onto
  today's 09:30, so an Ema's clock runs on across days without an overnight gap. The loader's own subtraction site is not read.

## Graded days: the rings PM's capture run read = the rings the events are exported from
The engine's events of a day must come from the same rings the PM run that made that day's capture read; events from
another copy of the day do not line up with the capture (1203 from the raw ring copy: 155 columns collapse).
| day | PM's capture run read | engine events |
|---|---|---|
| 20261203 | `/work/pmrun/20261203/lake_rings` (dc_day lake mode; rebuilt by lake_rings.py: 300 sids + the index 399300.SZ / 399905.SZ, no 000300.SH amount records) | ring_export from the same lake_rings |
| 20261204 | `/work/pmrun/dc/20261204/rings` (dc_day live mode; a copy of 97's datayes shm rings with the descriptors repointed) | ring_export from the same rings |
How to tell which copy a saved events file came from: re-export each candidate with the same sids / stop and compare the
byte size first, then the fields (1203: lake_rings gives the saved size; every field equal except the index market in
f[3] of the kind-4 amount records, which the exporter only writes since bea2f8d).
An order / trade record's exchange second carries PM's epoch rounding since 133e337 (ring_export `hms_epoch`); events
exported before that give 1-ulp misses on every family pushed on the exchange clock.

## Start-of-day tables / constants
| class | input | source path | engine | on 97 |
|---|---|---|---|---|
| ZZPE a..e | STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD | `CEDxr4d/sod/barra/{D}_exp.nc` | yes || yes (shift: 1201, 1202 _cov/_exp/_fret/_stats) |
| ZZEL a / b | msr / SRisk | `hstats/sod/HS300/ZZDS/{D}/samplerS.nc` / `CEDxr4d/sod/barra/{D}_stats.nc` | yes || yes (ZZDS 1130 / 1201 / 1202; shift 1201 / 1202) |
| ZZOP h / i / j | ab / a / b (I = 0) | `hstats/sod/HS300/ZZSQ/{D}/samplerS.nc` | yes (exact) | yes |
| ZZZL | PBeta | `CEDxr4d/sod/barra/{D}_stats.nc` | yes || yes (sod/barra _stats present) |
| ZZZL | ret_adj (D and p1..p3) | `CEDxr4d/daily/{D}_SOD.nc`, `CEDxr4d/daily/p{1..3}/{D}_SOD.nc` | yes | yes |
| ZZZL | open / close of D-1..D-3 | `CEDxr4d/daily/p{1..3}/{D}_EOD.nc` | yes | yes |
| ZZZL | minute midPriceLastValid lags 1..3 | `1min_src/p{1..3}/{D}.nc` | yes | yes |
| ZZZL | index open / close, minute lastTradePrice (10399300) | `CEDxr4d/index/daily_eod/p{1..3}/{D}.nc`, `index/1min_src/p{1..3}/{D}.nc` | yes | yes |
| ZZWA | freeshare | `CEDxr4d/daily/{D}_SOD.nc` | yes || yes (shift: 1201 / 1202 _SOD / _EOD / _EOD_R / _idx_EOD) |
| ZZWA | aq / bq / bn / an; n | `hstats/sod/HS300/ZZWA/{D}/samplerS.nc`; `.../ZZMS/{D}/samplerS.nc` | yes || yes (shift 1201 / 1202; prodfiles 1130 / 1201) |
| ZZAL | an / bn / da / db; mb | `.../ZZAL/{D}/samplerS.nc`; ZZDS | yes || yes (same day set) |
| ZZHI / ZZPP | ZZVC / ZZQI fields | `.../ZZVC/{D}/samplerS.nc`, `.../ZZQI/{D}/samplerS.nc` | yes || yes (same day set) |
| ZZYJ / ZZLK (ZZXT) | ZZUG daily cube | `.../ZZUG/{D}/samplerSS.nc` | yes || yes (samplerSS present) |
| ZZUC | ab a b cd c d | `.../ZZUG/{D}/samplerS.nc` | yes || yes |
| ZZXC | q / n | `.../ZZXC/{D}/samplerS.nc` | yes || yes |
| ZZDW and others | ZZHL n, ZZMS | `.../ZZHL/{D}/samplerS.nc` | yes || yes |
| ZZTS | q | `.../ZZTS/{D}/samplerS.nc` | yes || yes |
| ZZFQ | qab qa qb nab na nb (+ day means) | `.../ZZGW/{D}/samplerS.nc` | yes | yes |
| ZZSO / ZZOE | as.q* / bs.q* per 48 bins | `hstats/HS300/ZZAC/<D-1>/samplerR.parquet` | yes | yes |
| ZZSO | vr | ZZDS samplerS | yes || yes |
| ZZWF | as / ps / ab / pb q50..q98 per stock | `hstats/HS300/ZZCR/<D-1>/samplerR.parquet` | yes | yes |
| ZZEF, ZZEU, ZZYG | list cfg (lvlIdxList, btsList, hls) | private tsv (flattened) | yes (ZZYG not built) | yes |

## Inputs still unidentified (block or guess)
| class | what | status |
|---|---|---|
| ZZJA | H (multi-day cumulative profile, prevDays) | SOLVED 12-04: mean over p1..p{prevDays} of 1min_src dollarVolumeTotal; S = mean CEDxr4d daily EOD tot (629dd1d) |
| ZZWJ | lookback list (universe-keyed default) | k-scan on 97 after the slot 7 formula |
| ZZHO | band [0x158] / [0x160] (universe-keyed default) | open |
| ZZSA | day-info store values ("{}.{}.{}" checkpoint keys, adj) | shape SOLVED 12-04: a = (H[k] - r) / r, b = (L[k] - r) / r, r = Ema of last (6659261); 1203 .96-.98, misses 1 float32 ulp |
| ZZQF2 | q.forOut (string list) | engine reads no strings yet |
| ZZMH | rebase of the carried .t | open (open-clock bucket) |
| ZZYG / ZZPZ, ZZHK, ZZQO, ZZRB, ZZXT | per decode | pending decode |

## 97 listing of the 1202 mirrors (2026-12-03, names only)
- `prodfiles`: hstats/sod/HS300/* = 20261130, 20261201 (ZZDS, ZZSQ also 20261202); intraday hstats/HS300/ZZAC, ZZCR, ZZQO
  = 20261130 ONLY; CEDxr4d/daily 1130 / 1201 (+1202 partial); h/HS300/p1_intrading_dcp/20261130.jz.
- `prodfiles_shift`: every folder one day later -- sod 20261201, 20261202; intraday ZZAC / ZZCR / ZZQO = 20261201;
  20261201.jz. So "latest folder before D" = 1130 in prodfiles but 1201 in prodfiles_shift: the engine must read the
  mirror PM was run with (the capture / grade runs use prodfiles_shift? -- check which one the 1202 capture used).
- hstats intraday folders present: ZZAC ZZAL ZZCR ZZDS ZZGW ZZHL ZZMS ZZQI ZZQO ZZSQ ZZTS ZZUG ZZVC ZZWA ZZXC (only
  ZZAC / ZZCR / ZZQO carry a dated folder in the listing above; the rest as .nc per day).
- 1202 snapshots also in the tickaudit lake (XSHG sse_ua3202_stock source=datayes, cum totalVolume; no SZSE stock snapshot
  partition for 1202).
Sources of statics: 224 prodfiles and, read-only, 2.23's prod tree (PM's working host). CED inputs may have been converted by
PM: use PM's copies as opened (PM_DAILY_PIPELINE.md).

## Missing on 97 (would need a copy -- the user decides each one in the relay session)
- More than one prior day of intraday hstats (ZZAC / ZZCR / ZZQO): only one dated folder per mirror; fine for D-1 lookups.
