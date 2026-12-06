r"""Where one engine day spends its time: run_cpp exactly as grade_loop runs it, under bench.resmon.ResourceMonitor (wall,
CPU, peak RSS of the process tree; one row per run appended to /work/crucible_data/bench/history.parquet), with the
engine's own profiler on (CRUCIBLE_PROFILE=1: CPU seconds per family block, events vs scored rows), once per --threads.
Run it on a quiet machine: a parallel sweep next to it distorts every number.

    python research/pm_daily/engine_perf.py 20261204 16,32,64 --out /work/gradeloop/perf
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from bench.resmon import ResourceMonitor, append_history  # noqa: E402

PY = sys.executable
W = Path("/work/crucible_data")
HISTORY = W / "bench" / "history.parquet"


def day_row(d: str, days: Path) -> list[str]:
    for ln in days.read_text().splitlines():
        f = ln.split("\t")
        if f and f[0] == d:
            return f
    raise SystemExit(f"{d} not in {days}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("date")
    ap.add_argument("threads", help="comma list, e.g. 16,32,64")
    ap.add_argument("--days", type=Path, default=Path("/work/gradeloop/days.tsv"))
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    _, inp, sp, u, *_ = day_row(a.date, a.days)
    a.out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, CRUCIBLE_UNHOLD="1", CRUCIBLE_RUNTIME_CONSTS=str(W / "private/runtime_consts.tsv"), CRUCIBLE_PROFILE="1")
    lines = []
    for th in [int(x) for x in a.threads.split(",")]:
        o = a.out / f"t{th}"
        cmd = [PY, "research/engine/run_cpp.py", "--date", a.date, "--universe", f"pm:{u}", "--prev", u, *inp.split(),
               "--lake", "/work/tickaudit_lake", "--sod-prod", sp, "--matrix", str(W / "prod_models/lgb_fn_v1_209_cte.csv"),
               "--out", str(o), "--work", str(o / "work"), "--threads", str(th), "--write-matrix"]
        t0 = time.perf_counter()
        with ResourceMonitor("engine.day", params={"date": a.date, "threads": th}) as mon:
            r = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True)
        (o / "engine.log").parent.mkdir(parents=True, exist_ok=True)
        (o / "engine.log").write_text(r.stdout + r.stderr)
        if r.returncode:
            raise SystemExit(f"run_cpp failed at --threads {th} (rc {r.returncode}): see {o / 'engine.log'}")
        st = mon.stats
        assert st is not None
        append_history(st, HISTORY)
        prof = [ln for ln in r.stdout.splitlines() if ln.startswith("profile:")]
        lines.append(f"threads {th}: wall {time.perf_counter() - t0:.1f}s cpu avg {st.cpu_avg_pct:.1f}% of {st.cores} cores, "
                     f"rss peak {st.rss_peak_mb / 1024:.1f} GB, read {st.read_mb:.0f} MB")
        lines += [f"  {ln}" for ln in prof[:14]]
        # run_cpp's own step lines with a duration, if it prints them
        lines += [f"  {ln}" for ln in r.stdout.splitlines() if re.search(r"\b\d+(\.\d+)?\s?s\b", ln) and not ln.startswith("profile:")][:12]
    (a.out / "perf.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
