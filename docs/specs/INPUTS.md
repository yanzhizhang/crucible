# Data inputs per class (what the engine needs and where it comes from)

Paths are relative to the prod mirror root `<prod>` (97: `/work/pmrun/<D>/prodfiles`, or a shifted mirror, see
docs/PM_RUNTIME_RUN.md); `{D}` = the replayed trading day, `<D-1>` = the latest folder before D. The engine reads every
input below (sod.py / run_cpp.py / the family). What each term reads from a file, next to PM's own read:
STARTUP_READS.md. How each table is made: STATIC_INPUTS.md.
Sources of statics: 224 prodfiles and, read-only, 2.23's prod tree (PM's working host). CED inputs may have been converted
by PM: use PM's copies as opened. Any NEW copy from 224 or 2.23 needs the user's own yes in the relay session.

## Shared, every day
| input | source | used by |
|---|---|---|
| L2 snapshots (price, best levels, 10-level depth, cumulative volume / amount, high / low / open / pre-close) | DataYes shm ring `datayes_shares_buffer` (MarketData 568 B), ring_export -> events.bin + levels.bin (CRULV002). 97: /mnt/huge, holds the latest day only | all snapshot families |
| L3 orders / trades / SZ cancels (order numbers, side, qty, price) | DataYes ring `datayes_shares_order_transaction_buffer` (120 B); rolls daily | book (hob, rule in BOOK.md), all order / trade families |
| index snapshots 399300.SZ (level), index amounts 399300.SZ / 399905.SZ / 000300.SH | same ring, event kind 4; keyed by Wind code (code + market); lake rebuilds take --index with Wind codes, SH from tick/XSHG/sse_ua3113 | ZZZL, ZZFB |
| runtime constants (half-lives, windows, lists flattened `<term>.<key>.<i>`) | private `runtime_consts.tsv` + `flatten_lists.py` from the exec cfg (PM_RUNTIME_RUN.md) | all |
| yesterday's carried state | PM `.jz`: sod/p1_intrading_dcp/<D>.jz = end of D-1; run_cpp `--prev` | every family with state (load rules below) |
| prior days' snapshot high / low (zzeg.c) | lake merged snapshot partitions -> chan.bin, only when run_cpp gets `--lake` (or `--chan-hist`); 97: /work/tickaudit_lake | ZZEG, ZZEG2. Every run must pass --lake (without it: 0 channel rows) |

Clock: PM's record time is the LOCAL RECEIVE time, MD timestamp_s + timestamp_ns (rec+0x18) and the OT record's
localtime, not exchange_time or update_time. Check: PM's dumped Ema .t (28 snapshot keys; trade keys zzqj.r.t,
zzbd.*EmaT.t) equals the last in-window MD record's timestamp (trade keys: the last trade's localtime) to 1e-6; the
exchange clocks are whole seconds and differ.

Post-close snapshots: the XTP lake carries SZ and SH snapshots after the close, one per stock per minute until 15:40, with
unchanged prices. The engine cuts at its stop; lake_rings (rings and --stream) feeds them to PM unless --until is given.
Terms with a session window (ZZUP slot 5: tod window ending 15:02:30) ignore them; a chain that seeds a day from PM's own
end-of-day dump should pass --until 150230 so no unwindowed term carries them.

## Day-level keys: no reset in PM's code, cleared by the upstream job

Nothing in PM's code resets day-level state at a day change:
- The policy's OnSwitchTradingDay / OnEndTradingDay (policy vtable 1b57c8 +0x78 / +0x80) are the shared empty stub 0x8c440.
  qtapi's PolicyThreadProc handles message 500 (IPolicy::SwitchTradingDay) by writing IGlobal::g_TradingDay, calling
  SwitchTradingDayToTraders and then that stub.
- g_TradingDay is set only by an account login (policyserver CPolicyServer::Load -> CAcctCenter::Load; the BTE mock account
  writes strftime(localtime(time()))). policyserver.xml has no account, hence "[ERR] Failed to initialize trading day! []";
  libCtePolicyBTE never reads g_TradingDay (it fills YYYYMMDD in paths from cfg "date").
- The policy's time / localtime / strftime / clock_gettime calls are quill logging.

