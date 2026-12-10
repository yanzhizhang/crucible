# Performance log

Performance is a first-class requirement of the PM-reproduction track. Every heavy step runs
under `bench.resmon.ResourceMonitor`, which appends one row per run to
`/work/crucible_data/bench/history.parquet` (wall time, per-core CPU, peak RSS of the process
tree, read throughput, GPU when present). This file records the decisions those numbers drove.

## Machines

| machine | CPU | RAM | GPU | notes |
|---|---|---|---|---|
| dev box (Windows + WSL2 Ubuntu 26.04) | i5-10500, 6C/12T | 15.7 GB host, **11 GB + 8 GB swap for WSL** (was 7 GB until 2026-09-29) | Intel UHD 630 only, no CUDA | raw dumps live on `C:` and are read through the 9p `/mnt/c` mount |
| 97 (intranet) | 384 cores | 1.5 TB | not used | runs every engine grade; the only writable intranet host |

GPU paths (LightGBM CUDA, cudf-polars, CuPy) cannot be validated on the dev box.

## W1 -- decode one day of feitu v3 dumps

Input: ~29 GB of zstd capnp per day (order 12 GB, quotation 11 GB, transaction 6.9 GB,
index 0.1 GB), one file per minute per stream. `research/decode_feitu_day.py` now also reads the
TickRepository archive (one file per stream, day and exchange) and multi-day folders
(`<root>/v3_<kind>/YYYY_MM_DD/`); the numbers below are for minute dumps.

### Python (pycapnp) vs C++ (kernels/, nanobind)

One busy minute (10:30, 20260615), single thread, decode + read every field:

| stream | records | pycapnp | C++ kernel | speed-up |
|---|---:|---:|---:|---:|
| order | 1.61 M | 0.15 M rec/s | 1.40 M rec/s | ~9x |
| transaction | 0.98 M | 0.16 M rec/s | 1.60 M rec/s | ~10x |
| quotation (10-level book) | 0.18 M | -- | 0.35 M rec/s | |

The C++ numbers include zstd decompression; pycapnp's exclude it. Field-by-field parity of the
two decoders was checked on 200k order records and 1k quotation books (identical).

Decision: pycapnp would need several hours per day single-threaded (~6.9e8 records), so the
C++ kernel is the production decoder. It streams zstd (the decompressed minute never exists in
memory whole) and releases the GIL, so a Python thread pool scales it across cores.

### Full day, C++ kernel + pyarrow Parquet writer

| day | threads | stream | records | wall | CPU avg | RSS peak | read |
|---|---:|---|---:|---:|---:|---:|---:|
| 20260615 | 12 | order | 378.2 M | 145 s | 66% | 4.2 GB | 79 MB/s |
| 20260615 | 12 | transaction | 248.4 M | 98 s | 62% | 4.3 GB | 72 MB/s |
| 20260615 | 12 | quotation | 57.1 M | 133 s | 61% | 2.7 GB | 79 MB/s |
| 20260615 | 12 | index | 3.5 M | 3 s | 38% | 0.6 GB | 41 MB/s |
| 20260805 | 8 | order | 382.5 M | 204 s | 54% | 3.0 GB | 54 MB/s |
| 20260805 | 8 | transaction | 246.7 M | 105 s | 39% | 2.9 GB | 67 MB/s |
| 20260805 | 8 | quotation | 56.0 M | 139 s | 37% | 1.8 GB | 70 MB/s |

A whole day decodes in about 6.5 minutes (target was 30).

**Bottleneck: reading from the Windows drive, not CPU.** CPU never saturates while read
throughput sits at 55-80 MB/s, the practical ceiling of WSL's 9p mount under parallel reads.
Next steps, in order of payoff:
1. Keep raw dumps on the WSL ext4 disk (`/work`), or decode on the machine that holds them
   (97 / the colo box) -- expected to lift the ceiling to NVMe speed and make it CPU-bound.
