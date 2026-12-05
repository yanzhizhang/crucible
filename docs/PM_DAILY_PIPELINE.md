# PM's daily pipeline: static files + yesterday's state -> day-end alpha

One trading day D of PM's HF alpha on 224, end to end: which file enters where, which day's data it holds, what comes out,
and the evidence to keep per day. Then the static-data and market-data errors found so far, with owner and status.
Sources are cited per line (docs/PM_RUNTIME_RUN.md, docs/RUN_S.md, docs/specs/INPUTS.md). Paths are
224's; the 97 mirror is /work/pmrun/<D>/prodfiles. No values, no credentials.

## 1. The chain

```
D-1 live run ---------------------------> h/HS300/p1_intrading_dcp/<D-1>.jz   (end-of-D-1 state)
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
   =>  end-of-D state  ->  p1_intrading_dcp/<D>.jz  =  sod/p1_intrading_dcp/<D+1>.jz  (THE ANSWER FOR D)
```

The key identity (user, 2026-12-04; md5-checked on 1202 / 1203): **the .jz loaded at the pre-open of T is day T-1's
end state**. Every pair (sod/<D>.jz, sod/<D+1>.jz) is one self-contained test of day D: seed and answer. Days need not be
chained; a chain only checks that our own dumps feed forward.

## 2. Inputs of day D

| group | file (prodfiles-relative unless absolute) | holds | read by | evidence |
|---|---|---|---|---|
| universe / ids | CEDxr4d/index/<D>.nc (cfg stockid_path) | the day's sid list; CED ids carry the market for indices (10399300) | exec, first open at start-up | PM_RUNTIME_RUN "Start-up misses" |
| universe / ids | /tmp/s/stsfile/sid2symbol/<D>.json | int sid -> bare 6-digit code, **stocks only** (5014, no index, no BJ, no suffix) | runS (trd.cpp:54) | relay check 2026-12-04 |
| carried state | h/HS300/sod/p1_intrading_dcp/<D>.jz | end of D-1 (symlink to ../../p1_intrading_dcp/<D-1>.jz) | exec loadCpFile | PM_RUNTIME_RUN "cfg.json and the date" |
| risk model | CEDxr4d/sod/barra/<D>_{stats,exp}.nc (+cov, fret, rate) | D-1 barra under D's name | ZZPE, ZZEL, ZZZL | INPUTS.md |
| daily bars | CEDxr4d/daily/<D>_SOD.nc; daily/p1..p10/<D>_{SOD,EOD}.nc | the day itself; p<k> = k days back (symlinks) | ZZZL, ZZWA, ZZJA | INPUTS.md |
| minute bars | CEDxr4d/1min_src/p1..p10/<D>.nc; index/1min_src, index/daily_eod p1..p3 | prior days' minutes / index bars | ZZZL, ZZJA | INPUTS.md |
| family priors | hstats/sod/HS300/<FAM>/<D>/samplerS.nc (ZZUG: samplerSS.nc) | D-1 statistics under D's name | most families | INPUTS.md |
| intraday priors | hstats/HS300/{ZZAC,ZZCR,ZZQO}/<D-1>/samplerR.parquet | D-1 | ZZSO, ZZOE, ZZWF, ZZQO | INPUTS.md |
| runS statics | /tmp/s/stsfile/{index/index-<D>.xr, ex/ex-<D>.xr, stats/sod/<D>.xr} | HDF5; stats/sod gives vr, mb | runS only, not the alpha | RUN_S.md section 3 |
| models | models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt + lgb_fn_v1_209_cte.csv | 12 boosters + feature order | exec | PM_RUNTIME_RUN |
| market data | shm rings (BTE_MD.xml), Wind instrument ids (600000.SH, 000001.SZ, 399300.SZ, 000300.SH) | L2 snapshots + indices; L3 orders / trades | exec (never cfg's .mp streams) | PM_RUNTIME_RUN; relay 1203 count |
| cfg | cfg.json (date as a STRING), runtime constants | half-lives, windows, lists | exec | PM_RUNTIME_RUN |

## 3. Evidence to keep per day (one line per item in the day's run record)

Scripts: research/pm_daily/{dc_day.sh, ev_day.sh, ev_ring.py, cmp_jz.py} -> /work/pmrun/dc/<D>/evidence.txt on 97 (b913883).
CED inputs (CEDxr4d) started as the user's files and PM may have converted them: always use PM's copies as opened, and when a CED-fed family (ZZZL / ZZWA / ZZJA / ZZPE / ZZEL) disagrees, check PM's conversion before the formula.
Sources of statics / answers: 224 prodfiles and 2.23's prod tree (read-only; PM's working host, it also holds p1_intrading_dcp).

0. Code: every file of 97's research/engine tree md5-matches the commit the run claims (12-04: three stale files made two runs use the old zzbo.c sign and zzfb matching).
1. cfg date (string) == ring day; mirror kind (plain / shifted) and why.
2. realpath + md5 of every input in section 2 that PM opened (strace open + openat), and no <D>-named file with an mtime
   after D 09:15.