So a PM run seeded with a .jz carries the seed's day-level keys (checked on replays, 300 of 300 stocks each):
zzqj.v / tpv and zzvm.c.v / tpv = seed + today; zzpk / zzvx / zzxu high and zzmh.hm = max(seed, today), their lows =
min(seed, today); zzpk.open = the seed's; zzeg.c.high / low = max / min(seed, today's traded high / low); zzfb.c5 = the
seed's bins unchanged (a replay never writes c5).

224's end-of-day .jz (written by the upstream evening job, PM_DAILY_PIPELINE.md S9) holds today-only values. The job runs
seeded, with these 14 keys cleared at its start:

    zzqj.v, zzqj.tpv, zzvm.c.v, zzvm.c.tpv, zzpk.high, zzpk.low, zzpk.open, zzvx.high, zzvx.low, zzxu.high, zzxu.low,
    zzmh.hm, zzeg.c.high, zzeg.c.low

Evidence: a PM replay of 1203 whose seed has those keys set to 0 (a missing key hangs a family ctor) ends with every one
of them equal to 224's end-of-1203 value on 1.0000 of stocks, and the sums fed by them (zzxu.a.sum, zzmh.r.sum,
zzvx.trEmaO / trDEmaO.sum) agree to the level of the other Emas (1e-6 .. 1e-5); the seeded Emas agree either way.
Open: zzbd.drSumS / drSumT (neither today-only nor seed + today). zzfb.c5 in 224's file is one day behind
(../STATUS.md, state grade).

By the code a live morning run loads the .jz with this binary and so carries D-1's day totals, as a replay does; no live
alpha confirms or refutes it (clearing the day keys does not explain the gap to 224's sig alpha, PM_DAILY_PIPELINE.md S11).

The engine carries the same way (runner.hpp, at seeding): volume / amount start from the seed's zzvm.c.v / tpv (zzqj.v /
tpv for the zzqj variants), the session high from zzmh.hm; zzpk, zzxu and zzvx load their own high / low / open; zzeg's
channel starts from the seed's zzeg.c.high / low (in place of chan.bin when the seed has them); zzvm's term loads its
cumulative pair and VWAP Ema. The shared trade high / low stay today-only (zzba's range reads them and is today's in PM).
`CRUCIBLE_DAY_RESET=1` skips the carry, for grading the engine's state against 224's .jz only.

## Ema carry (every <name>.sum / .wgt / .t of the seed)

Read from PM replays cut at 09:15 .. 10:00 with dumpCp (research/pm_daily/cut_day.sh + cut_ema.py; 300 stocks, 28 Emas):
- At load, before any push: t = t_saved - 14220.0 exactly, sum and wgt verbatim.
- The update keeps t = max(t_last, clock) (0x1329d0), so until the session clock passes the loaded t there is no decay:
  wgt grows by whole pushes. Saved t is the clock of the last push (about 15:01:30..15:02:30 for snapshot Emas,
  15:00:01..15:00:10 for trade Emas), so decay starts near 09:35 / 09:33.
- 14220 is PM's trading-day length, 7200 (09:30-11:30) + 7020 (13:00-14:57, before the closing call): .rodata 0x17bd98,
  read at 0x133bd2 by a bin-grid init 0x133bc0(this, n) (bins = (int)(14220.0 / n)). The rebase maps yesterday's 14:57
  onto today's 09:30, so an Ema's clock runs on across days without an overnight gap. The loader's own subtraction site
  is not read.
- The decoded families' own Emas load the same way (families/decoded.hpp seed_emas): zzhj.p, zztx.r, zzeb.p, zzeb.r,
  zzui.r, zzcb.r. zzui also carries its Kaufman level zzui.k; its sample window starts empty and zzui.r takes a push only
  once the window is full (none before 09:31). zzui.r.0..9 in the dump is the day's price grid (families/zzui.hpp).
- On an ex-rights day the price-like keys are rescaled at load: EX_RIGHTS.md.

## Graded days: the rings PM's capture run read = the rings the events are exported from

The engine's events of a day must come from the same rings the PM run that made that day's capture read; events from
another copy of the day do not line up with the capture (155 columns collapse). Two kinds of rings (dc_day.sh): `lake` =
rebuilt by lake_rings.py from the tick lake; `live` = a copy of 97's datayes shm rings with the descriptors repointed.
Which kind each graded day uses: ../STATUS.md ("source").
How to tell which copy a saved events file came from: re-export each candidate with the same sids / stop and compare the
byte size first, then the fields.
An order / trade record's exchange second carries PM's epoch rounding (ring_export `hms_epoch`); events exported without
it give 1-ulp misses on every family pushed on the exchange clock.

