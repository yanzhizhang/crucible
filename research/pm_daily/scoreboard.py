r"""docs/STATUS.md's per-column tables from a grade_loop run, in two steps (the grade tsvs live on 97; the docs are edited
where the repo is pushed from):

    python scoreboard.py dump <tag> [page]   on 97: one line per model column, "name e1202 e1203 e1204 close pearson spearman"
                                             (1204 = the reference day; 3 decimals, '-' = NaN), 55 lines per page, with the
                                             md5 of the whole list and of the page so a copy can be checked
    python scoreboard.py md <compact.txt>    the Totals line and the group tables, as markdown, from that list
    python scoreboard.py detail <tag> <D> <capture.pm.parquet> [page]   on 97: the near misses (pearson >= .999 or exact
                                             >= .90, exact < .9995) sorted by exact: exact, SH / SZ exact, exact per
                                             half hour (09:30 .. 14:30, 2 decimals), with md5s as dump

Groups (1204): exact >= .999 (printed 1.000); pearson NaN (no usable output); pearson < 0 (inverted); pearson >= .9995 (shape right,
numbers off); pearson < .9 with spearman >= .9 (a few huge outliers); the rest (partly right). Within a group: exact ascending.
"""

from __future__ import annotations

import hashlib
import re
import sys
from pathlib import Path

DAYS = ("20261202", "20261203", "20261204")


def dump(tag: str, pg: int) -> None:
    import polars as pl  # noqa: PLC0415

    t = {D: pl.read_csv(f"/work/gradeloop/{tag}/{D}/grade/grade_{D}.tsv", separator="\t", infer_schema_length=0) for D in DAYS}

    def f(x: str | None) -> str:
        try:
            v = float(x)  # type: ignore[arg-type]
        except (TypeError, ValueError):
            return "-"
        return "-" if v != v else f"{v:.3f}"

    b = t[DAYS[-1]]
    idx = {D: dict(zip(t[D]["name"], t[D]["exact_share"])) for D in DAYS}
    lines = [" ".join([n, f(idx[DAYS[0]].get(n)), f(idx[DAYS[1]].get(n)), f(e), f(c), f(p), f(s)])
             for n, e, c, p, s in zip(b["name"], b["exact_share"], b["close_share"], b["pearson"], b["spearman"])]
    print("rows", len(lines), "md5", hashlib.md5(("\n".join(lines) + "\n").encode()).hexdigest())
    page = lines[pg * 55:(pg + 1) * 55]
    print("page", pg, "md5", hashlib.md5(("\n".join(page) + "\n").encode()).hexdigest())
    for ln in page:
        print(ln)


def detail(tag: str, D: str, cap: str, pg: int) -> None:
    import numpy as np  # noqa: PLC0415
    import polars as pl  # noqa: PLC0415

    g = pl.read_csv(f"/work/gradeloop/{tag}/{D}/grade/grade_{D}.tsv", separator="\t", infer_schema_length=0)
    g = g.with_columns(pl.col("exact_share").cast(pl.Float64, strict=False), pl.col("pearson").cast(pl.Float64, strict=False))
    g = g.filter((pl.col("exact_share") < .9995) & ((pl.col("pearson") >= .999) | (pl.col("exact_share") >= .90))).sort("exact_share")
    cols = g["name"].to_list()
    key = [(pl.col("src_epoch") * 1e5).round().cast(pl.Int64).alias("_k"), pl.col("sid").cast(pl.Int64)]
    pm = pl.read_parquet(cap, columns=["sid", "src_epoch"] + cols).with_columns(key)
    en = pl.read_parquet(f"/work/gradeloop/{tag}/{D}/matrix_{D}.parquet", columns=["sid", "src_epoch"] + cols).with_columns(key).drop("src_epoch")
    j = pm.join(en, on=["sid", "_k"], suffix="_e")
    sh = j["sid"].to_numpy() >= 600000
    hh = (((j["src_epoch"].to_numpy() + 28800) % 86400) // 1800).astype(int)
    hs = [h for h in range(19, 30) if (hh == h).sum() > 1000]
    lines = []
    for c in cols:
        a = j[c].to_numpy().astype(np.float32)
        b = j[c + "_e"].to_numpy().astype(np.float32)
        eq = (a == b) | (np.isnan(a) & np.isnan(b))
        hl = " ".join(f"{eq[hh == h].mean():.2f}" for h in hs)
        lines.append(f"{c} {eq.mean():.3f} SH {eq[sh].mean():.3f} SZ {eq[~sh].mean():.3f} | {hl}")
    print("half hours", " ".join(f"{h // 2:02d}:{30 * (h % 2):02d}" for h in hs))
    print("rows", len(lines), "md5", hashlib.md5(("\n".join(lines) + "\n").encode()).hexdigest())
    page = lines[pg * 55:(pg + 1) * 55]
    print("page", pg, "md5", hashlib.md5(("\n".join(page) + "\n").encode()).hexdigest())
    for ln in page:
        print(ln)


def num(x: str) -> float:
    return float("nan") if x == "-" else float(x)


def md(path: Path) -> None:
    rows = []
    for ln in path.read_text().splitlines():
        n, *v = ln.split()
        rows.append((n, *map(num, v)))
    fam = lambda n: re.match(r"[a-z]+", n).group(0)  # noqa: E731
    # 3 decimals cannot split [.9985, .9995) at .999: a column printed 0.999 counts as below (grade_loop_cmp's totals are
    # the reference; on wkN they agree)
    tot = [sum(r[i] >= .9995 for r in rows) for i in (1, 2, 3)]
    print("exact >= .999 1202 / 1203 / 1204:", " / ".join(map(str, tot)))
    print(f"mean exact 1204: {sum(r[3] for r in rows) / len(rows):.4f}; pearson >= .999: {sum(r[5] >= .999 for r in rows)}; "
          f"pearson nan: {sum(r[5] != r[5] for r in rows)}")
    good = sorted(r[0] for r in rows if r[3] >= .9995)
    print(f"\nExact >= .999 on 1204 ({len(good)}): " + " ".join(good))
    groups = [
        ("No usable output (pearson NaN: the engine's column is constant / empty)", lambda r: r[5] != r[5]),
        ("Inverted or unrelated (pearson < 0)", lambda r: r[5] < 0),
        ("Shape right, numbers off (pearson >= .9995): a formula / state detail", lambda r: r[5] >= .9995),
        ("A few huge outliers (pearson < .9, spearman >= .9)", lambda r: r[5] < .9 and r[6] >= .9),
        ("Partly right (pearson 0-.9995)", lambda r: True),
    ]
    left = [r for r in rows if not r[3] >= .9995]
    out = []
    for title, test in groups:
        g = sorted((r for r in left if test(r)), key=lambda r: (r[3], r[0]))
        left = [r for r in left if r not in g]
        body = [f"| {r[0]} | {fam(r[0])} | {r[3]:.3f} | {r[4]:.3f} | {r[5]:.3f} | {r[6]:.3f} |" for r in g]
        out.append((title, body))
    order = [2, 3, 4, 1, 0]  # the file's section order
    for i in order:
        title, body = out[i]
        print(f"\n## {title} -- {len(body)} columns (1204)")
        print("| column | family | exact | close | pearson | spearman |\n|---|---|---|---|---|---|")
        print("\n".join(body))


if __name__ == "__main__":
    if sys.argv[1] == "detail":
        detail(sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]) if len(sys.argv) > 5 else 0)
    elif sys.argv[1] == "dump":
        dump(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 0)
    else:
        md(Path(sys.argv[2]))
