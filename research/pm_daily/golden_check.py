"""Guard the columns that already match PM exactly: a grade run must not take any of them off exact.

"Exact" is judged on the rows both sides have: grade.py's miss_present (mismatches on PM rows that have an engine row)
must be 0. Rows PM emits and the engine does not (n_absent, the same for every column) are guarded as their own line:
the count must not grow. A grade written before grade.py had these columns falls back to exact_share >= 1.0 (every row,
so one absent row makes every column non-exact).

    python research/pm_daily/golden_check.py freeze /work/gradeloop/x4 /work/gradeloop/g1209b --out research/pm_daily/golden.tsv
    python research/pm_daily/golden_check.py check  /work/gradeloop/<tag> [<tag> ...] --golden research/pm_daily/golden.tsv

golden.tsv: day <tab> column <tab> value, sorted; value is empty for a column, and the frozen count for the row
"(absent)". Only names and counts, no factor values. Exit 0 = nothing dropped, 1 = a golden column dropped or absent
rows grew, 2 = no golden day is graded in the tags (or, with --all-days, any golden day is not).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import pandas as pd

ABSENT = "(absent)"


def grades(tag: Path) -> dict[str, pd.DataFrame]:
    """day -> grade table indexed by column name, for every day graded under the tag."""
    out = {}
    for f in sorted(tag.glob("*/grade/grade_*.tsv")):
        d = f.parent.parent.name
        if d.isdigit():
            out[d] = pd.read_csv(f, sep="\t").set_index("name")
    return out


def exact_cols(g: pd.DataFrame) -> set[str]:
    """Columns with no mismatch on the rows both sides have (exact on every row for an old grade)."""
    if "miss_present" in g.columns:
        return set(g.index[g["miss_present"].fillna(-1) == 0])
    return set(g.index[g["exact_share"] >= 1.0])


def absent(g: pd.DataFrame) -> int | None:
    return int(g["n_absent"].dropna().iloc[0]) if "n_absent" in g.columns and g["n_absent"].notna().any() else None


def freeze(a: argparse.Namespace) -> int:
    g = {}
    for t in a.tag:  # several tags: a later one replaces an earlier one's day
        g.update(grades(t))
    rows = []
    for d, s in sorted(g.items()):
        ex, na = exact_cols(s), absent(s)
        rows += [(d, n, "") for n in sorted(ex)]
        if na is not None:
            rows.append((d, ABSENT, str(na)))
        how = "on rows both have" if "miss_present" in s.columns else "on every row (old grade: no miss_present)"
        print(f"{d}: {len(ex)} of {len(s)} columns exact {how}; absent rows {na if na is not None else '?'}")
    a.out.write_text("day\tcolumn\tvalue\n" + "".join(f"{d}\t{n}\t{v}\n" for d, n, v in rows))
    print(f"froze {sum(1 for r in rows if r[1] != ABSENT)} (day, column) pairs from {' '.join(map(str, a.tag))} into {a.out}")
    return 0


def check(a: argparse.Namespace) -> int:
    gold = pd.read_csv(a.golden, sep="\t", dtype=str, keep_default_na=False)
    g = {}
    for t in a.tag:  # several tags (a split run: six days + 1209); a later one replaces an earlier one's day
        g.update(grades(t))
    rc = 0
    skipped = []
    for d, grp in gold.groupby("day"):
        if d not in g:
            skipped.append(d)
            if a.all_days:
                print(f"{d}: NO GRADE in {' '.join(map(str, a.tag))}")
                rc = max(rc, 2)
            continue
        s = g[d]
        cols = [c for c in grp["column"] if c != ABSENT]
        ex = exact_cols(s)
        missing = [c for c in cols if c not in s.index]
        down = [c for c in cols if c in s.index and c not in ex]
        new = sorted(ex - set(cols))
        print(f"{d}: golden {len(cols)} | dropped {len(down)} | missing {len(missing)} | newly exact {len(new)}")
        for n in down:
            mp = s.at[n, "miss_present"] if "miss_present" in s.columns else float("nan")
            print(f"   DROP {n:16s} exact_share {s.at[n, 'exact_share']:.6f} miss_present {mp}")
        for n in missing:
            print(f"   MISSING {n}")
        if new:
            print("   new: " + " ".join(new))
        fa = grp.loc[grp["column"] == ABSENT, "value"]
        na = absent(s)
        if len(fa) and na is not None:
            was = int(fa.iloc[0])
            print(f"   absent rows {was} -> {na}" + ("  GREW" if na > was else ""))
            if na > was:
                rc = max(rc, 1)
        if down or missing:
            rc = max(rc, 1)
    if skipped and not a.all_days:
        print(f"not graded in these tags, not checked: {' '.join(skipped)}")
    if len(skipped) == gold["day"].nunique():
        print("no golden day is graded in these tags")
        rc = max(rc, 2)
    print("GOLDEN OK" if rc == 0 else f"GOLDEN FAIL (rc {rc})")
    return rc


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("freeze")
    f.add_argument("tag", type=Path, nargs="+", help="grade-loop tag dir(s) whose grades define the golden set")
    f.add_argument("--out", type=Path, required=True)
    c = sub.add_parser("check")
    c.add_argument("tag", type=Path, nargs="+", help="grade-loop tag dir(s) to check, e.g. kc1r kc1br")
    c.add_argument("--golden", type=Path, required=True)
    c.add_argument("--all-days", action="store_true", help="exit 2 when a golden day is not graded (default: skip it, listed)")
    a = ap.parse_args()
    sys.exit(freeze(a) if a.cmd == "freeze" else check(a))


if __name__ == "__main__":
    main()