## Start-of-day tables / constants
| class | input | source path |
|---|---|---|
| ZZPE a..e | STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD | `CEDxr4d/sod/barra/{D}_exp.nc` |
| ZZEL a / b | msr / SRisk | `hstats/sod/HS300/ZZDS/{D}/samplerS.nc` / `CEDxr4d/sod/barra/{D}_stats.nc` |
| ZZOP h / i / j | ab / a / b (I = 0) | `hstats/sod/HS300/ZZSQ/{D}/samplerS.nc` |
| ZZZL | PBeta | `CEDxr4d/sod/barra/{D}_stats.nc` |
| ZZZL | ret_adj (D and p1..p3) | `CEDxr4d/daily/{D}_SOD.nc`, `CEDxr4d/daily/p{1..3}/{D}_SOD.nc` |
| ZZZL | open / close of D-1..D-3 | `CEDxr4d/daily/p{1..3}/{D}_EOD.nc` |
| ZZZL | minute midPriceLastValid lags 1..3 | `1min_src/p{1..3}/{D}.nc` |
| ZZZL | index open / close, minute lastTradePrice (10399300) | `CEDxr4d/index/daily_eod/p{1..3}/{D}.nc`, `index/1min_src/p{1..3}/{D}.nc` |
| ZZJA | H = mean over p1..p{prevDays} of 1min_src dollarVolumeTotal; S = mean CEDxr4d daily EOD tot | `1min_src/p{k}/{D}.nc`, `CEDxr4d/daily/p{k}/{D}_EOD.nc` |
| ZZWA | freeshare | `CEDxr4d/daily/{D}_SOD.nc` |
| ZZWA | aq / bq / bn / an; n | `hstats/sod/HS300/ZZWA/{D}/samplerS.nc`; `.../ZZMS/{D}/samplerS.nc` |
| ZZAL | an / bn / da / db; mb | `.../ZZAL/{D}/samplerS.nc`; ZZDS samplerS |
| ZZHI / ZZPP | ZZVC / ZZQI fields | `.../ZZVC/{D}/samplerS.nc`, `.../ZZQI/{D}/samplerS.nc` |
| ZZYJ / ZZLK / ZZXT | ZZUG daily cube | `.../ZZUG/{D}/samplerSS.nc` |
| ZZUC | ab a b cd c d | `.../ZZUG/{D}/samplerS.nc` |
| ZZXC | q / n | `.../ZZXC/{D}/samplerS.nc` |
| ZZDW | n | `.../ZZHL/{D}/samplerS.nc` |
| ZZTS | q | `.../ZZTS/{D}/samplerS.nc` |
| ZZQO | q | `.../ZZQO/{D}/samplerS.nc` |
| ZZFQ | qab qa qb nab na nb (+ day means) | `.../ZZGW/{D}/samplerS.nc` |
| ZZQF (int jumpval) | h | ZZDS samplerS |
| ZZSO / ZZOE / ZZLF | as.q* / bs.q* per 48 bins | `hstats/HS300/ZZAC/<D-1>/samplerR.parquet` |
| ZZSO / ZZLF | vr (first row) | the DAILY `hstats/HS300/ZZDS/<D-1>/sampler.nc`, not samplerS |
| ZZWF | as / ps / ab / pb q50..q98 per stock | `hstats/HS300/ZZCR/<D-1>/samplerR.parquet` |
| ZZEF, ZZEU, ZZYG | list cfg (lvlIdxList, btsList, hls) | private tsv (flattened) |

## Inputs PM takes from its own code, not from a file
- ZZWJ lookbacks and ZZPZ lags / half-lives: rodata defaults (cfg holds name / type only); the engine has them in its
  private constants (PARAMS.md).
- ZZSA: a = (H[k] - r) / r, b = (L[k] - r) / r, r = Ema of last; the references ride in the carried state.
- ZZQF2 q.forOut (a string list): the engine reads no strings.
Open items per family: the family's spec (ZZ*.md) and ../STATUS.md.
