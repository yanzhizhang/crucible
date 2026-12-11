# Running PM's exec runtime (policyserver_bin + libCtePolicyBTE.so) on 97

How PM's own factor + model runtime is replayed on 97 to get ground truth, and every rule needed to do it. Procedure
only: no config values (half-lives etc. live in the private runtime_consts.tsv on 97) and no credentials. PM's files and
their layout: docs/PM_DATA.md. The day's chain and evidence: docs/PM_DAILY_PIPELINE.md.

## Ground rules
- Running it needs the user's yes. A new kind of run (e.g. with the capture shim) needs a new yes.
- Always a COPY: /work/pmrun/<D>/ (exec copy + its own cfg.json + out/). Never edit /work/exec: the user edits
  /work/exec/cfg.json for their own runs.
- Sandbox: `unshare -rn` (a new user + net namespace, no route out; a plain `unshare -n` cannot bring lo up on 97),
  loopback brought up inside (`/usr/sbin/ip link set lo up`), every path under /work/pmrun, the whole run under
  `flock /work/locks/heavy.lock` (tickaudit and praxis take the same lock).
- The scripted form of everything below is research/pm_daily/dc_day.sh (+ pm_sandbox.sh, ev_day.sh; see
  research/pm_daily/README.md). The manual steps stay here because each rule's reason is needed when a run fails.
- Never print *.json5, policyserver.xml's `auth=` value or anything from mysql.xml; mask auth / key / passw / secret /
  token. No raw dumps leave the VDI: send counts, summaries, statistics.
- 97 is a Docker container: only /work persists, and even /work subfolders have been wiped. Before planning a run,
  check that the inputs actually exist.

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
  /mnt/huge/datayes_shares_order_transaction(_buffer) (read-only hugetlbfs on 97). It NEVER opens cfg.json's `.mp`
  streams; those only describe PM's recording.
- The rings hold ONE trading day and restart from slot 0 each day. A day can only be replayed while it is still in the
  rings, or from a copy of them made before the next pre-open. 97's rings carry the same feed as 224's: never copy
  224's rings.
- BTE_MD.xml: type bte, mode 0, speed 0, force true, arranged by local (receive) time. The "replay" is PM's own backtest
  mode reading the ring FILES at full speed, so it must finish before the next pre-open rewrites the rings.

## cfg.json and the date
- prod_root points at PM's prod tree (on 97: the staged mirror); univ HS300; regressor = 3 LightGBM fits x 4 session
  sub-models (model month = tk5m/<YYYYMM>); featFile = lgb_fn_v1_209_cte.csv.
- cfg "date" selects every dated input, with sod naming: loadCpFile = h/HS300/sod/p1_intrading_dcp/<date>.jz = the
  END of the previous trading day; hstats/sod/HS300/<FAM>/<date>/samplerS.nc and CEDxr4d/sod/barra/<date>_*.nc hold the
  previous day's data under the day's name; CEDxr4d/daily/<date>_SOD.nc holds the day itself.
- cfg "date" must be a JSON **string** ("YYYYMMDD"). As a bare integer PM idles forever after "reg term: ZZAA" (no
  Subscribe line, 0 CPU, heartbeats only).
- The cfg date MUST be the day in the rings. With any other date PM logs "[ERR] Failed to initialize trading day!",
  reaches tickNum 2 and writes 0 rows. The line "Failed to initialize trading day! []" alone, with the right date, is
  harmless.