3. Seed: md5(sod/<D>.jz) == md5(p1_intrading_dcp/<D-1>.jz).
4. Rings: ring day, record counts per index Wind id (ring_export's summary line) and the suffix WARNING count (must be 0).
5. Run: fatal count in the log (CAP_DONE fires even on a crash), alpha.parquet rows and md5, run time.
6. Answer: md5 / per-family compare of the day's dump against sod/<D+1>.jz (when dumpCpFile is set).
7. Engine pair: the same mirror, seed and rings for run_cpp; grade_<D>.tsv (exact, close, pearson, spearman).

## 4. Static-data and market-data errors found so far

| # | kind | error | effect | fix / owner | status |
|---|---|---|---|---|---|
| S1 | static | one <D+1> file (CEDxr4d/daily/20261202_SOD.nc) slipped into the 1202 mirror by bulk staging | replay vs live corr .69 | verify realpaths before every run (relay) | rule in place |
| S2 | static | 1127 replay ran with 1126 barra as a stand-in | corr .9856 vs ~.9999 | no stand-ins, or record them (relay) | rule in place |
| S3 | static | live cfg date stale (1202 live ran as 1201: alpha under sig/20261201, 1201-named inputs) | live day not reproducible from the plain mirror | shifted mirror for such days (relay); tell PM's operator | known |
| S4 | static | stsfile drop missed on 1112; runS loaded 1109 files (3 days stale) | runS vr / poscst stale | check the day's stsfile exists before start (user / ops) | open |
| S5 | static | zzeg prev_channel (prior days' high / low): the 1203 engine runs had no --lake ("0 channel rows exported"), so zzeg.c ran without chan.bin | 1203 zzeg .585 -> .366 (blamed on carry_time first) | every engine run passes --lake /work/tickaudit_lake (or --chan-hist); 1203 rerun: 300 channel rows, zzeg back to .5847 | fixed (run flag) |
| S6 | static | ZZJA H, ZZWJ list, ZZHO band, ZZQF2 forOut unread | those columns guessed | decode (relay) | ZZJA solved, rest open |
| S7 | static | 1203 staging traps: integer date idles, missing models / featFile abort | silent 0-row runs | staging checklist (PM_RUNTIME_RUN) | rule in place |
| S8 | static | a replay writes its end-of-day state only for families whose cfg key "dumpCp" is true (read in the family ctors at cf9a7 / f37ef / 12488a / 139166; a missing key reads false); PM's cfg has none | without the key the dump is the state as loaded | day-chain copies add "dumpCp": true next to every loadCp: the dump is then a real end state (1130 test: differs from the seed; .708 of values identical to 224's end of 1130 on rings without index records) | fixed; exactness vs 224 to grade on rings with indices |
| S9 | static | PM's end-of-day .jz (p1_intrading_dcp/<D>.jz) is produced at ~19:30 on an UPSTREAM host (neither 2.23 nor 224): it lands on 2.23 at ~22:00 and on 224 at 08:51 of D+1 with the mtime preserved (1203: 19:30:46; 1202: 19:34:12; 1201 rerun 12-02 09:46). No crontab on 2.23 / 224 writes it | the answer key comes from a batch job whose host, inputs and mode are unknown | user: which box runs the ~19:30 job; 2.23 has no trace of it (no log, no file changed 19:00-20:30 except the .jz) | open: user |
| S10 | static | PM's binary has no start-of-day reset (the day-switch hooks are empty; docs/specs/INPUTS.md), so a run seeded with a .jz carries the seed's day-level keys (zzqj.v / tpv and zzvm.c.v / tpv = seed + today; zzpk / zzvx / zzxu high / low and zzmh.hm = max / min with the seed; zzpk.open and zzfb.c5 = the seed). 224's .jz shows no carry (end-of-1203 zzqj.v = today only) | the .jz is written by a job that starts those keys fresh, by its seed or cfg; which of the two decides what a live morning run holds | engine: carry by default, reset as an opt-in for grading against 224's .jz; find how the upstream job starts (no seed at all, or a seed with the day-level keys cleared) by grading both engine variants against 224's .jz key by key (relay + main) | open |
| S10 | static | Every 224 sig/<D>/alpha.parquet is QD's production alpha, the answer (user); 1204's was written later than usual (15:50:30 vs 15:10). Replays on 97 miss it: 1204 carry replay (seed = 224's end-of-1203, real 1204 rings) exact 0, corr .885; 1202 shifted replay (seed = end-of-1130, real rings) corr .688. Same 5 columns and dtypes, same row keys (every (sid, src_epoch) joins, rec_epoch equal on 1.0), same 300 sids x 14223 stamps, similar range (std 4.8e-4 live vs 3.9e-4 replay, 1204). Per stamp (300 names) q10 / q50 / q90: 1204 Pearson .851 / .939 / .974, Spearman .81 / .923 / .961, slope a .94 / 1.04 / 1.17, intercept ~0 (|b| < 7e-5), live/replay std 1.01 / 1.12 / 1.28; 1202 Pearson .539 / .829 / .996, Spearman .532 / .80 / .992, a .59 / .95 / 1.11. Rank corr is no closer to 1 than Pearson, so the gap is not a downstream transform (standardise / neutralise) of the same alpha; live is ~12 % more dispersed. Per stock over the day: 1204 corr .728 / .867 / .961, |mean offset| median 3e-5 (vs alpha std 4.8e-4); worst 600803, 300760, 688506, 000538, 600036, 002415, 300124, 600026, 601601, 600941 (SH and SZ, main / STAR / ChiNext mixed; 688506 has 3221 rows, the rest ~4700). 1202 per stock .463 / .671 / .889. The model is not the cause: 224's tk5m/202612 links to 202609, and its 12 model md5s equal 97's copy. File audit (strace of the 1204 replay, 132 files opened for reading; md5 on 97's mirror vs the same path on 224 at 12-05): all 65 prodfiles (seed .jz, hstats, barra, SOD, index, models, featFile) equal; 28 of 45 system libraries differ (libm, libc, libstdc++ from /lib64 among them), all with mtimes before 11-30, when a replay on 97 matched live 96.95 %; the replay also opens 97's /mnt/huge/datayes_shares_buffer for reading (outside the run's rings). Exec dir vs 224's readable exec (Workspace/zhangyanzhi/exec): all 19 binaries / .so / xml equal (policyserver_bin, libCtePolicyBTE, libqtapi, libqtapibteimpl, lib_lightgbm, libstdc++, policyserver.xml, signal.json, tradinghour.xml ...); only cfg.json (date, paths, dumpCp) and BTE_MD.xml (ring paths) differ, by the run's own edits. The copied-ring replays read 97's own /mnt/huge feed (PM_RUNTIME_RUN.md, ring descriptors); Feed, read-only summary on each host of its /mnt/huge rings (day 1204, user-approved): order / transaction ring identical (439,755,615 records; content, sequence and local-stamp hashes equal, so the local stamps come from upstream, not the receiver); market-data ring identical except 5 records at the end on 97 only (224 ends 15:40:00.000, 97 at 15:40:01.000; first records and the 600000 / 000001 samples equal to the ns). So the replay's feed is QD's feed, and every readable input equals 224's; what is left is the QD run's own cfg / seed (operators' private folders) | the replays are not reproducing QD's alpha from the same market rows: a start-of-day / static input differs | user: the QD run's cfg / seed (private folders); day-level clearing, models, binaries, static files and the feed are ruled out | open: user |
| M1 | market | lake rebuild had SZ indices only: 000300.SH (8720 recs in the raw 1203 ring) missing | exec on a lake ring gets no SH index; zzfb.b input absent | lake_rings --index takes Wind codes, SH from tick/XSHG/sse_ua3113 (2f0f9ba) | fixed; units verified on 1203 (000300.SH 7997 matched times, 399300.SZ 4539: every ratio exactly 1). The lake carries more records than the raw ring (000300.SH 9420 vs 8720) at exchange times absent from the ring |
| M2 | market | scripts joined by bare 6-digit code: 000001 / 000002 / 000905 are both SZ stocks and SH indices | sid 1 / 2 results of 12-04 void | ring_export bea2f8d; research/engine/wind_ids.py stock_sid (A-share range of the id's own market, indices / suffix-less -> -1) used by the solvers and vis_count (b913883) | fixed |
| M3 | market | ring_export took index amounts by code only and SZ only | 000300.SH could never be fed | code + market keys, suffix-less records refused and counted (bea2f8d) | fixed |
| M4 | market | engine scores ~28.5k more in-session snapshots than PM (1202) | grid families (ZZJX, ZZXC) | rule of which snapshot PM scores (main) | open |
| M7 | market | 1204 day-chain rings check: 27.1M L2 / 439.8M L3 records, 0 suffix-less; index amounts 000300.SH 8004, 399300.SZ 4500, 399905.SZ 4499 | reference counts for 1204 | -- | record |
| M5 | market | 97 rings hold one day and restart at slot 0 | a day is replayable only before the next pre-open | copy the day's rings to /work/pmrun/dc/<D>/rings (relay) | in place for 1204 |
| M6 | market | replay vs live: 96.95 % bit-identical, corr .99988 (receive-time stamping at the open) | live is not the exact target | grade engine vs replay on identical rings | rule in place |

Owners: **main** = this crucible session (engine, ring_export, lake_rings, docs); **relay** = the 97 session (runs, mirror
staging, asm reads); **user** = decisions and anything on 224 / 2.23.
