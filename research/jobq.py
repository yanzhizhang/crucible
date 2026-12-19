"""A resource-accounting job queue for one host: admit a job only while its cores and memory fit what is free.

Replaces the per-lane qrun / xargs scripts that each hard-coded "at most N at once": every job declares what it needs
(cores, GiB, whether it wants one NUMA node) and the runner packs them into the host profile (research/hostinfo.py),
so the same queue uses 22, 98 or any other container fully without oversubscribing it. Stdlib only.

    python research/jobq.py add  Q --name lg1208 --cores 16 --mem 20 [--numa] [--prio 0] [--nice 10] \
                                   [--env K=V ...] [--stage SRC:DST ...] -- <command ...>
    python research/jobq.py run  Q [--reserve-cores 2] [--reserve-mem 32] [--cores-budget N] [--mem-budget N]
    python research/jobq.py ls   Q

Queue layout: Q/pending, Q/running, Q/done, Q/failed hold one JSON per job; Q/logs/<name>.log is the job's output;
Q/status.tsv is rewritten every poll (running jobs, free cores / GiB per NUMA node). A job's command runs under bash
with stdin from /dev/null (a job must never read the queue's stdin), its library thread pools capped to its cores
(POLARS / OMP / BLAS / ...), CRUCIBLE_DUCKDB_MEM set to 70 % of its memory unless given, and, with --numa, bound to
one node (numactl --cpunodebind --membind, else taskset on the node's CPUs) with CRUCIBLE_PIN=1. --stage SRC:DST
rsyncs SRC to DST before the command (e.g. a lake day from a network mount to local disk).
Admission: highest priority (lowest number) first, then oldest; a smaller job may pass a waiting bigger one unless the
head job has waited longer than --starve-min, then nothing else is admitted until it fits.
"""

from __future__ import annotations

import argparse
import json
import os
import shlex
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent / "pm_factors"))
import hostinfo as H
from threads import VARS as POOL_VARS

DIRS = ("pending", "running", "done", "failed", "logs")


def qdirs(q: Path) -> dict[str, Path]:
    """Create the queue's subdirectories; return them by name."""
    for d in DIRS:
        (q / d).mkdir(parents=True, exist_ok=True)
    return {d: q / d for d in DIRS}


def add(q: Path, name: str, cmd: list[str], cores: int, mem: float, numa: bool, prio: int, nice: int,
        env: list[str], stage: list[str]) -> Path:
    """Write one pending job; returns its file."""
    d = qdirs(q)
    job = {"name": name, "cmd": shlex.join(cmd), "cores": cores, "mem_gib": mem, "numa": numa, "prio": prio,
           "nice": nice, "env": dict(e.split("=", 1) for e in env), "stage": [s.split(":", 1) for s in stage],
           "queued": time.time()}
    p = d["pending"] / f"{prio:03d}_{time.time_ns()}_{name}.json"
    p.write_text(json.dumps(job, indent=1))
    return p


def pick_node(free: dict[int, dict], cores: int, mem: float) -> int | None:
    """Return the NUMA node with room for the job, preferring the one with the most free cores; None if no single node fits."""
    ok = [n for n, f in free.items() if f["cores"] >= cores and f["mem"] >= mem]
    return max(ok, key=lambda n: (free[n]["cores"], free[n]["mem"])) if ok else None


def fits(job: dict, total_free: dict, free_by_node: dict[int, dict]) -> tuple[bool, int | None]:
    """(admit?, node to bind or None). A --numa job binds to one node when one fits, else runs unbound if the total fits."""
    if job["cores"] > total_free["cores"] or job["mem_gib"] > total_free["mem"]:
        return False, None
    if job.get("numa") and len(free_by_node) > 1:
        return True, pick_node(free_by_node, job["cores"], job["mem_gib"])
    return True, None


def wrap(job: dict, node: int | None, nodes: list[dict]) -> list[str]:
    """Build the job's argv: nice, the NUMA binding, staging, then the command under bash."""
    pre: list[str] = []
    if job.get("nice"):
        pre += ["nice", "-n", str(job["nice"])]
    if node is not None:
        if shutil.which("numactl"):
            pre += ["numactl", f"--cpunodebind={node}", f"--membind={node}"]
        else:
            cpus = next(n["cpus"] for n in nodes if n["node"] == node)
            pre += ["taskset", "-c", ",".join(map(str, cpus))]
    steps = [f"rsync -a {shlex.quote(s.rstrip('/'))}/ {shlex.quote(d.rstrip('/'))}/" for s, d in job.get("stage", [])]
    return [*pre, "bash", "-c", " && ".join([*steps, job["cmd"]])]


