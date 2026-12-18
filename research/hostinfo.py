"""What this container may really use: CPUs, memory, NUMA nodes, SIMD level, hugepages, the file system under a path.

``os.cpu_count()`` and ``std::thread::hardware_concurrency()`` report the HOST inside a Docker container, so a job that
sizes its pools from them oversubscribes a container limited by a cpuset or a CPU quota. Everything here reads the
container's own limits (Linux cgroup v1 / v2, sched_getaffinity, /proc, /sys) and is the one place a default thread
count or memory budget should come from. Stdlib only, so every research script can import it.

    python research/hostinfo.py                 print the profile as JSON
    python research/hostinfo.py --write PATH    also write it (e.g. /work/hostinfo.json)

Every reader takes ``root`` (default "/") so the tests can point it at a fake /proc and /sys.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
from pathlib import Path

GIB = 1 << 30


def _read(root: Path, rel: str) -> str | None:
    try:
        return (root / rel.lstrip("/")).read_text().strip()
    except OSError:
        return None


def parse_cpulist(s: str) -> list[int]:
    """'0-3,8,10-11' -> [0, 1, 2, 3, 8, 10, 11]."""
    out: list[int] = []
    for part in s.replace("\n", ",").split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            a, b = part.split("-", 1)
            out.extend(range(int(a), int(b) + 1))
        else:
            out.append(int(part))
    return sorted(set(out))


def allowed_cpus(root: Path = Path("/")) -> list[int]:
    """CPUs this process may run on: the affinity mask (live process) or the cgroup cpuset (fake root), else all online."""
    if root == Path("/") and hasattr(os, "sched_getaffinity"):
        return sorted(os.sched_getaffinity(0))
    for rel in ("sys/fs/cgroup/cpuset.cpus.effective", "sys/fs/cgroup/cpuset/cpuset.effective_cpus", "sys/fs/cgroup/cpuset/cpuset.cpus"):
        s = _read(root, rel)
        if s:
            return parse_cpulist(s)
    s = _read(root, "sys/devices/system/cpu/online")
    return parse_cpulist(s) if s else list(range(os.cpu_count() or 1))


def cpu_quota(root: Path = Path("/")) -> float | None:
    """CPUs' worth of time the cgroup quota grants (cgroup v2 cpu.max or v1 cfs quota / period); None = no quota."""
    s = _read(root, "sys/fs/cgroup/cpu.max")
    if s:
        q, _, p = s.partition(" ")
        if q != "max" and p:
            return int(q) / int(p)
        return None
    q = _read(root, "sys/fs/cgroup/cpu/cpu.cfs_quota_us") or _read(root, "sys/fs/cgroup/cpu,cpuacct/cpu.cfs_quota_us")
    p = _read(root, "sys/fs/cgroup/cpu/cpu.cfs_period_us") or _read(root, "sys/fs/cgroup/cpu,cpuacct/cpu.cfs_period_us")
    if q and p and int(q) > 0:
        return int(q) / int(p)
    return None


def usable_cpus(root: Path = Path("/")) -> int:
    """CPUs a pool should be sized to: the allowed set, cut to the quota (rounded down, at least 1)."""
    n = len(allowed_cpus(root))
    q = cpu_quota(root)
    if q is not None:
        n = min(n, max(1, math.floor(q)))
    return max(1, n)


def _meminfo(root: Path) -> dict[str, int]:
    out: dict[str, int] = {}
    for ln in (_read(root, "proc/meminfo") or "").splitlines():
        k, _, v = ln.partition(":")
        f = v.split()
        if f and f[0].isdigit():
            out[k] = int(f[0]) * (1024 if len(f) > 1 and f[1] == "kB" else 1)
    return out


def _cgroup_limit(root: Path) -> int | None:
    """The cgroup's memory limit in bytes, or None when there is none (v2 "max", v1 ~2^63)."""
    total = _meminfo(root).get("MemTotal", 0)
    for rel in ("sys/fs/cgroup/memory.max", "sys/fs/cgroup/memory/memory.limit_in_bytes"):
        s = _read(root, rel)
        if s and s != "max" and s.isdigit():
            v = int(s)
            if 0 < v < (total or v + 1):
                return v
    return None


def mem_limit(root: Path = Path("/")) -> int:
    """Bytes ordinary (malloc) memory may use: the cgroup limit if below the host's RAM, less the reserved hugepages.

    Static hugepages (HugePages_Total x Hugepagesize) are carved out of MemTotal and only serve explicit hugepage users
    (shm rings, prefaulted maps), so they are not there for a job's heap; 22 reserves 234 GB of its 1007 GB this way.
    """
    mi = _meminfo(root)
    total = mi.get("MemTotal", 0) - mi.get("HugePages_Total", 0) * mi.get("Hugepagesize", 0)
    cg = _cgroup_limit(root)
    return cg if cg is not None and cg < total else total


def mem_available(root: Path = Path("/")) -> int:
    """Bytes free for new work now: MemAvailable, cut to (limit - the cgroup's non-reclaimable use) when the cgroup has a
    limit. Only a real cgroup limit triggers the cut (hugepages alone make mem_limit < MemTotal), and the cgroup's
    inactive file cache counts as free, as MemAvailable counts it: memory.current includes the page cache."""
    avail = _meminfo(root).get("MemAvailable", 0)
    cg = _cgroup_limit(root)
    if cg is None:
        return avail
    for rel, stat, key in (("sys/fs/cgroup/memory.current", "sys/fs/cgroup/memory.stat", "inactive_file"),
                           ("sys/fs/cgroup/memory/memory.usage_in_bytes", "sys/fs/cgroup/memory/memory.stat", "total_inactive_file")):
        s = _read(root, rel)
        if s and s.isdigit():
            cache = 0
            for line in (_read(root, stat) or "").splitlines():
                k, _, v = line.partition(" ")
                if k == key and v.strip().isdigit():
                    cache = int(v)
            return max(0, min(avail, cg - (int(s) - cache)))
    return avail


