r"""Scan over-days rules for one hstats table against PM's files, every candidate in one pass.

For each evaluated data day D and each table field, our per-day values (the build_hstats.py daily parquet layout) over the
last W trading days are reduced by every candidate rule and compared, cell by cell on PM's own S / I layout, with PM's
table of D (sod/<D+1>, else HS300/<D>). One TSV row per (field, transform, rule, post), pooled over the evaluated days:
cells joined, exact share, share within rel 1e-9 / 1e-6 / 1e-3, median ratio ours / PM, spearman.

Rules (window ends at D, D included, a stock missing on a day is skipped):
    medN   median over the last N days (even count: mean of the two middle values)
    lmedN  lower middle / umedN upper middle of the last N days
    meanN  mean over the last N days
    tmN    mean of the middle three of the last N days (N >= 3)
    emaH   exponential weights 0.5 ** (age / H), age 0 = D, over the last --max-window days, renormalised over present days
Transforms of each DAILY value before the rule (--transforms): none, int (round to an integer), floor:L / ceil:L / round:L
(to a multiple of L, e.g. a lot of 100). Post rules on the table value (--posts): none, int, third (round to 1/3).

    uv run --extra pm python research/pm_daily/rule_scan.py --daily-dir DAILY --pm-root PROD --family ZZSQ \
        --dates 20261201..20261204 [--fields ab,a,b] [--rules med1..30,mean1..30,ema0.5,ema1,ema2] \
        [--transforms none,floor:100] [--posts none,int] [--out scan_ZZSQ.tsv]
"""
from __future__ import annotations

import argparse
import re
import sys
import warnings
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_hstats import RULES, code_of, dense, pm_file, read_nc, trading_days, txt

DEFAULT_RULES = ("med1..30,lmed2..30,umed2..30,mean1..30,tm3..30,ema0.5,ema0.75,ema1,ema1.5,ema2,ema3,ema5,ema10")


def expand(spec: str) -> list[str]:
    """'med1..3,ema1' -> ['med1', 'med2', 'med3', 'ema1']."""
    out = []
    for tok in filter(None, (t.strip() for t in spec.split(","))):
        m = re.fullmatch(r"([a-z]+)(\d+)\.\.(\d+)", tok)
        out += [f"{m.group(1)}{n}" for n in range(int(m.group(2)), int(m.group(3)) + 1)] if m else [tok]
    return out


def window_of(rule: str, max_w: int) -> int:
    """Days a rule reads."""
    if rule.startswith("ema"):
        return max_w
    return int(re.sub(r"^[a-z]+", "", rule))