def job_env(job: dict, node: int | None) -> dict[str, str]:
    """Build the job's environment: pools capped to its cores, a DuckDB budget inside its memory, pinning when bound."""
    env = dict(os.environ)
    for k in POOL_VARS:
        env[k] = str(max(1, job["cores"]))
    env.setdefault("CRUCIBLE_DUCKDB_MEM", f"{max(1, int(job['mem_gib'] * 0.7))}GB")
    if node is not None:
        env["CRUCIBLE_PIN"] = "1"
    env.update(job.get("env", {}))
    return env


def external_use(own_cores: float, own_mem: float) -> tuple[float, float]:
    """Return the (cores, GiB) used OUTSIDE the queue.

    Cores = the 1-minute load average minus the queue's own declared cores; GiB = memory gone from MemAvailable beyond
    what the queue's own jobs declared. A job started by hand or by an older script is invisible to the queue's own
    bookkeeping, so without this the queue would stack its whole budget on top of it.
    """
    try:
        load1 = os.getloadavg()[0]
    except OSError:
        load1 = 0.0
    used_mem = (H.mem_limit() - H.mem_available()) / H.GIB  # everything in use now, the queue's own jobs included
    return max(0.0, load1 - own_cores), max(0.0, used_mem - own_mem)


def alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def adopt(q: Path, d: dict[str, Path]) -> dict[str, tuple[int, dict, int | None, Path]]:
    """Running jobs left by an earlier runner: pid from the job file, else from the last status.tsv. A live one is
    adopted (counted against the budget, moved to done/ with rc None when it exits); a dead or unknown one goes to failed/."""
    st = {}
    if (q / "status.tsv").exists():
        for line in (q / "status.tsv").read_text().splitlines()[1:]:
            c = line.split("\t")
            if len(c) >= 5 and not c[0].startswith("#") and c[4].isdigit():
                st[c[0]] = int(c[4])
    out = {}
    for f in sorted(d["running"].glob("*.json")):
        job = json.loads(f.read_text())
        pid = job.get("pid") or st.get(job["name"])
        if pid and alive(pid):
            job["pid"] = pid
            out[f.name] = (pid, job, job.get("node"), f)
            print(f"jobq: adopt {job['name']} pid={pid}", flush=True)
        else:
            job.update(rc=None, ended=time.time(), error="runner restarted; pid gone or unknown")
            (d["failed"] / f.name).write_text(json.dumps(job, indent=1))
            f.unlink()
            print(f"jobq: lost {job['name']} (pid {pid})", flush=True)
    return out


def notify(q: Path, on_end: str | None, job: dict, state: str) -> None:
    """Record a finished job in Q/events.log and run the --on-end hook (env JOBQ_NAME / JOBQ_STATE / JOBQ_RC /
    JOBQ_MIN / JOBQ_LOG); a failing hook is reported, never fatal."""
    mins = (job.get("ended", time.time()) - job.get("started", time.time())) / 60
    line = f"{time.strftime('%Y-%m-%d %H:%M:%S')}\t{state}\t{job['name']}\trc={job.get('rc')}\t{mins:.1f} min\n"
    with (q / "events.log").open("a") as f:
        f.write(line)
    if not on_end:
        return
    env = dict(os.environ, JOBQ_NAME=job["name"], JOBQ_STATE=state, JOBQ_RC=str(job.get("rc")), JOBQ_MIN=f"{mins:.1f}",
               JOBQ_LOG=str(q / "logs" / f"{job['name']}.log"))
    try:
        subprocess.run(["bash", "-c", on_end], env=env, stdin=subprocess.DEVNULL, timeout=60, check=False)
    except (OSError, subprocess.SubprocessError) as e:
        print(f"jobq: on-end hook failed for {job['name']}: {e}", flush=True)


