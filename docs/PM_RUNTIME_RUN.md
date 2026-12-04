# Running PM's exec runtime (policyserver_bin + libCtePolicyBTE.so) on 97

How PM's own factor+model runtime is replayed on 97 to get ground truth, and every quirk found doing it. Procedure only:
no config values (half-lives etc. live in the private runtime_consts.tsv on 97) and no credentials. Sources: the replays of
2026-11-28 (1127, docs/reports_97/exec_replay_plan.txt), 2026-12-01 (1130) and 2026-12-02 (1202).

## Ground rules
- Running it needs the user's yes (given for sandboxed replays; each new kind of run, e.g. the capture shim, asked again).
- Always a COPY: /work/pmrun/<D>/ (exec copy + its own cfg.json + out/). Never edit /work/exec: the user edits
  /work/exec/cfg.json for their own runs (e.g. its date was set to the next day on 2026-12-02).
- Sandbox: `unshare -n` (no network), loopback brought up inside (`/usr/sbin/ip link set lo up`), every path under
  /work/pmrun/<D>, the whole run under `flock /work/locks/heavy.lock` (tickaudit and praxis take the same lock).
- Never print *.json5, policyserver.xml's `auth=` value or anything from mysql.xml; mask auth / key / passw / secret /
  token. No raw dumps leave the VDI: send counts, summaries, statistics.
- 97 is a Docker container: only /work persists (2026-11-30: root recreated; 2026-12-02: /work/crucible_data and
  /work/pmrun were wiped too). Before planning a run, check the inputs actually exist.

## The package (/work/exec)
boot_bte.sh, cfg.json, config/ (BTE_MD.xml, futuresinfo.csv), lib/, libCtePolicyBTE.so, mysql.xml, policyserver.xml,
policyserver_bin, signal.json, tradinghour.xml.
- policyserver.xml: md type "bte" (config ./config/BTE_MD.xml); policy "cte" = libCtePolicyBTE.so, autostart,
  config_path ./cfg.json.
- boot_bte.sh does `cd "${SCRIPT_DIR}"/exec` (it expects a deployment dir with an exec/ subfolder), so it fails when run
  from /work/exec itself. Start the host directly: `cd <copy>/exec && LD_LIBRARY_PATH=./lib ./policyserver_bin`.
  Copies may lose the exec bit: chmod +x in the copy.
- ldd: libqtapi.so and libstdc++.so.6 come from ./lib (the bundled libstdc++ matters).

## Market data: the shm rings, not cfg's streams
- The runtime reads the DataYes shm rings named in BTE_MD.xml: /mnt/huge/datayes_shares(_buffer) and
  /mnt/huge/datayes_shares_order_transaction(_buffer) (read-only hugetlbfs on 97). It NEVER opens cfg.json's 9 `.mp`
  streams; those only describe PM's recording.
- The rings hold ONE trading day and restart from slot 0 each day: a day can only be replayed while it is still in the
  rings (before the next day's feed overwrites them). 97's rings carry the same feed as 224's: never copy 224's rings.
- BTE_MD.xml: type bte, mode 0, speed 0, force true, arranged by local (receive) time. The "replay" is PM's own backtest
  mode reading the ring FILES at full speed, so it must finish before the next pre-open rewrites the rings.

## cfg.json and the date
- prod_root points at PM's prod tree (on 97: the copied subset); univ HS300; regressor = 3 LightGBM fits x 4 session
  sub-models (model month = tk5m/<YYYYMM>); featFile = lgb_fn_v1_209_cte.csv (Column_i = data row i, the file has a
  header line).
- cfg "date" selects every dated input, with sod naming: loadCpFile = h/HS300/sod/p1_intrading_dcp/<date>.jz = the
  END of the previous trading day (on 224 a symlink to ../../p1_intrading_dcp/<prev>.jz); hstats/sod/HS300/<FAM>/<date>/
  samplerS.nc and CEDxr4d/sod/barra/<date>_*.nc hold the previous day's data under the day's name;
  CEDxr4d/daily/<date>_SOD.nc holds the day itself.
- The replay's cfg date MUST be the day in the rings: with any other date PM logs "[ERR] Failed to initialize trading day!",
  reaches tickNum 2 and writes 0 rows. (The line "Failed to initialize trading day! []" alone, with the right date, is
  harmless: the run proceeds.)
- PM's live cfg can be stale: on 2026-12-02 the live run still had date 20261201, so the 1202 alpha was written to
  /tmp/o/sig/20261201/alpha.parquet and used the 1201-named inputs (seed = end of 1130; there was no end-of-1201 dcp).
  To reproduce such a live day, keep the cfg date = the ring day and build a SHIFTED prod mirror instead: every dated path
  linked under the next trading day's name, pointing at the original (1125->1126, 1126->1127, 1127->1130, 1130->1201,
  1201->1202), so sod/20261202.jz -> end of 1130, index/20261202.nc -> index/20261201.nc, ZZDS/20261202 -> ZZDS/20261201,
  and so on (97: /work/pmrun/20261202/prodfiles_shift).