def reduce(cube: np.ndarray, rule: str) -> np.ndarray:
    """cube[day, S, I], newest day LAST -> one [S, I] value per the rule."""
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", RuntimeWarning)
        if rule.startswith("ema"):
            h = float(rule[3:])
            age = np.arange(cube.shape[0])[::-1].astype(float)
            w = (0.5 ** (age / h))[:, None, None] * np.isfinite(cube)
            return np.nansum(np.nan_to_num(cube) * w, axis=0) / np.where(w.sum(0) > 0, w.sum(0), np.nan)
        n = window_of(rule, 0)
        c = cube[-n:]
        kind = re.sub(r"\d+$", "", rule)
        if kind == "med":
            return np.nanmedian(c, axis=0)
        if kind == "mean":
            return np.nanmean(c, axis=0)
        s = np.sort(c, axis=0)  # NaN last
        k = np.isfinite(c).sum(0)
        idx = np.arange(s.shape[1])[:, None], np.arange(s.shape[2])[None, :]
        if kind in ("lmed", "umed"):
            j = np.where(k > 0, (k - 1) // 2 if kind == "lmed" else k // 2, 0)
            v = s[j, idx[0], idx[1]]
            return np.where(k > 0, v, np.nan)
        if kind == "tm":
            mid = np.where(k > 0, (k - 1) // 2, 0)
            acc, cnt = np.zeros(s.shape[1:]), np.zeros(s.shape[1:])
            for off in (-1, 0, 1):
                j = mid + off
                ok = (j >= 0) & (j < k)
                v = s[np.clip(j, 0, s.shape[0] - 1), idx[0], idx[1]]
                acc += np.where(ok, v, 0.0)
                cnt += ok
            return np.where(cnt > 0, acc / np.maximum(cnt, 1), np.nan)
    raise ValueError(f"bad rule {rule!r}")


def transform(a: np.ndarray, how: str) -> np.ndarray:
    """Apply a daily-value or table-value transform."""
    if how == "none":
        return a
    if how == "int":
        return np.round(a)
    if how == "third":
        return np.round(a * 3) / 3
    m = re.fullmatch(r"(floor|ceil|round):([\d.]+)", how)
    if not m:
        raise ValueError(f"bad transform {how!r}")
    step, f = float(m.group(2)), {"floor": np.floor, "ceil": np.ceil, "round": np.round}[m.group(1)]
    return f(a / step) * step


def main() -> None:
    """Scan every rule x transform x post for one family over the evaluated days."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--daily-dir", type=Path, required=True)
    ap.add_argument("--pm-root", type=Path, required=True)
    ap.add_argument("--family", required=True)
    ap.add_argument("--dates", required=True, help="D1..D2: the data days to evaluate (they need PM's table)")
    ap.add_argument("--fields", help="default: the family's build_hstats RULES fields")
    ap.add_argument("--rules", default=DEFAULT_RULES)
    ap.add_argument("--transforms", default="none")
    ap.add_argument("--posts", default="none")
    ap.add_argument("--max-window", type=int, default=30)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()

    days = trading_days(a.daily_dir, a.family)
    lo, hi = a.dates.split("..")
    evald = [d for d in days if lo <= d <= hi]
    fields = a.fields.split(",") if a.fields else list(RULES.get(a.family, {}))
    rules, trs, posts = expand(a.rules), a.transforms.split(","), a.posts.split(",")
    need = max(window_of(r, a.max_window) for r in rules)
    acc: dict[tuple, list] = {}
    for d in evald:
        i = days.index(d)
        nxt = days[i + 1] if i + 1 < len(days) else None
        p = pm_file(a.pm_root, a.family, d, nxt)
        if p is None:
            print(f"{d}: no PM table, skipped", file=sys.stderr)
            continue
        t = read_nc(p)
        s_txt, i_txt, v_txt = txt(t["S"]), txt(t["I"]), txt(t["V"])
        rows: dict[int, int] = {}
        for k, s in enumerate(s_txt):
            c = code_of(s)
            if c is not None:
                rows.setdefault(c, k)
        cols: dict[str, int] = {}
        for k, lab in enumerate(i_txt):
            cols.setdefault(lab, k)
        shape = (len(s_txt), len(i_txt))
        win = days[max(0, i - need + 1): i + 1]
        frames = {dd: pl.read_parquet(a.daily_dir / a.family / f"{dd}.parquet") for dd in win}
        print(f"{d}: PM {p} ({shape[0]} x {shape[1]}), {len(win)} daily files", file=sys.stderr)
        for f in fields:
            if f not in v_txt:
                continue
            pm = t["x"][:, :, v_txt.index(f)]
            raw = np.stack([dense(frames[dd], f, rows, cols, shape) for dd in win])
            for tr in trs:
                cube = transform(raw, tr)
                for r in rules:
                    if window_of(r, a.max_window) > len(win) and not r.startswith("ema"):
                        continue
                    base = reduce(cube, r)
                    for po in posts:
                        val = transform(base, po)
                        ok = np.isfinite(val) & np.isfinite(pm)
                        acc.setdefault((f, tr, r, po), []).append((val[ok], pm[ok]))
    out = []
    for (f, tr, r, po), parts in acc.items():
        x = np.concatenate([p[0] for p in parts])
        y = np.concatenate([p[1] for p in parts])
        if not len(x):
            continue
        rel = np.abs(x - y) / np.maximum(np.maximum(np.abs(x), np.abs(y)), 1e-300)
        rel[x == y] = 0.0
        nz = y != 0
        rho = pl.DataFrame({"x": x, "y": y}).select(pl.corr("x", "y", method="spearman")).item() if len(x) > 2 else np.nan
        out.append({"field": f, "transform": tr, "rule": r, "post": po, "n": len(x), "exact": float(np.mean(x == y)),
                    "rel1e9": float(np.mean(rel <= 1e-9)), "rel1e6": float(np.mean(rel <= 1e-6)), "rel1e3": float(np.mean(rel <= 1e-3)),
                    "ratio_p50": float(np.median(x[nz] / y[nz])) if nz.any() else np.nan, "spearman": rho})
    df = pl.DataFrame(out).sort(["field", "exact", "rel1e6", "spearman"], descending=[False, True, True, True])
    if a.out:
        df.write_csv(a.out, separator="\t")
    with pl.Config(tbl_rows=-1, tbl_cols=-1, tbl_width_chars=200):
        print(df.group_by("field", maintain_order=True).head(8))


if __name__ == "__main__":
    main()