- Plain mirror vs shifted mirror:
  - A replay graded against the engine uses the plain mirror (PM's own naming, sod/<D> = D-1 data).
  - PM's live cfg date can be stale (live ran with the previous day's date, so the alpha landed under that day's sig/
    folder and used that day's inputs). To reproduce such a live day, keep cfg date = the ring day and build a SHIFTED
    mirror: every dated path linked under the next trading day's name, pointing at the original.
- VERIFY THE MIRROR before every replay. For every file PM opens, the realpath must be the file of the intended day.
  Bulk staging by date can slip in a real 224 file of the newer day; one such start-of-day file makes the replay miss
  live on every row from the first one.
  - Check: md5(sod/p1_intrading_dcp/<D>.jz) == md5(p1_intrading_dcp/<D-1>.jz).
  - Check: no <D>-named file has an mtime after D 09:15.
- Ring descriptors. BTE_MD.xml names the 2 MiB descriptor (datayes_shares, datayes_shares_order_transaction); PM opens it,
  then opens the buffer whose ABSOLUTE path the descriptor holds (NUL-terminated at 0x10). A descriptor copied from
  /mnt/huge still names /mnt/huge/..._buffer, so PM maps 97's live ring, not the copy (strace of the 1204 replay: the run's
  descriptor, then /mnt/huge/datayes_shares_buffer and ..._order_transaction_buffer, O_RDONLY, main thread). lake_rings.py
  writes its own path; dc_day.sh (live mode) rewrites the copied descriptors to the run's buffers.
- Inputs that must exist besides the dated ones, else a silent or confusing failure:
  - models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt, all 12 (symlinks are fine). A missing one is
    "[LightGBM] [Fatal] Could not open ...".
  - The featFile models/lgb_fn_v1_209_cte.csv (header + 209 lines). Without it PM loads every model, then aborts at the
    first predict: "number of features in data (0) is not the same as ... (209)". It is not dated, so date-based staging
    misses it.
