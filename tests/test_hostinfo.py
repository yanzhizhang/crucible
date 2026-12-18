"""research/hostinfo.py and research/jobq.py on a fake /proc + /sys shaped like 22 (2 NUMA nodes, even / odd CPUs)."""

from __future__ import annotations

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "research"))
import hostinfo as H
import jobq as Q

GIB = 1 << 30


def _fake_root(tmp: Path, cpu_max: str | None = None, mem_max: str | None = None, cpuset: str | None = None) -> Path:
    """A fake root: 8 CPUs on 2 nodes (even / odd), 64 GiB RAM of which 8 GiB are reserved hugepages."""
    def w(rel: str, s: str) -> None:
        p = tmp / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(s)

    w("proc/meminfo", f"MemTotal: {64 * GIB // 1024} kB\nMemAvailable: {40 * GIB // 1024} kB\n"
                      f"HugePages_Total: 4096\nHugePages_Free: 1000\nHugepagesize: 2048 kB\n")
    w("proc/cpuinfo", "model name\t: Fake Xeon\nflags\t\t: sse4_2 avx2 fma avx512f avx512bw avx512vl\n"
                      "siblings\t: 8\ncpu cores\t: 4\n")
    w("proc/mounts", "overlay / overlay rw 0 0\nsrv:/nas /mnt/nas nfs4 rw 0 0\n/dev/x /work ext4 rw 0 0\n")
    w("sys/devices/system/cpu/online", "0-7")
    w("sys/devices/system/node/node0/cpulist", "0,2,4,6")
    w("sys/devices/system/node/node1/cpulist", "1,3,5,7")
    w("sys/devices/system/node/node0/meminfo", f"Node 0 MemTotal: {32 * GIB // 1024} kB\n")
    w("sys/devices/system/node/node1/meminfo", f"Node 1 MemTotal: {32 * GIB // 1024} kB\n")
    w("sys/kernel/mm/transparent_hugepage/enabled", "always [madvise] never")
    if cpu_max:
        w("sys/fs/cgroup/cpu.max", cpu_max)
    if mem_max:
        w("sys/fs/cgroup/memory.max", mem_max)
    if cpuset:
        w("sys/fs/cgroup/cpuset.cpus.effective", cpuset)
    return tmp


def test_cpulist() -> None:
    assert H.parse_cpulist("0-3,8,10-11") == [0, 1, 2, 3, 8, 10, 11]


def test_no_limits(tmp_path: Path) -> None:
    r = _fake_root(tmp_path)
    assert H.usable_cpus(r) == 8
    assert H.cpu_quota(r) is None
    assert H.mem_limit(r) == 56 * GIB  # 64 GiB less 8 GiB of reserved hugepages
    assert [n["cpus"] for n in H.numa_nodes(r)] == [[0, 2, 4, 6], [1, 3, 5, 7]]
    assert H.simd_level(H.cpu_model_and_flags(r)[1]) == "avx512"
    assert H.cpu_model_and_flags(r)[2] == 2
    assert H.hugepages(r)["thp"] == "madvise"


def test_quota_and_cpuset(tmp_path: Path) -> None:
    r = _fake_root(tmp_path, cpu_max="350000 100000", cpuset="0-5")
    assert len(H.allowed_cpus(r)) == 6
    assert H.usable_cpus(r) == 3  # 3.5 CPUs of quota, rounded down
    assert [n["cpus"] for n in H.numa_nodes(r)] == [[0, 2, 4], [1, 3, 5]]


def test_mem_cgroup(tmp_path: Path) -> None:
    r = _fake_root(tmp_path, mem_max=str(16 * GIB))
    assert H.mem_limit(r) == 16 * GIB
    assert H.duckdb_mem_default(root=r) == "4GB"


def test_mem_available_hugepages_no_cgroup_limit(tmp_path: Path) -> None:
    # 22's case: hugepages make mem_limit < MemTotal, memory.max is "max", memory.current counts the page cache
    r = _fake_root(tmp_path, mem_max="max")
    (r / "sys/fs/cgroup/memory.current").write_text(str(60 * GIB))
    assert H.mem_available(r) == 40 * GIB  # MemAvailable, not limit - current


def test_mem_available_cgroup_limit_counts_inactive_cache_free(tmp_path: Path) -> None:
    r = _fake_root(tmp_path, mem_max=str(16 * GIB))
    (r / "sys/fs/cgroup/memory.current").write_text(str(14 * GIB))
    (r / "sys/fs/cgroup/memory.stat").write_text(f"anon {4 * GIB}\ninactive_file {10 * GIB}\n")
    assert H.mem_available(r) == 12 * GIB  # 16 - (14 - 10)


def test_fs(tmp_path: Path) -> None:
    r = _fake_root(tmp_path)
    assert H.fs_of("/mnt/nas/DataYes", r)["network"] is True
    assert H.fs_of("/work/lake", r) == {"path": "/work/lake", "mount": "/work", "fstype": "ext4", "source": "/dev/x",
                                        "network": False}


def test_jobq_fits_and_node() -> None:
    free_total = {"cores": 40, "mem": 400}
    free_node = {0: {"cores": 24, "mem": 200}, 1: {"cores": 16, "mem": 200}}
    assert Q.fits({"cores": 20, "mem_gib": 160, "numa": True}, free_total, free_node) == (True, 0)
    assert Q.fits({"cores": 30, "mem_gib": 160, "numa": True}, free_total, free_node) == (True, None)  # spans both
    assert Q.fits({"cores": 50, "mem_gib": 10, "numa": False}, free_total, free_node) == (False, None)
    assert Q.pick_node(free_node, 20, 300) is None


@pytest.mark.parametrize("numactl", [True, False])
def test_jobq_wrap_env(monkeypatch: pytest.MonkeyPatch, numactl: bool) -> None:
    monkeypatch.delenv("CRUCIBLE_DUCKDB_MEM", raising=False)
    monkeypatch.setattr(Q.shutil, "which", lambda name: "/usr/bin/numactl" if numactl else None)
    job = {"name": "x", "cmd": "echo hi", "cores": 6, "mem_gib": 20, "numa": True, "nice": 10, "env": {"A": "1"},
           "stage": [["/mnt/nas/d", "/work/cache/d"]]}
    nodes = [{"node": 0, "cpus": [0, 2]}, {"node": 1, "cpus": [1, 3]}]
    argv = Q.wrap(job, 1, nodes)
    assert argv[:3] == ["nice", "-n", "10"]
    assert (argv[3:6] == ["numactl", "--cpunodebind=1", "--membind=1"]) if numactl else (argv[3:6] == ["taskset", "-c", "1,3"])
    assert argv[-1] == "rsync -a /mnt/nas/d/ /work/cache/d/ && echo hi"
    env = Q.job_env(job, 1)
    assert env["POLARS_MAX_THREADS"] == "6"
    assert env["OMP_NUM_THREADS"] == "6"
    assert env["CRUCIBLE_DUCKDB_MEM"] == "14GB"
    assert env["CRUCIBLE_PIN"] == "1"
    assert env["A"] == "1"
