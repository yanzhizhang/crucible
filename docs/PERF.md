# Performance

Performance is a first-class requirement of the PM-reproduction track. Every heavy step runs
under `bench.resmon.ResourceMonitor`, which appends one row per run to
`/work/crucible_data/bench/history.parquet` (wall time, per-core CPU, peak RSS of the process
tree, read throughput, GPU when present). This file holds the current numbers, how they are
measured, and the rules they led to.

## Machines

| machine | CPU | RAM | GPU | notes |
|---|---|---|---|---|
| dev box (Windows + WSL2 Ubuntu 26.04) | i5-10500, 6C/12T | 15.7 GB host, **11 GB + 8 GB swap for WSL** (`.wslconfig`: `autoMemoryReclaim=gradual`) | Intel UHD 630 only, no CUDA | raw dumps live on `C:` and are read through the 9p `/mnt/c` mount |
| 97 (intranet) | 384 cores | 1.5 TB | not used | runs every engine grade; the only writable intranet host |

GPU paths (LightGBM CUDA, cudf-polars, CuPy) cannot be validated on the dev box. On the dev box run one heavy job at a
time: two at once have crashed the WSL service.

## Engine on 97 (research/engine/cpp) -- one graded day

One grade = `run_cpp.py` (C++ engine, matrix of the 209 model columns) then `research/pm_capture/grade.py` against
PM's capture (or `run_cpp --grade`, the engine grading in place). Measured on 1204 (300 stocks, 7.7e7 events) with
`research/pm_daily/engine_perf.py`: the engine under ResourceMonitor with `CRUCIBLE_PROFILE=1` (CPU seconds per family
block) and `CRUCIBLE_LAT=1` (latency histograms). Measure on a quiet machine.

### Wall time and latency (flat book = the default, hob_flat)

| run | wall | event p50 / p99 / p99.9 / max | row p50 / p90 / p99 / p99.9 / max | peak RSS |
|---|---|---|---|---|
| 16 threads | 53.0 s | 1.0 / 22.5 / 49.2 us / 6.4 ms | 295 / 852 / 1835 / 2884 us / 5.3 ms | 9.8 GB |
| 64 threads on one NUMA node (taskset) | 24.4 s | 1.0 / 22.5 / 49.2 us / 4.9 ms | 295 / 852 / 1835 / 2884 us / 5.7 ms | 10.4 GB |
| + CRUCIBLE_PIN=1 | 24.9 s | 1.0 / 22.5 / 49.2 us / 4.5 ms | 295 / 852 / 1966 / 3146 us / 5.6 ms | 10.4 GB |
| + CRUCIBLE_PREFAULT=1 | 24.8 s | 1.2 / 22.5 / 49.2 us / 5.6 ms | 295 / 852 / 1966 / 3146 us / 8.4 ms | 15.2 GB |

(Measured before the two exact speedups below; they cut CPU per row further.)
- Stocks are the unit of parallelism, so the engine plateaus at about 64 threads: the largest stock is the critical
  path. More throughput comes from running more days or more variant sets at once, not from more threads per run.
- Against the node book (hob.hpp) the flat book halves the event tail (p99 45 -> 22.5 us) and takes a fifth off the row.
- CRUCIBLE_PIN (worker i on the i-th allowed CPU) and CRUCIBLE_PREFAULT (no malloc trim / mmap; the flat book sized for
  the day and its pages written first) move nothing in a batch replay and prefault costs 4.9 GB: both stay off. They
  only cut jitter, never change a result; their case is a live process with idle gaps between events.

### Where the CPU goes, and the exact speedups

Both keep the matrix bit-identical (all golden days):
- 50d0bb7 (vs 13f8c5f): zzag, zzie and zzyj walk each side once per row and keep per-level running sums that every term
  reads at its last level (zzag also computes its moments once instead of once per term); the same additions in the same
  order as one walk per term. Stocks 660 -> 568 CPU s, scored rows 548 -> 455 s; zzie 91.4 -> 18.1 s, zzyj 71.7 -> 64.4 s,
  zzag 52.5 -> 41.8 s. Events 113 s unchanged. zzyj terms with their own live band still walk.
- de37cfc (incremental flat book; same binary, CRUCIBLE_FLAT_INC=0 vs default): flat book copy 126.9 -> 38.8 s, scored
  rows 474 -> 380 s, stocks 587 -> 492 CPU s. Each hob_flat level carries a version stamped on every change to its live
  orders; book_flat copies an unchanged level's orders from the previous build instead of walking its queue. Full walk on
  another book, after a revive, or while (or since) a slot is queued twice. tests/hob_diff.cpp `flat` compares it with a
  full build every 1..6 events: 1.5M builds over all book modes equal word for word.

