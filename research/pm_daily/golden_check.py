"""Guard the columns that already match PM exactly: a grade run must not take any of them below 1.0.

The golden set is frozen from a reference grade (every column whose exact share is 1.0 on that day), one file per run of
``--freeze``; ``check`` then reads a new grade-loop tag and fails on any golden column that dropped. Columns that reach
1.0 for the first time are listed so the golden set can be refrozen once the change is accepted.

    python research/pm_daily/golden_check.py freeze /work/gradeloop/x4 /work/gradeloop/g1209b --out research/pm_daily/golden.tsv
    python research/pm_daily/golden_check.py check  /work/gradeloop/<tag> --golden research/pm_daily/golden.tsv

golden.tsv: day <tab> column, sorted; only names, no values (nothing private). Exit code 0 = no golden column dropped,
1 = at least one did, 2 = a golden day has no grade in the tag.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pandas as pd


def grades(tag: Path) -> dict[str, pd.Series]:
    """day -> exact share per column, for every day graded under the tag."""
    out = {}
    for f in sorted(tag.glob("*/grade/grade_*.tsv")):
        d = f.parent.parent.name
        if d.isdigit():
            out[d] = pd.read_csv(f, sep="\t").set_index("name")["exact_share"]
    return out


def freeze(a: argparse.Namespace) -> int:
    g = {}
    for t in a.tag:  # several tags: a later one replaces an earlier one's day
        g.update(grades(t))
    rows = sorted((d, n) for d, s in g.items() for n in s.index[s >= 1.0])
    a.out.write_text("day\tcolumn\n" + "".join(f"{d}\t{n}\n" for d, n in rows))
    for d, s in sorted(g.items()):
        print(f"{d}: {(s >= 1.0).sum()} of {len(s)} columns exact on every row")
    print(f"froze {len(rows)} (day, column) pairs from {' '.join(map(str, a.tag))} into {a.out}")
    return 0


def check(a: argparse.Namespace) -> int:
    gold = pd.read_csv(a.golden, sep="\t", dtype=str)
    g = grades(a.tag)
    rc = 0
    for d, cols in gold.groupby("day")["column"]:
        if d not in g:
            print(f"{d}: NO GRADE in {a.tag}")
            rc = max(rc, 2)
            continue
        s = g[d]
        missing = [c for c in cols if c not in s.index]
        down = s.reindex([c for c in cols if c in s.index])
        down = down[down < 1.0].sort_values()
        new = sorted(set(s.index[s >= 1.0]) - set(cols))
        print(f"{d}: golden {len(cols)} | dropped {len(down)} | missing {len(missing)} | newly exact {len(new)}")
        for n, v in down.items():
            print(f"   DROP {n:16s} 1.0 -> {v:.6f}")
        for n in missing:
            print(f"   MISSING {n}")
        if new:
            print("   new: " + " ".join(new))
        if len(down) or missing:
            rc = max(rc, 1)
    print("GOLDEN OK" if rc == 0 else f"GOLDEN FAIL (rc {rc})")
    return rc


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("freeze")
    f.add_argument("tag", type=Path, nargs="+", help="grade-loop tag dir(s) whose grades define the golden set")
    f.add_argument("--out", type=Path, required=True)
    c = sub.add_parser("check")
    c.add_argument("tag", type=Path, help="grade-loop tag dir to check")
    c.add_argument("--golden", type=Path, required=True)
    a = ap.parse_args()
    sys.exit(freeze(a) if a.cmd == "freeze" else check(a))


if __name__ == "__main__":
    main()
