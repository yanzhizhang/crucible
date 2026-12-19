# Using each host's hardware (CPU, memory, NUMA, SIMD, disk)

Every job sizes itself from the container it runs in, not from the host it happens to see. Inside Docker,
`os.cpu_count()` and `std::thread::hardware_concurrency()` report the HOST, so pools sized from them oversubscribe a
container limited by a cpuset or a CPU quota. Three pieces do this:

| piece | what it does |
| --- | --- |
| `research/hostinfo.py` (Python, stdlib only) | the host profile: usable CPUs (affinity / cpuset cut to the cgroup quota), memory (cgroup limit, less reserved static hugepages), NUMA nodes and their CPUs, SIMD level, hugepages, whether a path is on a network mount. `python research/hostinfo.py --write /work/hostinfo.json` |
| `research/engine/cpp/hostinfo.hpp` | `crucible::usable_cpus()`, the C++ twin; the engine's default thread count |
| `research/jobq.py` | the job queue: admits a job only while its declared cores and GiB fit what is free, binds `--numa` jobs to one node, caps every library pool to the job's cores, rsyncs `--stage` inputs to local disk first |

Defaults that now come from the profile (an explicit flag or env var still wins): `run_cpp.py --threads` (usable CPUs
- 2), the decoders' `--workers`, `CRUCIBLE_DUCKDB_MEM` (a quarter of the container's memory, at most 48 GB; jobq sets
70 % of the job's own memory), the engine binary's default threads.

## The queue

    python research/jobq.py run /work/jobq &                       # one runner per host
    python research/jobq.py add /work/jobq --name wide_0818 --cores 24 --mem 170 --numa --nice 15 -- \
        python research/engine/run_cpp.py --date 20260818 --universe all ... --threads 24
    python research/jobq.py ls /work/jobq                           # Q/status.tsv: free cores / GiB per node

Declare what the job really uses (cores = its threads, mem = its peak RSS). The runner also subtracts what runs OUTSIDE
the queue (1-minute load average beyond its own jobs, memory gone from MemAvailable; `--ignore-external` turns that
off), so hand-started jobs are not oversubscribed. It keeps `--reserve-cores`
(default 2) and `--reserve-mem` (default 32 GiB) for the system. Lower `--prio` runs first; a big job that has waited
past `--starve-min` stops smaller ones from overtaking it.

## NUMA

A memory-bound job (the wide engine run, ~160 GB) loses time when its threads sit on one socket and its pages on the
other. `--numa` binds the job to one node: `numactl --cpunodebind --membind` when numactl is installed, else
`taskset` on the node's CPUs. The engine (CRUCIBLE_PIN=1, set by the queue) pins its workers and lets each worker
first-write its own buffers, so with the CPUs bound the pages land on that node without `--membind`.

Measured on 22 (2026-12-16, wide engine run 0820, `--threads 24`, idle machine): unbound 744 s, bound to one node
(taskset) 804 s, same maxrss 163 GiB. Binding was 8 % slower, so do not pass `--numa` to wide runs on 22.

## SIMD

The default build is portable `-O2 -ffp-contract=off`. `cmake -DCRUCIBLE_NATIVE=ON` adds `-march=native` (AVX2 /
AVX-512 where present). Use a native build only after `golden_check check` passes on it on that host, and build it on
each host: a binary built for AVX-512 crashes on a CPU without it.

Measured on 22 (2026-12-16, 1208 HS300, 12 threads): default 273 s, native 386 s (load differed), and 1 of 4 output
files changed bytes, so golden_check failed. Keep CRUCIBLE_NATIVE OFF on 22.

## Disk

`hostinfo.fs_of(path)` says whether a path is a network mount. Heavy, repeated reads belong on local disk: stage a
network input with `jobq add --stage SRC:DST` (rsync before the command).

## Hosts

| host | CPU | memory | notes |
| --- | --- | --- | --- |
| 22 | 2 x Xeon Gold 6248R, 24 cores / 48 threads per socket, 96 logical CPUs; 2 NUMA nodes = even / odd CPUs; L3 35.75 MB per socket; AVX-512 (F CD BW DQ VL VNNI) | 1007 GB, of which 234 GB are static hugepages (shm rings), so ~770 GB for jobs; no cgroup CPU or memory limit | /work = local SSD (overlay); the tick NAS is NFS and can stall: keep heavy reads on /work; numactl not installed (taskset is) |

Budget on 22 (keep the load at or under ~90): at most 4 PM exec replays (~10 CPUs each), 2 wide engine runs at
`--threads 24`, one per NUMA node, HS300 grade runs at 8-16 threads in what is left, 1 lake build.

CPU placement on 22: our jobs use the HIGH-numbered CPUs and leave CPUs 0-7 to the system (IRQs, kernel threads,
interactive shells). Fill from the top down:
- pmhost: `--cpu-base` blocks of 24 from the top, 74 first, then 50, then 26 (PM pins to base .. base+21); never 2.
- everything else (engine, tickaudit, probes): `taskset -c 8-95`, or a narrower block counted down from 95.
- jobq: give it the cpuset 8-95.
Both NUMA nodes interleave (even / odd), so a top-down block spans both nodes.