- VERIFY THE MIRROR before every replay: for every file under it (or every path the replay opened), its realpath must be
  the file of the intended day. Staging by original names (bulk "every path with date D or D-1", ENOENT autofetch) can
  slip a real 224 file of the newer day in. 2026-12-02: one such file (CEDxr4d/daily/20261202_SOD.nc -> 224's real 1202
  SOD instead of the 1201 one) made the 1202 replay miss live completely (corr 0.69, 0.05 % bit-identical; flat over the
  day on every stock, first row per stock never identical -- the signature of a start-of-day input, not the feed).
- The engine run that is graded against a replay must read the SAME mirror and seed (run_cpp --sod-prod <mirror>,
  --prev <the replay's seed .jz>); grade only engine vs PM on identical inputs.
- Staging a new day (learned on 1203, 2026-12-04), each a silent or confusing failure:
  - cfg.json "date" must stay a JSON **string** ("20261203"). As a bare integer PM idles forever after "reg term: ZZAA"
    (no Subscribe line, 0 CPU, heartbeats only).
  - models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt must exist (symlinks into
    /work/crucible_data/prod_models are fine), else "[LightGBM] [Fatal] Could not open ...".
  - The featFile models/lgb_fn_v1_209_cte.csv (210 lines = header + 209) must exist. Without it PM loads every model,
    then aborts at the first predict: "number of features in data (0) is not the same as ... (209)". Not dated, so
    the ENOENT-by-date staging misses it.
  - A replay graded against our own engine (not live) uses the plain mirror (PM's naming, sod/<D> = D-1 data); the
    shifted mirror is only for reproducing a live run with a stale cfg date. Check: sod/p1_intrading_dcp/<D>.jz md5 ==
    p1_intrading_dcp/<D-1>.jz, and no <D>-named file has an mtime after D 09:15 (1203: 0 of 67).
  - runcap's CAP_DONE fires even when PM crashes: check cap_full.log for "Fatal" before trusting a grade.
- dumpCpFile is "" in PM's cfg: a replay writes NO end-of-day state. A dump.jz found next to a replay equals the LOADED
  state (end of D-1), not end of D (md5-verified on 1127). Per-term loadCp / dumpCp flags pair with the .jz.
  Confirmed 2026-12-04 with dumpCpFile SET (day-chain copy of 1204): dump_end.jz is written 1 s before alpha.parquet but
  equals the seed on all 300 sids x 7498 keys. PM's real end-of-D .jz is made at ~19:30 on an upstream host (not 2.23, not
  224) and copied to 2.23 (~22:00) and 224 (08:51 D+1). The answer key for day D is sod/p1_intrading_dcp/<D+1>.jz
  (PM_DAILY_PIPELINE.md S8 / S9).
- Every engine run needs --lake (chan.bin for zzeg); 97's research/engine tree must md5-match the claimed commit before
  a run (12-04: three stale files). Market data is keyed by Wind id (code + market) end to end.

## Inputs to stage (from 224 prodfiles, read-only, each copy with the user's yes)
Found originally by strace ENOENT loops on a dry run; rsync -L (224 uses symlinks).
- the seed .jz (above); models tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt + the featFile;
- hstats/sod/HS300/<FAM>/<date>/samplerS.nc for every family the cfg names (ZZAL ZZDS ZZGW ZZHL ZZMS ZZQI ZZQO ZZSQ
  ZZTS ZZVC ZZWA ZZXC ...), ZZUG/<date>/samplerSS.nc (note: samplerSS, the daily cube zzyj / zzxt / zzlk read), samplerR
  (ZZAC, ZZCR, ZZAL);
- CEDxr4d: index/<date>.nc, sod/barra/<date>_{stats,exp}.nc (also _cov / _fret / _rate exist), daily/<date>_SOD.nc,
  daily/p1..p10/<date>_{SOD,EOD}.nc (symlinks to earlier days on 224), 1min_src/p1..p10/<date>.nc,
  index/daily_eod/p1..p3, index/1min_src/p1..p3.
- Stand-ins change the result: the 1127 replay used 1126's barra under 1127's names (corr 0.9856 vs live instead of
  ~0.9999). Record every stand-in with the run.

## Staging the prod mirror (2026-12-02 rebuild)
- Copy /work/exec to /work/pmrun/<D>/exec; in the COPY's cfg.json rewrite every "/tmp/data/prodfiles" to
  /work/pmrun/<D>/prodfiles. That covers prod_root, every term's ptdata*, the init_load paths and loadCpFile (check that no
  /tmp/data path is left). sampler.out stays ./alpha.parquet, relative to exec/.
