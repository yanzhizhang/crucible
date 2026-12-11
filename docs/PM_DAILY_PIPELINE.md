# PM's daily pipeline: static files + yesterday's state -> day-end alpha

One trading day D of PM's HF alpha on 224, end to end: which file enters where, which day's data it holds, what comes out,
and the evidence to keep per day. Then the static-data and market-data errors found, with owner and status.
Paths are 224's; the 97 mirror is /work/pmrun/<D>/prodfiles. No values, no credentials.
File formats: docs/PM_DATA.md. Running a replay: docs/PM_RUNTIME_RUN.md. Per-family inputs: docs/specs/INPUTS.md.

## 1. The chain

```
upstream evening job (end of D-1) ------> h/HS300/p1_intrading_dcp/<D-1>.jz   (end-of-D-1 state)
                                                   |  symlink, read at D pre-open
CED / hstats jobs (pre-open of D) ------> prodfiles: CEDxr4d/*, hstats/sod/*   (static, D-1 data under D's name)
stsfile drop (~08:45 of D) -------------> /tmp/s/stsfile/{index,ex,sid2symbol,stats/sod}   (runS only)
DataYes feed (D, 09:15 ->) -------------> shm rings datayes_shares(_order_transaction)_buffer
                                                   |
policyserver_bin + libCtePolicyBTE.so (cfg.json "date" = D)
   loadCpFile = sod/p1_intrading_dcp/<D>.jz  ->  every family's carried state
   static inputs                            ->  start-of-day tables per family
   rings                                    ->  209 features per scored snapshot -> 3 fits x 4 session LightGBM
   =>  /tmp/o/sig/<D>/alpha.parquet  (one row per scored snapshot 09:30:00 - 14:56:59, none in the lunch break)
   =>  signals to chrono / runS (tcp)  ->  runS sizes orders with stsfile stats/sod (vr, mb -> poscst)
end-of-D state  ->  p1_intrading_dcp/<D>.jz  =  sod/p1_intrading_dcp/<D+1>.jz  (THE ANSWER FOR D; written by the
                    upstream evening job, not by the live run: S9)
```

The key identity (user; md5-checked on 1202 / 1203): **the .jz loaded at the pre-open of T is day T-1's end state**. Every
pair (sod/<D>.jz, sod/<D+1>.jz) is one self-contained test of day D: seed and answer. Days need not be chained; a chain
only checks that our own dumps feed forward.

## 2. Inputs of day D

| group | file (prodfiles-relative unless absolute) | holds | read by |
|---|---|---|---|
| universe / ids | CEDxr4d/index/<D>.nc (cfg stockid_path) | the day's sid list; CED ids carry the market for indices (10399300) | exec, first open at start-up |
| universe / ids | /tmp/s/stsfile/sid2symbol/<D>.json | int sid -> bare 6-digit code, **stocks only** (no index, no BJ, no suffix) | runS |
| carried state | h/HS300/sod/p1_intrading_dcp/<D>.jz | end of D-1 (symlink to ../../p1_intrading_dcp/<D-1>.jz) | exec loadCpFile |
| risk model | CEDxr4d/sod/barra/<D>_{stats,exp}.nc (+cov, fret, rate) | D-1 barra under D's name | ZZPE, ZZEL, ZZZL |
| daily bars | CEDxr4d/daily/<D>_SOD.nc; daily/p1..p10/<D>_{SOD,EOD}.nc | the day itself; p<k> = k days back (symlinks) | ZZZL, ZZWA, ZZJA |
| minute bars | CEDxr4d/1min_src/p1..p10/<D>.nc; index/1min_src, index/daily_eod p1..p3 | prior days' minutes / index bars | ZZZL, ZZJA |
| family priors | hstats/sod/HS300/<FAM>/<D>/samplerS.nc (ZZUG: samplerSS.nc) | D-1 statistics under D's name | most families |
| intraday priors | hstats/HS300/{ZZAC,ZZCR,ZZQO}/<D-1>/samplerR.parquet | D-1 | ZZSO, ZZOE, ZZLF, ZZWF, ZZQO |
| runS statics | /tmp/s/stsfile/{index/index-<D>.xr, ex/ex-<D>.xr, stats/sod/<D>.xr} | HDF5; stats/sod gives vr, mb | runS only, not the alpha (RUN_S.md) |
| models | models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt + lgb_fn_v1_209_cte.csv | 12 boosters + feature order | exec |
| market data | shm rings (BTE_MD.xml), Wind instrument ids (600000.SH, 000001.SZ, 399300.SZ, 000300.SH) | L2 snapshots + indices; L3 orders / trades | exec (never cfg's .mp streams) |
| cfg | cfg.json (date as a STRING), runtime constants | half-lives, windows, lists | exec |

## 3. Evidence to keep per day (one line per item in the day's run record)

Scripts: research/pm_daily/{dc_day.sh, ev_day.sh, ev_ring.py, cmp_jz.py} -> /work/pmrun/dc/<D>/evidence.txt on 97
(research/pm_daily/README.md).
CED inputs (CEDxr4d) started as the user's files and PM may have converted them: always use PM's copies as opened, and
when a CED-fed family (ZZZL / ZZWA / ZZJA / ZZPE / ZZEL) disagrees, check PM's conversion before the formula.
Sources of statics / answers: 224 prodfiles and 2.23's prod tree (read-only; PM's working host, it also holds
p1_intrading_dcp).

