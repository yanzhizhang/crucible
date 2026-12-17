# research/pm_daily -- PM replays, grading and daily tables on 97

Context: docs/PM_DAILY_PIPELINE.md (the day's chain, evidence items, error table), docs/PM_RUNTIME_RUN.md (rules of a
replay), docs/STATUS.md (the grade). 97 has no git: files arrive by archive or paste, md5-checked. Addresses are
never in these files: `/work/pmrun/dc/h224.txt` holds 224's, read-only use only, never `*.json5`.

## PM replays
| file | what |
|---|---|
| dc_day.sh | `dc_day.sh <D> <prev D> <live\|lake> [seed]`: copy exec, cfg date + dumpCpFile, 224 static files of D / prev, rings (live = a copy of 97's shm rings, lake = lake_rings.py), run PM under strace (open/openat), then ev_day.sh. Env: DUMPCP=0 (the graded capture comes from such a run), WRAP= (a tracer in place of strace), INDEX=, LOCK=, TMO= |
| pm_sandbox.sh | run inside `unshare -rn`: lo up, a chrono stand-in (chrono_sink.py), then the command |
| chrono_sink.py / chrono_frames.py | record / decode what PM sends to chrono in a sandboxed replay (TCP in the netns, or --uds for pmhost) |
| pmhost/ | our own stand-in for PM's policyserver_bin (OFFLINE / BTE): loads PM's libqtapi + libqtapibteimpl + policy, drives the lifecycle and the md Start / Next loop, seccomp (socket AF_UNIX only) + rlimits instead of unshare. qtapi_abi.hpp is filled from PM's own vtables before the first build; not validated yet. Probes: --trace-threads logs each thread PM creates (frames inside the policy, std::thread state vptr); --pool-workers N rewrites PM's hardcoded hAlpha pool size (20, cmp $0x14 at +0x14cc83) in memory |
| chain_days.sh | day-chained replays: each day's seed = the previous day's own dump with the 14 day keys zeroed (docs/specs/INPUTS.md) |
| cut_rings.py / cut_day.sh / cut_ema.py / cut_engine.sh | rings cut at a receive time -> PM's state at that moment; what PM does to carried Emas at load; the engine stopped at the same cuts |
| synth_rings.py (+ cases/) | hand-made rings from a small script file: unit tests of PM's runtime and the engine on a few records |
| pmtrace.c / pmtrace_read.py | ptrace probes on PM (int3 at function entries, entry instruction emulated, return via a dead-byte trampoline) -> 336-byte records -> parquet; dc_day.sh `WRAP=` runs PM under it. Single-step probes miss hits across threads: per-take joins only from single-stock replays |

## Evidence (PM_DAILY_PIPELINE.md section 3)
| file | what |
|---|---|
| ev_day.sh | evidence record `/work/pmrun/dc/<D>/evidence.txt`, one line per item |
| ev_ring.py | item 4 from the ring itself: ring day, per-index Wind id counts, suffix-less records |
| cmp_jz.py | dump vs answer / seed .jz: keys, identical share, per-family max rel err |
| m1.py, s5.sh | one-off checks behind M1 (lake-built 000300.SH vs the raw ring) and S5 (where chan.bin can come from) |

## Grading the engine
| file | what |
|---|---|
| grade_loop.sh / grade_loop_cmp.py | `grade_loop.sh <tag> [days]`: engine at the installed tree on each day of /work/gradeloop/days.tsv in parallel, graded against PM's capture, state vs the answer .jz; summary vs the previous tag. GL_SAVE_EVENTS / GL_DAYS skip the ring export (docs/PERF.md) |
| grade_par.sh | one grade_loop per env variant, in parallel |
| golden_check.py | guard: a grade run must not take a column off exact |
| scoreboard.py | docs/STATUS.md's per-column tables from a grade_loop run |
| engine_perf.py | one engine day under ResourceMonitor with the engine's profiler (docs/PERF.md) |
| static_match.py | PM's day-constant / stepped model columns and what they are bound to |
| fingerprint.py | PM's captured column vs the engine's, statistics only (shape, cadence, memory, time of day, scale, event response); see docs/README.md |

## Daily tables
| file | what |
|---|---|
| zzds_daily.py / zzds_daily_check.py | PM's daily ZZDS sampler values (o h l c ms msr mb vr) from the lake snapshots; synthetic self-test (docs/specs/STATIC_INPUTS.md) |
| trades_day.py | a day's trades of a stock list from the lake (both clocks, amount, side), for fitting daily sampler values |
| run_s_daily.py | the strategy's daily_csv (mb, vr, msr): the 22-day median of ZZDS daily values |