2. Then profile the kernel with `perf` (packed-capnp unpacking is the likely hotspot).

### Memory

WSL saw 7 GB at the time. The open-of-day minute files are up to 224 MB compressed (~20 M records), so
decoding with 12 threads unbounded ran the VM out of memory. Fixes now in place:

* streaming zstd input in the kernel (no whole-file decompressed buffer; reads chunked, because
  9p fails very large single reads with ENOMEM);
* a weighted memory budget in `research/decode_feitu_day.py` (5x compressed size per task,
  `--mem-frac`, default 60% of available memory, largest files scheduled first);
* quality-check latency quantiles from a log-binned histogram instead of an exact quantile
  over a 3e8-row column (which was OOM-killed).

## W0 -- quality gate on one day

Peak RSS per check, 20260615 (6.9e8 records), measured one check per process:

| check | before | after | fix |
|---|---:|---:|---|
| book sanity (crossed top of book) | 6.1 GB | 0.4 GB | per-file evaluation; polars does not stream `arr.get` on fixed-size lists, so a whole-day scan materialised both 10-level books |
| sequence contiguity | 2.1 GB | 2.1 GB | rewritten as two streaming passes with a `uint8` presence counter per channel (no sort); peak now bounded by the id range, not the file layout |
| latency (order stream) | -- | 2.2 GB | log-binned histogram instead of exact quantiles (the exact version was OOM-killed) |
| trade prices vs limits | -- | 3.3 GB | largest remaining; streaming join of 2.5e8 trades |

Whole run: 5.5 GB -> 3.3 GB peak, ~250 s, CPU ~80-95%. The book check is now single-threaded
(24 s); parallelising it over files is the next easy win.

## W2 -- 1-minute bars

Per-minute-file partial aggregation (first/last carried with their `(exchange_ts, seq)` keys),
merged at the end: 80-96 s per day, 2.4-3.3 GB peak, 1.23 M bar rows (5,189 stocks x 238 slots).
Validated: end-of-day volume identity exact for every stock, amount relative error 2e-15, bar
close equals the last snapshot price.

Two WSL service crashes (`Wsl/Service/E_UNEXPECTED`) happened while heavy jobs from two
workstreams shared the 7 GB VM. Raising the WSL memory limit in `.wslconfig` (host has
15.7 GB) was done on 2026-09-29: `memory=11GB`, `swap=8GB`, `autoMemoryReclaim=gradual`.

## Classify after aggregating (2026-09-29)

The stock filter (`is_a_share`, a string test on the 6-digit code) applied per row before a
`group_by` over 2.5e8 trades cost **8.5 GB / 80 s** for the TDX cross-check; moving it after
the aggregation (5e3 symbols) made it **2.1 GB / 19 s** with identical results. Same change in
the three quote-side checks. Whole quality run on 20260615: **7.6 GB -> 2.4 GB** peak.
Rule: never evaluate a derived per-row predicate that only depends on the group key before a
large `group_by` -- aggregate on the key, then filter the groups.

## Grading on 97 -- engine + grade.py per day

One grade = `run_cpp.py` (C++ engine, matrix of the 209 model columns) then
`research/pm_capture/grade.py` against PM's capture. Measured on 1204 (300 stocks, 7.7e7
events) with `research/pm_daily/engine_perf.py`, which runs the engine under ResourceMonitor
with `CRUCIBLE_PROFILE=1` (CPU seconds per family block).

### Engine threads

| --threads | engine | wall incl. ring export |
|---|---|---|
| 16 | 145 s | 227 s |
| 32 | 78 s | 161 s |
| 64 | 62 s | 145 s |
| 128 | 64 s | 146 s |

Stocks are the unit of parallelism, so the engine plateaus at about 64 threads: the largest
stock is the critical path. More throughput comes from running more days or more variant
sets at once, not from more threads per run (at 128 threads the run averages 5 % of the
384 cores). Peak RSS of the process tree is 66 GB at every thread count: that is the ring export; scoring
itself holds about 9.5 GB.