Still to do, exact: zzor / zzlk terms in one pass (a shorter term's sum is a prefix of the same additions); a
size-indexed count tree per side for the all-level count terms.

Faster, but the last bits change (marked `PERF, changes the last bits` at the site; to be judged with a relative 1e-6
tolerance and kept behind a knob): each replaces a per-row pass over every resting order by state kept as the book moves.
- zzyj: all = count x now - sum(arrival); the size buckets from size-sorted prefix sums.
- zzie (by_qty terms): age buckets by two binary searches per level over prefix sums.
- zzag: the age moments from count, sum(t), sum(t^2).

### Fixed costs and how they are skipped

- Ring export: 64 s per run regardless of threads, 66 GB peak RSS (scoring itself holds about 10 GB).
  `GL_SAVE_EVENTS=<dir>` makes grade_loop save each day's export once; `GL_DAYS=<days list with --events-from
  <dir>/<day>>` reruns read it instead. A run from saved events is bit-identical to the exporting run (all 209
  columns). The saved exports take about 9 GB per day.
- grade.py: 8.2 s. The Spearman rank (argsort per column) is the cost; columns are graded on a 32-thread pool. PM's
  capture is cached as columnar Parquet (`capture.bin.pm.parquet`) on first use.

### Sweeps: one pass, many parameter sets

- `CRUCIBLE_VARIANTS="fam@tag:K=V,K=V;..."` builds extra instances of a family under knob
  overrides inside the same run; their columns are `<col>@<tag>`, after the model columns,
  graded against PM's `<col>`. A sweep of N values costs one day pass plus N family
  instances, instead of N full runs. Measured: 67 variants of 8 families in one 1204 run, base columns
  bit-identical to a run without variants, variant columns bit-identical to the same knobs run alone.
  A family qualifies when it reads every knob through `knob()` in its constructor and has a
  `variant_name<F>`. Variant instances get only the five generic hooks, so columns that need
  other hooks (zzjx's zzsf.c / d, zzuc's zzhx.d) are not valid there.
- `research/pm_daily/grade_par.sh <days> <tag[:ENV=..]> ...` builds once and runs one
  grade_loop per spec in parallel, for knobs that cannot be variants.
- Days run in parallel inside grade_loop already.

## Engine day on the lake (run_cpp --lake) -- where a chain day's time goes, and the exact speedups

Measured on 22, TWE chain day 1103 (xtp, 82 M events, 300 stocks, 16 threads, box under load): export 220 s, engine
binary 24.7 s, the rest 13 s, total 258 s. The export (``lake.load_events`` + the previous-day inputs) dominates, so the
speedups go there. Every change keeps the engine's input bytes and outputs identical; the gate for each is
events.bin / levels.bin / state.json md5 equal before and after on two days.

| change | commit | why the result cannot change |
|---|---|---|
| state.json gzip level 9 -> 6 | 75ce378 | gzip is lossless: identical bytes after gunzip; only the .gz differs |
| per-stage timing line in load_events (stderr) | be6555f | prints only |
| recv(): row / non-null counts from the parquet footer (parquet_metadata null_count) instead of a full column scan | 2b53c13 | the same whole-file counts; falls back to the scan if a row group lacks the statistic |
| day_hl (zzeg channel, 3 previous days, 2 full tick-file scans each), eg_open's two previous days of snapshots, and missed() cached under <lake>_derived (CRUCIBLE_LAKE_CACHE; =off disables) | 2b53c13 | the stored frame IS the query result; the key includes every input file's path, size and mtime and the sid set, so a rebuilt lake day misses the cache |

Next, once the stage line shows the split: the main events query (ORDER BY sid, ls, kind, sq, s over ~82 M rows) and the
depth query. Raising CRUCIBLE_DUCKDB_THREADS is only safe after the md5 gate on several days: rows that tie on every
ORDER BY key (the kind-4 index price and index amount rows share stamp and NULL sq) may come out in a different order
with more threads. The engine binary itself scales with --threads (stocks are independent; plateau ~64 threads).

## Early pipeline (dev box): decoders, quality gate, bars

### Decode one day of feitu v3 dumps (kernels/, research/decode_feitu_day.py)

Input: ~29 GB of zstd capnp per day (order 12 GB, quotation 11 GB, transaction 6.9 GB, index 0.1 GB), one file per
minute per stream; the script also reads the TickRepository archive (one file per stream, day and exchange) and
multi-day folders.

- The C++ kernel (nanobind, streaming zstd, GIL released) is the decoder: ~9-10x pycapnp per thread (order 1.40 M
  rec/s, transaction 1.60 M, 10-level quotation 0.35 M, zstd included). Field-by-field parity with pycapnp was checked
  on 200k order records and 1k books.
- A whole day (~6.9e8 records) decodes in about 6.5 minutes with 8-12 threads, 3-4 GB peak.
- The bottleneck is reading from the Windows drive (55-80 MB/s, the 9p ceiling), not CPU. Keep raw dumps on the WSL
  ext4 disk (`/work`) or decode where they live.
- Memory: reads are chunked (9p fails very large single reads with ENOMEM); a weighted memory budget (5x compressed
  size per task, `--mem-frac`, default 60 % of available memory, largest files first).

### Quality gate on one day (research/md_quality/run.py)

20260615 (6.9e8 records): about 2.4 GB peak, ~250 s. Rules that got it there:
- Book sanity per file: polars does not stream `arr.get` on fixed-size lists, so a whole-day scan materialises both
  10-level books (6.1 GB -> 0.4 GB).
- Sequence contiguity as two streaming passes with a `uint8` presence counter per channel (no sort).
- Latency quantiles from a log-binned histogram, not an exact quantile over a 3e8-row column (OOM).
- Classify after aggregating: never evaluate a per-row predicate that only depends on the group key (e.g. `is_a_share`
  on the code) before a large `group_by` -- aggregate on the key, then filter the groups (8.5 GB / 80 s -> 2.1 GB / 19 s,
  identical results).

### 1-minute bars (research/build_bars_from_l2.py)

Per-minute-file partial aggregation (first / last carried with their `(exchange_ts, seq)` keys), merged at the end:
80-96 s per day, 2.4-3.3 GB peak, 1.23 M bar rows (5,189 stocks x 238 slots). Validated: end-of-day volume identity
exact for every stock, amount relative error 2e-15, bar close equals the last snapshot price.