def run(q: Path, reserve_cores: int, reserve_mem: float, cores_budget: int | None, mem_budget: float | None,
        poll: float, starve_min: float, count_external: bool = True, on_end: str | None = None) -> None:
    """Admit pending jobs while they fit, reap finished ones; runs until killed (SIGTERM leaves running jobs alone, and the
    next runner adopts them, so the budget can be changed by restarting the runner)."""
    d = qdirs(q)
    nodes = H.numa_nodes()
    total_cores = cores_budget or max(1, H.usable_cpus() - reserve_cores)
    total_mem = mem_budget or max(1.0, H.mem_limit() / H.GIB - reserve_mem)
    # per-node budgets scale the node's share of the host to the total budget
    share = {n["node"]: len(n["cpus"]) / sum(len(m["cpus"]) for m in nodes) for n in nodes}
    procs: dict[str, tuple[subprocess.Popen, dict, int | None, Path]] = {}
    adopted = adopt(q, d)
    stop = False

    def on_term(*_: object) -> None:
        nonlocal stop
        stop = True

    signal.signal(signal.SIGTERM, on_term)
    print(f"jobq: budget {total_cores} cores / {total_mem:.0f} GiB over {len(nodes)} NUMA node(s)", flush=True)
    while not stop:
        ended = 0
        for key, (p, job, _node, f) in list(procs.items()):
            rc = p.poll()
            if rc is None:
                continue
            job.update(rc=rc, ended=time.time())
            (d["done" if rc == 0 else "failed"] / f.name).write_text(json.dumps(job, indent=1))
            f.unlink(missing_ok=True)
            del procs[key]
            print(f"jobq: end {job['name']} rc={rc} {(job['ended'] - job['started']) / 60:.1f} min", flush=True)
            notify(q, on_end, job, "done" if rc == 0 else "failed")
            ended += 1
        for key, (pid, job, _node, f) in list(adopted.items()):
            if alive(pid):
                continue
            job.update(rc=None, ended=time.time(), note="adopted from an earlier runner: exit code unknown")
            (d["done"] / f.name).write_text(json.dumps(job, indent=1))
            f.unlink(missing_ok=True)
            del adopted[key]
            print(f"jobq: end {job['name']} (adopted, rc unknown)", flush=True)
            notify(q, on_end, job, "done")
            ended += 1
        mine = [(j, nd) for _, j, nd, _ in procs.values()] + [(j, nd) for _, j, nd, _ in adopted.values()]
        used_c = sum(j["cores"] for j, _ in mine)
        used_m = sum(j["mem_gib"] for j, _ in mine)
        ext_c, ext_m = external_use(used_c, used_m) if count_external else (0.0, 0.0)
        free_total = {"cores": total_cores - used_c - ext_c, "mem": total_mem - used_m - ext_m}
        # outside use is not tied to a node: charge each node its share of it
        free_node = {n["node"]: {"cores": (total_cores - ext_c) * share[n["node"]], "mem": (total_mem - ext_m) * share[n["node"]]}
                     for n in nodes}
        for j, nd in mine:
            if nd is not None:
                free_node[nd]["cores"] -= j["cores"]
                free_node[nd]["mem"] -= j["mem_gib"]
        pend = sorted(d["pending"].glob("*.json"))
        head_wait = (time.time() - json.loads(pend[0].read_text())["queued"]) / 60 if pend else 0
        for i, f in enumerate(pend):
            job = json.loads(f.read_text())
            if job["cores"] > total_cores or job["mem_gib"] > total_mem:
                job.update(rc=-1, error="larger than the whole budget")
                (d["failed"] / f.name).write_text(json.dumps(job, indent=1))
                f.unlink()
                print(f"jobq: refused {job['name']}: larger than the whole budget", flush=True)
                continue
            ok, node = fits(job, free_total, free_node)
            if not ok:
                if i == 0 and head_wait > starve_min:
                    break  # the head job is starving: hold everything else until it fits
                continue
            job["started"], job["node"] = time.time(), node
            rf = d["running"] / f.name
            rf.write_text(json.dumps(job, indent=1))
            f.unlink()
            with (d["logs"] / f"{job['name']}.log").open("ab") as log:  # the child keeps its own copy of the fd
                p = subprocess.Popen(wrap(job, node, nodes), env=job_env(job, node), stdin=subprocess.DEVNULL,
                                     stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
            job["pid"] = p.pid
            rf.write_text(json.dumps(job, indent=1))  # the pid lets a restarted runner adopt the job
            procs[rf.name] = (p, job, node, rf)
            free_total["cores"] -= job["cores"]
            free_total["mem"] -= job["mem_gib"]
            if node is not None:
                free_node[node]["cores"] -= job["cores"]
                free_node[node]["mem"] -= job["mem_gib"]
            print(f"jobq: start {job['name']} cores={job['cores']} mem={job['mem_gib']} node={node} pid={p.pid}", flush=True)
        lines = ["name\tcores\tmem_gib\tnode\tpid\tminutes"]
        lines += [f"{j['name']}\t{j['cores']}\t{j['mem_gib']}\t{nd}\t{p.pid}\t{(time.time() - j['started']) / 60:.1f}"
                  for p, j, nd, _ in procs.values()]
        lines += [f"{j['name']}\t{j['cores']}\t{j['mem_gib']}\t{nd}\t{pid}\t{(time.time() - j['started']) / 60:.1f}"
                  for pid, j, nd, _ in adopted.values()]
        lines += [f"# outside the queue\t{ext_c:.0f}\t{ext_m:.0f}"]
        lines += [f"# free total\t{free_total['cores']:.0f}\t{free_total['mem']:.0f}"]
        lines += [f"# free node {n}\t{v['cores']:.0f}\t{v['mem']:.0f}" for n, v in free_node.items()]
        (q / "status.tsv").write_text("\n".join(lines) + "\n")
        # a job that just ended freed its cores: admission already ran above in this pass, so only a short pause
        time.sleep(1.0 if ended else poll)


def ls(q: Path) -> None:
    """Print every job by state."""
    d = qdirs(q)
    for k in ("running", "pending", "failed", "done"):
        for f in sorted(d[k].glob("*.json")):
            j = json.loads(f.read_text())
            print(f"{k:8s} {j['name']:24s} cores={j['cores']:<3} mem={j['mem_gib']:<6} prio={j['prio']} rc={j.get('rc', '')}")


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="op", required=True)
    a = sub.add_parser("add")
    a.add_argument("queue", type=Path)
    a.add_argument("--name", required=True)
    a.add_argument("--cores", type=int, required=True)
    a.add_argument("--mem", type=float, required=True, help="GiB")
    a.add_argument("--numa", action="store_true", help="bind to one NUMA node (memory-heavy, latency-bound jobs)")
    a.add_argument("--prio", type=int, default=50, help="lower runs first")
    a.add_argument("--nice", type=int, default=0)
    a.add_argument("--env", action="append", default=[], help="K=V, repeatable")
    a.add_argument("--stage", action="append", default=[], help="SRC:DST rsync before the command, repeatable")
    r = sub.add_parser("run")
    r.add_argument("queue", type=Path)
    r.add_argument("--reserve-cores", type=int, default=2)
    r.add_argument("--reserve-mem", type=float, default=32.0, help="GiB kept free for the system and interactive work")
    r.add_argument("--cores-budget", type=int, help="override the profile's usable CPUs minus the reserve")
    r.add_argument("--mem-budget", type=float, help="override, GiB")
    r.add_argument("--poll", type=float, default=10.0)
    r.add_argument("--starve-min", type=float, default=30.0)
    r.add_argument("--on-end", help="shell command run after each job ends (env JOBQ_NAME, JOBQ_STATE, JOBQ_RC, "
                   "JOBQ_MIN, JOBQ_LOG); every end is also appended to Q/events.log")
    r.add_argument("--ignore-external", action="store_true",
                   help="count only the queue's own jobs (default: also subtract load and memory used outside the queue)")
    s = sub.add_parser("ls")
    s.add_argument("queue", type=Path)
    argv = sys.argv[1:]
    # the job's command is everything after the first "--", split off before argparse sees it, so options may come
    # before or after the queue path (an argparse REMAINDER positional would swallow them)
    cmd = argv[argv.index("--") + 1:] if "--" in argv else []
    o = ap.parse_args(argv[:argv.index("--")] if "--" in argv else argv)
    if o.op == "add":
        if not cmd:
            ap.error("add: the command goes after --")
        print(add(o.queue, o.name, cmd, o.cores, o.mem, o.numa, o.prio, o.nice, o.env, o.stage))
    elif o.op == "run":
        run(o.queue, o.reserve_cores, o.reserve_mem, o.cores_budget, o.mem_budget, o.poll, o.starve_min,
            not o.ignore_external, o.on_end)
    else:
        ls(o.queue)


if __name__ == "__main__":
    main()