### Where the CPU goes (one day, 2160 CPU s)

Scored rows 1773 s, event handling 387 s. The hot family blocks: zzxt 431 s, zzyj 429 s,
zzor 265 s (together 52 %), zzhi 120 s, zzie 86 s, zzag 55 s, zzbs 45 s. Engine speed work
starts with those three.

### Latency of one event and one row (CRUCIBLE_LAT=1)

The live question is the tail, not the sum. 47cb83b, 300 stocks, 97:

| day | what | n | p50 | p90 | p99 | p99.9 | max |
|---|---|---|---|---|---|---|---|
| 1203 | one event | 59.7e6 | 1.2 us | 14.3 | 49.2 | 90.1 | 4.4 ms |
| 1203 | one scored row (209 columns) | 1.37e6 | 426 us | 1442 | 2884 | 5767 | 18.2 ms |
| 1204 | one event | 77.3e6 | 1.0 us | 14.3 | 45.1 | 90.1 | 5.0 ms |
| 1204 | one scored row | 1.39e6 | 426 us | 1311 | 2621 | 4194 | 8.6 ms |

CPU at 47cb83b, 1203: 1132 s (rows 827 s, events 305 s); zzhi 137 s, zzie 100 s, zzyj 90 s, zzag 74 s, zzbs 44 s, zzor 40 s,
zzri 21 s, zzxt 20 s. zzxt / zzor / zzlk fell from 431 / 265 s when they stopped walking the book per term (03c3c9b).

After f87b628 (zzhi without sorts), 8ffd89d, 1203: 1017 s (rows 713 s); zzhi 137 -> 46 s; row p50 360 us, p99 2359, max 7.3 ms.

The flat book (hob_flat, the default since it graded bit-identical over the whole matrix on both days), 1204, each
run alone on the box:

| run | wall | event p50 / p99 / p99.9 / max | row p50 / p90 / p99 / p99.9 / max | peak RSS |
|---|---|---|---|---|
| node book, 16 threads (two days at once) | - | 1.2 / 45.1 / 90.1 us / 5.0 ms | 360 / 1049 / 2359 / 3408 us / 6.0 ms | - |
| flat, 16 threads | 53.0 s | 1.0 / 22.5 / 49.2 us / 6.4 ms | 295 / 852 / 1835 / 2884 us / 5.3 ms | 9.8 GB |
| flat, 64 threads on one NUMA node (taskset) | 24.4 s | 1.0 / 22.5 / 49.2 / 4.9 ms | 295 / 852 / 1835 / 2884 / 5.7 ms | 10.4 GB |
| + CRUCIBLE_PIN=1 | 24.9 s | 1.0 / 22.5 / 49.2 / 4.5 ms | 295 / 852 / 1966 / 3146 / 5.6 ms | 10.4 GB |
| + CRUCIBLE_PREFAULT=1 | 24.8 s | 1.2 / 22.5 / 49.2 / 5.6 ms | 295 / 852 / 1966 / 3146 / 8.4 ms | 15.2 GB |

The flat book halves the event tail (p99 45 -> 22.5 us) and takes a fifth off the row. Pinning and prefault move
nothing beyond one histogram bucket in this batch run, and prefault costs 4.9 GB and a worse row maximum: both stay
off. They are knobs that only cut jitter, never a result: CRUCIBLE_PIN=1 (worker i on the i-th allowed CPU; give two
runs on one box different `taskset` lists), CRUCIBLE_PREFAULT=1 (no malloc trim / mmap; the flat book sized for the
day and its pages written before the first event). Their case is a live process with idle gaps between events, which
a batch replay at full speed does not show.

### Left on the table: faster, but the last bits change

