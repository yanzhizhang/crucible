r"""The engine's in-place grade (engine --grade) must write the same grade_<D>.tsv as grade.py, byte for byte.

    python research/pm_capture/grade_parity.py <engine binary> [--stocks 20] [--events 15000] [--cols 60] [--seed 3]

A synthetic day (selftest.synth, made-up constants from rows_parity) goes through the engine once with --rows; that matrix
becomes "PM's" rows after edits that hit every grading branch: float32 rounding (as PM's capture), small and large
differences, NaN on either side, PM rows the engine lacks, stocks the engine lacks, duplicated (sid, second) keys (the
synthetic stamps tie), and a column the engine does not build. grade.py's grade() and the engine's --grade then grade the
same PM rows; their tsv files must be identical.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import polars as pl

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "engine"))

import grade as G  # noqa: E402
import matrix as MX  # noqa: E402
from export import write_events  # noqa: E402
from rows_parity import fake_consts, mark_keys  # noqa: E402
from selftest import synth  # noqa: E402

DATE = 20261202


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("engine")
    ap.add_argument("--stocks", type=int, default=20)
    ap.add_argument("--events", type=int, default=15000)
    ap.add_argument("--cols", type=int, default=60)
    ap.add_argument("--seed", type=int, default=3)
    a = ap.parse_args()
    os.environ["CRUCIBLE_UNHOLD"] = "1"
    rng = np.random.default_rng(a.seed)
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d)
        fake_consts(tmp / "consts.tsv", ("zzbs",))
        os.environ["CRUCIBLE_RUNTIME_CONSTS"] = str(tmp / "consts.tsv")
        ev = np.concatenate([synth(rng, 600000 + i, int(a.events * rng.uniform(0.3, 1.7))) for i in range(a.stocks)])
        write_events(ev, tmp / "events.bin")
        keys = mark_keys(a.engine, tmp / "events.bin", tmp)
        names = [keys[i] for i in sorted(rng.choice(len(keys), min(a.cols, len(keys)), replace=False))] + ["zzno.such"]
        (tmp / "cols.txt").write_text("".join(n + "\n" for n in names))
        subprocess.run([a.engine, str(tmp / "events.bin"), "-", str(tmp / "s.json"), "--rows", str(tmp / "rows.bin"),
                        "--cols", str(tmp / "cols.txt"), "--threads", "4"], check=True, stdout=subprocess.DEVNULL)
        mx, _ = MX.build(tmp / "rows.bin", DATE, names, tmp)
        eng = pl.read_parquet(mx)
        # "PM's" rows: the engine's own values, then edited
        pm = eng.select(["sid", "src_epoch"] + names[:-1]).sample(fraction=0.9, seed=a.seed)
        X = pm.select(names[:-1]).to_numpy().astype(np.float32).astype(np.float64)  # PM's capture is float32
        n, m = X.shape
        X[rng.random((n, m)) < 0.03] += 1e-3                     # large differences
        X[rng.random((n, m)) < 0.03] *= 1 + 1e-7                 # small ones (close or not)
        X[rng.random((n, m)) < 0.02] = np.nan                    # PM NaN
        cols = {"sid": pm["sid"], "src_epoch": pm["src_epoch"]} | {nm: X[:, i] for i, nm in enumerate(names[:-1])}
        cols[names[-1]] = rng.normal(size=n)                       # PM has a column the engine does not build
        pm = pl.DataFrame(cols)
        extra = pm.head(50).with_columns(pl.col("src_epoch") + 0.5)  # PM rows no engine row has
        ghost = pm.head(20).with_columns(pl.lit(999999, pl.Int64).alias("sid"))  # a stock the engine lacks
        pm = pl.concat([pm.with_columns(pl.col("sid").cast(pl.Int64)), extra.with_columns(pl.col("sid").cast(pl.Int64)), ghost])
        # grade.py: a float32 capture header so capture_dtype() says float32
        cap = tmp / "capture.bin"
        cap.write_bytes(np.array([1, 0], "<u8").tobytes() + np.array([0, 0], "<i4").tobytes() + np.zeros(1, "<f8").tobytes())
        args = argparse.Namespace(capture=cap, matrix=mx, out=tmp / "py", date=DATE, close=1e-9, samples=None, nsamp=5)
        G.grade(args, names, set(), pm)
        G.write_pm_bin(pm, names, True, tmp / "pm.bin")
        r = subprocess.run([a.engine, str(tmp / "events.bin"), "-", str(tmp / "s2.json"), "--cols", str(tmp / "cols.txt"),
                            "--grade", str(tmp / "pm.bin"), "--grade-out", str(tmp / "grade_cpp.tsv"),
                            "--grade-date", str(DATE), "--threads", "4", "--no-state"], check=True, capture_output=True, text=True)
        print("\n".join(ln for ln in r.stdout.splitlines() if ln.startswith("grade")))
        py = (tmp / "py" / f"grade_{DATE}.tsv").read_text()
        cpp = (tmp / "grade_cpp.tsv").read_text()
        if py != cpp:
            for i, (x, y) in enumerate(zip(py.splitlines(), cpp.splitlines())):
                if x != y:
                    print(f"line {i}\n  py : {x}\n  cpp: {y}")
            raise SystemExit("grade files differ")
        g = pl.read_csv(tmp / "grade_cpp.tsv", separator="\t")["grade"].value_counts().sort("grade")
        print(f"grade files identical ({len(names)} columns, {pm.height} PM rows): {dict(zip(g['grade'], g['count']))}")


if __name__ == "__main__":
    main()