- Fill /work/pmrun/<D>/prodfiles with symlinks to the already-copied 224 files (`cp -as`), then fetch what PM fails to open:
  run under `strace -f --seccomp-bpf -Z -e trace=open,openat` (or add stat,newfstatat,access), collect the ENOENT
  paths under the mirror, `rsync -aLR --files-from` from 224 /tmp/data/prodfiles/ (never *.json5), repeat.
- PM HALTS at its first missing input instead of exiting, so a missing-file probe finds only one file per run. Faster:
  bulk-stage every 224 prodfiles path containing the run date or D-1 (1202 run: 170 files, 363 MB) and chase the rest.
- Start-up misses seen: CEDxr4d/index/<date>.nc (cfg stockid_path, the first), CEDxr4d/daily/p2 and p3/<date>_SOD.nc, and
  hstats/sod/HS300/{ZZAC,ZZCR}/<date>/samplerR.parquet (cfg init_load).
- 224 has broken symlinks CEDxr4d/sod/barra/<date>_rate.nc for 1130 and 1201: rsync returns 23 for those only (harmless).
- 224's hstats/sod/HS300/<FAM>/<D> folders are often symlinks to DIRECTORIES: `find -type l` lists the link, not the
  samplerS.nc inside it; resolve with rsync -L (or find -L) when listing what to stage.
- Start-up ends with "reg term: ZZAG / ZZAC / ZZAB / ZZAA" and "BTESHMMDImpl - Subscribe 399300.SZ"; after that PM replays
  silently (no progress lines). A short probe only exercises the start-up loads; files opened later in the day only show
  up in a full run, so trace the full run too.
- On 97 (Docker, root) `unshare -n` and `unshare -m` both work and strace is installed; no connect() call was seen in the
  first 90 s of a run.
- Trace BOTH open and openat: netCDF / HDF5 open their files with open(), so an openat-only trace (1202 run) listed almost
  only .so files. A full traced replay takes ~25 min (vs ~12 plain).
- PM's replay is deterministic: two plain replays of 1202 on the same inputs gave the same alpha md5.

- Models: tk5m/<YYYYMM> must hold all 12 files (livev1_fit{1,2,3} x model_s{1..4}); a missing one is
  "[LightGBM] [Fatal] Could not open ...".
- On 97 `cp` is aliased to `cp -i`: use `\cp` in scripts (a hidden overwrite prompt froze one staging step).
  Do NOT write `
m` the same way: text pasted into the VDI turns a leading "
" into a carriage return, so "
m x"
  arrives as "m x". Use `command rm` (and `command cp` works too).

## Running
1. Copy and remap as above; set the copy's date (see "cfg.json and the date").
2. In `unshare -n`: lo up; a dummy listener for the signal sender (signal.json: tcp 127.0.0.1:19845, need_connect true):
   `ncat -lk 127.0.0.1 19845 > /work/pmrun/<D>/signals.bin &`; then `TZ=Asia/Shanghai` and start policyserver_bin from
   <copy>/exec with LD_LIBRARY_PATH=./lib (not boot_bte.sh, see above).
3. Expect: ~20 worker threads (~2000 % CPU), about 7.5x real time; "send to chrono failed!" on signal sends with the dummy
   peer (harmless); "[ERR] Global trading day cannot be initialized! []" (non-fatal, the calendar comes from mysql, which
   the sandbox blocks and the HS300 policy never needs: no lib imports qtapi::IKBarSeries); it ends with "Offline
   simulation finished, stopping ...". out/alpha.parquet is written only at the end.