Marked `PERF, changes the last bits` at the site. Each replaces a per-row pass over every resting order by state kept as
the book moves; the sums are then added in another order, so a float32 output can differ in its last place. To be judged
with a tolerance (relative 1e-6), not by exact equality, and kept behind a knob until then.
- zzyj: all = count x now - sum(arrival); the size buckets from size-sorted prefix sums.
- zzie (by_qty terms): age buckets by two binary searches per level over prefix sums.
- zzag: the age moments from count, sum(t), sum(t^2).
Done exactly (2026-12-10): zzag, zzie and zzyj walk each side once per row and keep per-level running sums that every
term reads at its last level (zzag also computes its moments once instead of once per term); the running sums are the
same additions in the same order as one walk per term, so the outputs are bit-identical. zzyj terms with their own live
band still walk. The O(1)-per-row forms above stay the tolerance-judged next step.
Measured on 97, 1204 (50d0bb7 vs 13f8c5f, matrix bit-identical, all seven days golden): stocks 660 -> 568 CPU s, scored
rows 548 -> 455 s; zzie 91.4 -> 18.1 s, zzyj 71.7 -> 64.4 s, zzag 52.5 -> 41.8 s. Events 113 s unchanged. The flat book
copy (108 s) is now the largest single item.
Flat book, incremental (de37cfc; 97, 1204, same binary with CRUCIBLE_FLAT_INC=0 vs default, matrix bit-identical):
flat book copy 126.9 -> 38.8 s, scored rows 474 -> 380 s, stocks 587 -> 492 CPU s. Each hob_flat level carries a version stamped on every change to its live
orders; book_flat copies an unchanged level's orders from the previous build instead of walking its queue. Full walk on
another book, after a revive, or while (or since) a slot is queued twice. tests/hob_diff.cpp `flat` compares it with a
full build every 1..6 events: 1.5M builds over all book modes equal word for word. CRUCIBLE_FLAT_INC=0 = full walk.
Exact, and still to do: zzor / zzlk terms in one pass (a shorter term's sum is a prefix of the same additions);
a size-indexed count tree per side for the all-level count terms. The row is now zzie 99 s, zzyj 85 s, zzag 74 s (the
three age-sum families above), zzhi 46 s, zzbs 43 s, zzor 40 s of 713 s.

### Fixed costs and how they are skipped

- Ring export: 64 s per run regardless of threads. `GL_SAVE_EVENTS=<dir>` makes grade_loop
  save each day's export once; `GL_DAYS=<days list with --events-from <dir>/<day>>` reruns
  read it instead. A run from saved events is bit-identical to the exporting run (all 209
  columns). The saved exports take about 9 GB per day.
- grade.py: 77 s -> 8.2 s, byte-identical output. 57 s of the 77 s were the Spearman rank
  (argsort per column); columns are graded on a 32-thread pool. Reading PM's capture was
  never the cost: it is cached as columnar Parquet (`capture.bin.pm.parquet`) on first use.

### Sweeps: one pass, many parameter sets

- `CRUCIBLE_VARIANTS="fam@tag:K=V,K=V;..."` builds extra instances of a family under knob
  overrides inside the same run; their columns are `<col>@<tag>`, after the model columns,
  graded against PM's `<col>`. A sweep of N values costs one day pass plus N family
  instances, instead of N full runs (each paying the 64 s export and all other families).
  Measured: 67 variants of 8 families in one 1204 run, 283 s engine total, base columns
  bit-identical to a run without variants, variant columns bit-identical to the same knobs
  run alone.
  A family qualifies when it reads every knob through `knob()` in its constructor and has a
  `variant_name<F>`. Variant instances get only the five generic hooks, so columns that need
  other hooks (zzjx's zzsf.c / d, zzuc's zzhx.d) are not valid there.
- `research/pm_daily/grade_par.sh <days> <tag[:ENV=..]> ...` builds once and runs one
  grade_loop per spec in parallel, for knobs that cannot be variants.
- Days run in parallel inside grade_loop already.