def numa_nodes(root: Path = Path("/")) -> list[dict]:
    """[{node, cpus (allowed only), mem_bytes}] per NUMA node; one pseudo-node when /sys has none."""
    allowed = set(allowed_cpus(root))
    base = root / "sys/devices/system/node"
    nodes = []
    if base.is_dir():
        for d in sorted(base.glob("node[0-9]*"), key=lambda p: int(p.name[4:])):
            cpus = [c for c in parse_cpulist(_read(root, f"sys/devices/system/node/{d.name}/cpulist") or "") if c in allowed]
            m = re.search(r"MemTotal:\s+(\d+)\s*kB", _read(root, f"sys/devices/system/node/{d.name}/meminfo") or "")
            if cpus:
                nodes.append({"node": int(d.name[4:]), "cpus": cpus, "mem_bytes": int(m.group(1)) * 1024 if m else 0})
    if not nodes:
        nodes = [{"node": 0, "cpus": sorted(allowed), "mem_bytes": mem_limit(root)}]
    return nodes


def cpu_model_and_flags(root: Path = Path("/")) -> tuple[str, set[str], int]:
    """(model name, flags of the first CPU, threads per core) from /proc/cpuinfo."""
    model, flags, sib, cores = "", set(), 0, 0
    for ln in (_read(root, "proc/cpuinfo") or "").splitlines():
        k, _, v = ln.partition(":")
        k, v = k.strip(), v.strip()
        if k == "model name" and not model:
            model = v
        elif k == "flags" and not flags:
            flags = set(v.split())
        elif k == "siblings" and not sib:
            sib = int(v)
        elif k == "cpu cores" and not cores:
            cores = int(v)
    return model, flags, (sib // cores if sib and cores else 1)


def simd_level(flags: set[str]) -> str:
    """Return the widest SIMD level the CPU has: avx512 / avx2 / sse4.2 / base."""
    if {"avx512f", "avx512bw", "avx512vl"} <= flags:
        return "avx512"
    if {"avx2", "fma"} <= flags:
        return "avx2"
    if "sse4_2" in flags:
        return "sse4.2"
    return "base"


def hugepages(root: Path = Path("/")) -> dict:
    """Return the static hugepages (total / free / size) and the transparent-hugepage mode."""
    mi = _meminfo(root)
    thp = _read(root, "sys/kernel/mm/transparent_hugepage/enabled") or ""
    m = re.search(r"\[(\w+)\]", thp)
    return {"total": mi.get("HugePages_Total", 0), "free": mi.get("HugePages_Free", 0),
            "size_bytes": mi.get("Hugepagesize", 0), "thp": m.group(1) if m else "unknown"}


def fs_of(path: str, root: Path = Path("/")) -> dict:
    """Return the mount holding ``path`` (longest mount-point prefix in /proc/mounts): mount point, fs type, network or local."""
    best = ("/", "unknown", "")
    for ln in (_read(root, "proc/mounts") or "").splitlines():
        f = ln.split()
        if len(f) < 3:
            continue
        mp = f[1].replace("\\040", " ")
        if (path == mp or path.startswith(mp.rstrip("/") + "/")) and len(mp) >= len(best[0]):
            best = (mp, f[2], f[0])
    network = best[1] in {"nfs", "nfs4", "cifs", "smb3", "fuse.sshfs", "ceph", "glusterfs", "lustre"}
    return {"path": path, "mount": best[0], "fstype": best[1], "source": best[2], "network": network}


def default_threads(reserve: int = 2, root: Path = Path("/")) -> int:
    """Threads for one job that owns the box: usable CPUs minus ``reserve`` (at least 1)."""
    return max(1, usable_cpus(root) - reserve)


def duckdb_mem_default(share: float = 0.25, cap_gib: int = 48, root: Path = Path("/")) -> str:
    """Return a DuckDB memory_limit for one job when none is set: ``share`` of the container's memory, at most ``cap_gib``."""
    lim = mem_limit(root)
    if lim <= 0:  # no /proc/meminfo (not Linux): keep the old fixed default
        return f"{cap_gib}GB"
    return f"{max(1, min(cap_gib, int(lim * share / GIB)))}GB"


def profile(paths: tuple[str, ...] = ("/work", "/tmp"), root: Path = Path("/")) -> dict:
    """Return the whole host profile, JSON-ready."""
    model, flags, tpc = cpu_model_and_flags(root)
    return {
        "cpu_model": model,
        "threads_per_core": tpc,
        "allowed_cpus": len(allowed_cpus(root)),
        "cpu_quota": cpu_quota(root),
        "usable_cpus": usable_cpus(root),
        "simd": simd_level(flags),
        "mem_limit_gib": round(mem_limit(root) / GIB, 1),
        "mem_available_gib": round(mem_available(root) / GIB, 1),
        "numa": [{"node": n["node"], "cpus": len(n["cpus"]), "cpu_list": n["cpus"], "mem_gib": round(n["mem_bytes"] / GIB, 1)}
                 for n in numa_nodes(root)],
        "hugepages": hugepages(root),
        "fs": [fs_of(p, root) for p in paths],
    }


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--write", type=Path, help="also write the profile here")
    ap.add_argument("--path", action="append", default=[], help="report the file system under this path (repeatable)")
    a = ap.parse_args()
    p = profile(tuple(a.path) or ("/work", "/tmp"))
    s = json.dumps(p, indent=1)
    print(s)
    if a.write:
        a.write.write_text(s + "\n")


if __name__ == "__main__":
    main()