## Output and how good it is
- out/alpha.parquet: sid, date, src_epoch (exchange time, epoch s), rec_epoch (receive), alpha; one row per scored
  snapshot from 09:30:00 to 14:56:59, none stamped in the 11:30-13:00 break; no feature columns.
- Replay vs PM live, same day: 1130 = 1,406,900 rows, all joined on (sid, src_epoch), 96.95 % bit-identical, 99.95 % within
  1e-4, corr 0.99988; the mismatches start at 09:30 and decay through the day (a state difference from live receive-time
  stamping, not inputs). So a replay done before the rings flip is the day's alpha truth.
- Engine rows vs PM rows (1202): every PM row is one of the engine's; the engine scored ~28.5k more in-session snapshots
  (cause open). Families whose state advances in PM's output call (ZZJX, ZZXC) depend on that grid.

## Column truth: the LightGBM capture (research/pm_capture)
- PM's own 209-column input rows are recorded by an LD_PRELOAD shim (lgbm_capture.so) wrapping LightGBM's PUBLIC predict
  API; nothing of PM's or LightGBM's code is read or changed, calls are forwarded unchanged. User-approved 2026-12-02.
- libregression.so imports LGBM_BoosterCreateFromModelfile, ..Free, ..PredictForMat, ..PredictForMatSingleRowFast,
  ..PredictForMatSingleRowFastInit, ..ResetParameter, LGBM_FastConfigFree (no plain ..SingleRow). lib_lightgbm.so carries
  no version string; it exports 75 LGBM_ symbols including all three predict entry points. FastInit's presence pins
  LightGBM >= 3.1, so the start_iteration signatures apply. Check the imports
  again before every capture run (`nm -D --undefined-only lib/libregression.so | grep LGBM_`); stop on any change.
- PM loads libCtePolicyBTE -> libregression -> lib_lightgbm with a LOCAL dlopen, so the shim cannot find the real
  functions through dlsym(RTLD_NEXT) (global scope only): it falls back to the loaded lib_lightgbm itself (RTLD_NOLOAD; name
  overridable with LGBM_CAPTURE_LIB) and aborts with a message if it still cannot resolve one. The first shim (68c8a8d)
  lacked this and crashed PM with SIGSEGV at the first prediction; fixed and tested with a host that dlopens a middle
  library RTLD_LOCAL, as PM does. Build it with -Werror and check the .so exists: a failed build silently skips LD_PRELOAD.
- Run: `LGBM_CAPTURE_OUT=/work/pmrun/<D>/capture.bin LD_PRELOAD=/work/pmrun/<D>/lgbm_capture.so` added to the replay
  (about 6.2 GB per day: 1202 = 4.15M calls). Grade with grade.py against the engine's matrix_<D>.parquet for the same day and inputs: it checks
  the rows line up with the replay's alpha before grading; only grade_<D>.tsv (per-column statistics) leaves 97.

- How PM predicts (1202 capture): LGBM_BoosterPredictForMat with nrow = 1, one call per row per fit (3 per row), from its
  ~20 worker threads, so records of different rows interleave in the capture. grade.py therefore groups each row's fits by
  identical input content and maps them to alpha.parquet by value (bit for bit), not by order.

## After updating crucible on 97
/work/crucible has no git: code arrives as an archive or a fetched branch (build archives with
`git -c core.autocrlf=false archive`: Windows CRLF broke a patch once). Delete research/engine/cpp/build after every update
(archive mtimes can be older than an old binary, so run_cpp would not rebuild). Python:
/opt/anaconda3/envs/crucible/bin/python. Files pasted into the VDI must be ASCII (the RDP clipboard rewrites other
characters); check md5s.

## The engine's private constants (runtime_consts.tsv)
/work/crucible_data/private/runtime_consts.tsv (CRUCIBLE_RUNTIME_CONSTS) holds the cfg values the engine reads, one
`key<TAB>value` per line, numbers only; it never enters git. List-valued cfg keys (lvlIdxList, btsList, hls, ...) are
NOT in the original tsv: /work/crucible_data/private/flatten_lists.py appends them from /work/exec/cfg.json as one line
per element, `<term>.<key>.<i>` (0-based, list order), skipping keys already present (idempotent; backup
runtime_consts.tsv.pre_lists). Rerun it after any cfg change. String lists (zzqf2.q.forOut) are not flattened yet.
Messages out of the VDI carry key names and list lengths only, never values.