- The run wrapper's CAP_DONE marker fires even when PM crashes: check the run log for "Fatal" before trusting a grade.
- The engine run graded against a replay must read the SAME mirror and seed (run_cpp --sod-prod <mirror>, --prev <the
  replay's seed .jz>). Grade only engine vs PM on identical inputs.
- Every engine run needs --lake (chan.bin for zzeg). 97's research/engine tree must md5-match the claimed commit before a
  run (stale files have silently changed results). Market data is keyed by Wind id (code + market) end to end.
- End-of-day state. A replay writes none when dumpCpFile is "" (PM's cfg). With dumpCpFile set but no per-term
  "dumpCp": true, the dump equals the LOADED state (end of D-1). With "dumpCp": true beside every loadCp the dump is a
  real end state, but that run is not a clean capture (ZZHJ, ZZXO, zzfb.b change). So two runs per day: the graded
  capture with DUMPCP=0, the end state with dumpCp (research/pm_daily/dc_day.sh). PM's real end-of-D .jz comes from an
  upstream evening job; the answer key for day D is sod/p1_intrading_dcp/<D+1>.jz (PM_DAILY_PIPELINE.md S8 - S10).

## Inputs to stage (from 224 prodfiles, read-only, each copy with the user's yes)
rsync -L (224 uses symlinks).
- the seed .jz (above); models tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt + the featFile;
- hstats/sod/HS300/<FAM>/<date>/samplerS.nc for every family the cfg names (ZZAL ZZDS ZZGW ZZHL ZZMS ZZQI ZZQO ZZSQ
  ZZTS ZZVC ZZWA ZZXC ...), ZZUG/<date>/samplerSS.nc (the daily cube zzyj / zzxt / zzlk read), samplerR
  (ZZAC, ZZCR, ZZQO);
- CEDxr4d: index/<date>.nc, sod/barra/<date>_{stats,exp}.nc (also _cov / _fret / _rate exist), daily/<date>_SOD.nc,
  daily/p1..p10/<date>_{SOD,EOD}.nc (symlinks to earlier days on 224), 1min_src/p1..p10/<date>.nc,
  index/daily_eod/p1..p3, index/1min_src/p1..p3.
- No stand-ins: another day's file under this day's name changes the result (a stand-in barra dropped replay vs live
  corr from ~.9999 to .9856). If one is unavoidable, record it with the run.

## Staging the prod mirror
- Copy /work/exec to /work/pmrun/<D>/exec; in the COPY's cfg.json rewrite every "/tmp/data/prodfiles" to
  /work/pmrun/<D>/prodfiles. That covers prod_root, every term's ptdata*, the init_load paths and loadCpFile (check that no
  /tmp/data path is left). sampler.out stays ./alpha.parquet, relative to exec/.
- Fill /work/pmrun/<D>/prodfiles with symlinks to the already-copied 224 files (`cp -as`), then fetch what PM fails to open:
  run under `strace -f --seccomp-bpf -Z -e trace=open,openat` (or add stat,newfstatat,access), collect the ENOENT
  paths under the mirror, `rsync -aLR --files-from` from 224 /tmp/data/prodfiles/ (never *.json5), repeat.
- PM HALTS at its first missing input instead of exiting, so a missing-file probe finds only one file per run. Faster:
  bulk-stage every 224 prodfiles path containing the run date or D-1, chase the rest, then verify the mirror (above).
- Start-up misses to expect: CEDxr4d/index/<date>.nc (cfg stockid_path, the first), CEDxr4d/daily/p2 and p3/<date>_SOD.nc,
  and hstats/sod/HS300/{ZZAC,ZZCR}/<date>/samplerR.parquet (cfg init_load).
- 224 has some broken symlinks (CEDxr4d/sod/barra/<date>_rate.nc): rsync returns 23 for those only (harmless).
- 224's hstats/sod/HS300/<FAM>/<D> folders are often symlinks to DIRECTORIES: `find -type l` lists the link, not the
  samplerS.nc inside it; resolve with rsync -L (or find -L) when listing what to stage.
- Start-up ends with "reg term: ZZAG / ZZAC / ZZAB / ZZAA" and "BTESHMMDImpl - Subscribe 399300.SZ"; after that PM replays
  silently (no progress lines). A short probe only exercises the start-up loads; files opened later in the day only show
  up in a full run, so trace the full run too.
- On 97 (Docker, root) strace is installed; the runtime makes no connect() call at start-up. `cp -a` keeps
  /work/exec's owner, and inside `unshare -r` only uid 0 is mapped: make the copy root-owned or PM cannot write
  ./alpha.parquet.
- Trace BOTH open and openat: netCDF / HDF5 open their files with open(), so an openat-only trace lists almost only .so
  files. A full traced replay takes about twice as long as a plain one.
- PM's replay is deterministic: two plain replays on the same inputs give the same alpha md5.
- On 97 `cp` is aliased to `cp -i`: use `\cp` or `command cp` in scripts (a hidden overwrite prompt freezes the step).
  Never write `\rm`: text pasted into the VDI turns "\r" into a carriage return, so it arrives as `m`. Use `command rm`.

## Running
1. Copy and remap as above; set the copy's date (see "cfg.json and the date").
2. `unshare -rn pm_sandbox.sh <run dir> <command>`: lo up, the signal peer's address from signal.json put on lo, a
   stand-in for chrono (chrono_sink.py: accepts PM's signal connection, records every frame to chrono_sink.bin, never
   replies; chrono_frames.py decodes it); then `TZ=Asia/Shanghai` and policyserver_bin from <copy>/exec with
   LD_LIBRARY_PATH=./lib (not boot_bte.sh, see above).
3. Expect: ~20 worker threads (~2000 % CPU), about 7.5x real time; "send to chrono failed!" when no peer accepts
   (harmless); "[ERR] Global trading day cannot be initialized! []" (non-fatal: the calendar comes from mysql, which
   the sandbox blocks and the HS300 policy never needs); it ends with "Offline simulation finished, stopping ...".
   out/alpha.parquet is written only at the end.

## Output and how good it is
- out/alpha.parquet: sid, date, src_epoch (exchange time, epoch s), rec_epoch (receive), alpha; one row per scored
  snapshot from 09:30:00 to 14:56:59, none stamped in the 11:30-13:00 break; no feature columns.
- The engine is graded against a replay, never against live. On 1130 a same-day replay matched PM live on every row
  key, ~97 % bit-identical, corr ~.9999 (the residual starts at 09:30 and decays: live receive-time stamping). On
  1202 / 1204 the replays do not reproduce 224's sig alpha (corr .69 / .89); the cause is open
  (PM_DAILY_PIPELINE.md S11).
- Which snapshots are scored: PM_QUIRKS.md 21. The engine's rows equal PM's apart from 26-65 PM-only rows a day (rule
  open). Families whose state advances in PM's output call (ZZJX, ZZXC) depend on that grid.

## Column truth: the LightGBM capture (research/pm_capture)
- PM's own 209-column input rows are recorded by an LD_PRELOAD shim (lgbm_capture.so) wrapping LightGBM's PUBLIC predict
  API; nothing of PM's or LightGBM's code is read or changed, calls are forwarded unchanged. Approved by the user.
- libregression.so imports LGBM_BoosterCreateFromModelfile, ..Free, ..PredictForMat, ..PredictForMatSingleRowFast,
  ..PredictForMatSingleRowFastInit, ..ResetParameter, LGBM_FastConfigFree (no plain ..SingleRow). lib_lightgbm.so carries
  no version string; it exports 75 LGBM_ symbols including all three predict entry points. FastInit's presence pins
  LightGBM >= 3.1, so the start_iteration signatures apply. Check the imports again before every capture run
  (`nm -D --undefined-only lib/libregression.so | grep LGBM_`); stop on any change.
- PM loads libCtePolicyBTE -> libregression -> lib_lightgbm with a LOCAL dlopen, so the shim cannot find the real
  functions through dlsym(RTLD_NEXT) (global scope only): it falls back to the loaded lib_lightgbm itself (RTLD_NOLOAD;
  name overridable with LGBM_CAPTURE_LIB) and aborts with a message if it still cannot resolve one. Without that
  fallback PM crashes with SIGSEGV at the first prediction. Build it with -Werror and check the .so exists: a failed
  build silently skips LD_PRELOAD.
- Run: `LGBM_CAPTURE_OUT=/work/pmrun/<D>/capture.bin LD_PRELOAD=/work/pmrun/<D>/lgbm_capture.so` added to the replay
  (about 6 GB and 4M calls per day). Grade with grade.py against the engine's matrix_<D>.parquet for the same day and
  inputs: it checks the rows line up with the replay's alpha before grading; only grade_<D>.tsv (per-column statistics)
  leaves 97.
- How PM predicts: LGBM_BoosterPredictForMat with nrow = 1, one call per row per fit (3 per row), from its ~20 worker
  threads, so records of different rows interleave in the capture. grade.py therefore groups each row's fits by identical
  input content and maps them to alpha.parquet by value (bit for bit), not by order.

## After updating crucible on 97
/work/crucible has no git: code arrives as an archive or a fetched branch. Build archives with
`git -c core.autocrlf=false archive` (Windows CRLF breaks patches). Unpack with `tar xzf --touch` and delete
research/engine/cpp/build after every update: archive mtimes can be older than an old binary, so run_cpp would not
rebuild. Python: /opt/anaconda3/envs/crucible/bin/python. Files pasted into the VDI must be ASCII (the RDP clipboard
rewrites other characters); check md5s.

## The engine's private constants (runtime_consts.tsv)
/work/crucible_data/private/runtime_consts.tsv (CRUCIBLE_RUNTIME_CONSTS) holds the cfg values the engine reads, one
`key<TAB>value` per line, numbers only; it never enters git. List-valued cfg keys (lvlIdxList, btsList, hls, ...) are
NOT in the original tsv: /work/crucible_data/private/flatten_lists.py appends them from /work/exec/cfg.json as one line
per element, `<term>.<key>.<i>` (0-based, list order), skipping keys already present (idempotent; backup
runtime_consts.tsv.pre_lists). Rerun it after any cfg change. String lists (zzqf2.q.forOut) are not flattened yet.
Messages out of the VDI carry key names and list lengths only, never values.