0. Code: every file of 97's research/engine tree md5-matches the commit the run claims (stale files have silently
   changed results).
1. cfg date (string) == ring day; mirror kind (plain / shifted) and why.
2. realpath + md5 of every input in section 2 that PM opened (strace open + openat), and no <D>-named file with an mtime
   after D 09:15.
3. Seed: md5(sod/<D>.jz) == md5(p1_intrading_dcp/<D-1>.jz).
4. Rings: ring day, record counts per index Wind id (ring_export's summary line) and the suffix WARNING count (must be 0).
5. Run: fatal count in the log (CAP_DONE fires even on a crash), alpha.parquet rows and md5, run time.
6. Answer: per-family compare of the day's dump (a second run with dumpCp, S8) against sod/<D+1>.jz.
7. Engine pair: the same mirror, seed and rings for run_cpp; grade_<D>.tsv (exact, close, pearson, spearman).

## 4. Static-data and market-data errors found

| # | kind | error | effect | fix / owner | status |
|---|---|---|---|---|---|
| S1 | static | a <D+1>-named file slipped into the mirror of D by bulk staging | replay vs live corr .69 | verify realpaths before every run (relay) | rule in place |
| S2 | static | a replay ran with another day's barra as a stand-in | corr .9856 instead of ~.9999 | no stand-ins, or record them (relay) | rule in place |
| S3 | static | the live cfg date can be stale (1202 live ran as 1201: alpha under sig/20261201, 1201-named inputs) | such a live day is not reproducible from the plain mirror | shifted mirror (PM_RUNTIME_RUN.md); tell PM's operator | known |
| S4 | static | the stsfile drop can be missed (1112: runS loaded files three days old) | runS vr / poscst stale | check the day's stsfile exists before start (user / ops) | open |
| S5 | static | an engine run without --lake has no chan.bin (prior days' high / low for zzeg) | zzeg .585 -> .366 | every engine run passes --lake /work/tickaudit_lake (or --chan-hist) | fixed (run flag) |
| S6 | static | ZZJA H, ZZWJ list, ZZHO band, ZZQF2 forOut were not read from PM's inputs | those columns were guessed | ZZJA solved (INPUTS.md); the others no longer show in the grade (every column exact >= .99, SCOREBOARD.md) | closed by grade; asm read of the lists per family spec |
| S7 | static | staging traps: an integer cfg date idles forever; missing models / featFile abort | silent 0-row runs | staging checklist (PM_RUNTIME_RUN.md) | rule in place |
| S8 | static | PM writes its end-of-day state only for families whose cfg key "dumpCp" is true (read in the family ctors at cf9a7 / f37ef / 12488a / 139166; a missing key reads false); PM's cfg has none, so dumpCpFile alone dumps the state as loaded. A run WITH dumpCp is not a clean capture: ZZHJ's accumulator stays 0, ZZXO sits on its floor for its first window, zzfb.b is off | one run cannot give both the capture and the end state | two runs per day (dc_day.sh): the graded capture from DUMPCP=0, the end state from a run with "dumpCp": true beside every loadCp | in place |
| S9 | static | PM's end-of-day .jz (p1_intrading_dcp/<D>.jz) is written at ~19:30 on an UPSTREAM host (neither 2.23 nor 224): it lands on 2.23 at ~22:00 and on 224 at ~08:51 of D+1 with the mtime preserved; no crontab on 2.23 / 224 writes it | the answer key comes from a batch job whose host and inputs are unknown. Known (2026-12-10): it is NOT PM's dump_end of the replay; it starts the day keys fresh and its Ema stamps come from another receiver (1-14 ms per stock); STATIC_INPUTS section 5 | user: which box runs the ~19:30 job, and which feed it reads | open: user |
| S10 | static | PM's binary has no start-of-day reset, so a run seeded with a .jz carries the seed's day-level keys; 224's .jz holds today-only values. The upstream job clears 14 day-level keys at its start (list and evidence: INPUTS.md "Day-level keys") | a live morning run and the .jz answer start those keys differently | engine: carry by default (as a PM replay does); CRUCIBLE_DAY_RESET=1 only for grading the state against 224's .jz | clearing rule found; zzbd.drSumS / T open; zzfb.c5 is dumped one day behind (SCOREBOARD.md, state grade) |
| S11 | static | every 224 sig/<D>/alpha.parquet is QD's production alpha, the answer (user). Replays on 97 do not reproduce it on 1202 (corr .688) and 1204 (corr .885, exact 0), with the same row keys and columns. Ruled out: the models (md5), all 65 prodfiles the replay opens (md5 vs 224), the exec dir (19 binaries / .so / xml equal; only cfg.json and BTE_MD.xml differ by the run's own edits), the feed (97's and 224's rings identical apart from 5 trailing records), day-key clearing (a zeroed seed is further from live), a downstream transform (rank corr is no closer to 1 than Pearson; live is ~12 % more dispersed). 28 of 45 system libraries differ, all older than a day whose replay matched (M6) | replays do not reproduce QD's alpha from the same market rows: a start-of-day input of the QD run differs | user: the QD run's own cfg / seed (operators' private folders) | open: user |
| M1 | market | a lake ring rebuild had SZ indices only: 000300.SH missing | exec on a lake ring got no SH index; zzfb.b input absent | lake_rings --index takes Wind codes, SH from tick/XSHG/sse_ua3113; units verified against the raw ring (every ratio exactly 1) | fixed. The lake carries more index records than the raw ring, at exchange times absent from the ring |
| M2 | market | scripts joined by bare 6-digit code: 000001 / 000002 / 000905 are both SZ stocks and SH indices | wrong joins for those sids | Wind id (code + market) end to end: ring_export, research/engine/wind_ids.py stock_sid | fixed |
| M3 | market | ring_export took index amounts by code only and SZ only | 000300.SH could never be fed | code + market keys; suffix-less records refused and counted | fixed |
| M4 | market | which snapshots PM scores | grid families (ZZJX, ZZXC) | main rule found (PM_QUIRKS 21: not scored when cumulative amount and both L1 sizes equal the previous snapshot's). Left: 26-65 PM-only rows a day, all with a one-side L1 price move; counting an L1 price move adds ~1.5k rows PM does not score (CRUCIBLE_ROW_L1PX, refuted) | open (small) |
| M5 | market | 97's rings hold one day and restart at slot 0 | a day is replayable only before the next pre-open | copy the day's rings to /work/pmrun/dc/<D>/rings (relay) | rule in place |
| M6 | market | a same-day replay vs live on 1130: 96.95 % bit-identical, corr .99988 (receive-time stamping at the open) | live is not the exact target | grade engine vs replay on identical rings | rule in place |
| M7 | market | reference counts, 1204 rings: 27.1M L2 / 439.8M L3 records, 0 suffix-less; index amounts 000300.SH 8004, 399300.SZ 4500, 399905.SZ 4499 | -- | -- | record |

Owners: **main** = the crucible session (engine, ring_export, lake_rings, docs); **relay** = the 97 session (runs, mirror
staging, asm reads); **user** = decisions and anything on 224 / 2.23.
