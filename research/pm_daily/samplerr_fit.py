"""Score samplerR population / quantile / over-days candidates against PM's ZZCR or ZZAC tables (samplerr_daily.py output).

    python research/pm_daily/samplerr_fit.py --raw /work/zqtc/static/samplerr --pm <hstats HS300 dir> --family ZZCR \
        --tables 20260910..20260930 [--session all,cont] [--top 25]

PM fields: ZZCR "<kind>.q<NN>" per sid, kind as / ps / ab / pb; ZZAC "<side>.q<NN>" per (sid, 5-minute bar), side as / bs,
the bar column = the one float column that is not a quantile (its sorted values = the 48 bars 09:35 .. 15:00 in order).
Our sizes are full populations (no sampling), so a right candidate shows as ratio p50 ~ 1 and a high spearman, not exact.
Candidates, each with lag 0 (days through D) and 1 (through D-1):
  session   all = every record; cont = exchange second in [09:30, 11:30) or [13:00, 14:57)
  qmethod   numpy quantile method: linear, lower, higher, nearest, midpoint, hazen, weibull, median_unbiased, inverted_cdf,
            averaged_inverted_cdf
  over days day; medN (per-day quantiles, median over N days, even N = mean of the two middle); meanN; poolN (one quantile
            over the sizes of the last N days pooled)
Prints the top candidates per field by spearman, with ratio p05 / p50 / p95, exact share and cells.
"""
from __future__ import annotations

import argparse
import re
from pathlib import Path

import numpy as np
import polars as pl

KINDS = {"as": 0, "ps": 1, "ab": 2, "pb": 3}
SIDES = {"as": -1, "bs": 1}
METHODS = ("linear", "lower", "higher", "nearest", "midpoint", "hazen", "weibull", "median_unbiased", "inverted_cdf", "averaged_inverted_cdf")
BARS = np.array([34200.0 + 300 * k for k in range(1, 25)] + [46800.0 + 300 * k for k in range(1, 25)])


def expand(spec: str, have: list[int]) -> list[int]:
    if ".." in spec:
        a, b = (int(x) for x in spec.split(".."))
        return [d for d in have if a <= d <= b]
    return [int(x) for x in spec.split(",")]


PREFIX = {"ZZCR": "cr", "ZZAC": "ac"}  # --unit overrides ZZCR's: crt (per fill) / crq (submitted size) / crc (running cum per fill)
MIN_FILLS, WEIGHT = 1, "none"  # cr only (needs its n column): keep orders with >= MIN_FILLS fills; "fills" repeats each order n times


def raw_days(raw: Path, fam: str) -> list[int]:
    pre = PREFIX[fam]
    return sorted(int(m.group(1)) for p in raw.glob(f"{pre}_*.parquet") if (m := re.fullmatch(rf"{pre}_(\d{{8}})", p.stem)))


def load_raw(raw: Path, fam: str, d: int, session: str, sids: list[int]) -> pl.DataFrame:
    df = pl.read_parquet(raw / f"{PREFIX[fam]}_{d}.parquet").filter(pl.col("sid").is_in(sids))
    if session == "cont":
        s = pl.col("s")
        df = df.filter(((s >= 34200) & (s < 41400)) | ((s >= 46800) & (s < 53820)))
    if fam == "ZZAC":  # bar index: (prev end, end]; the opening auction falls in the first bar
        df = df.with_columns(pl.Series("bar", np.clip(np.searchsorted(BARS, df["s"].to_numpy(), side="left"), 0, 47)))
    df = df.filter(pl.col("size") > 0)
    if (MIN_FILLS > 1 or WEIGHT == "fills") and "n" not in df.columns:
        raise SystemExit(f"{PREFIX[fam]}_{d}.parquet has no n column: rerun samplerr_daily.py --files cr")
    if MIN_FILLS > 1:
        df = df.filter(pl.col("n") >= MIN_FILLS)
    if WEIGHT == "fills":  # size-biased: an order drawn once per fill (a sampler over trade rows)
        df = df.select(pl.exclude("n").repeat_by(pl.col("n")).explode())
    return df


def group_key(fam: str) -> list[str]:
    return ["sid", "kind"] if fam == "ZZCR" else ["sid", "side", "bar"]


def quantiles(sizes: dict[tuple, np.ndarray], qs: list[float], method: str) -> dict[tuple, np.ndarray]:
    return {k: np.quantile(v, qs, method=method) for k, v in sizes.items() if len(v)}


def size_lists(df: pl.DataFrame, key: list[str]) -> dict[tuple, np.ndarray]:
    out = {}
    for k, g in df.group_by(key, maintain_order=False):
        out[tuple(int(x) for x in k)] = g["size"].to_numpy().astype(np.float64)
    return out


def pm_table(pm: Path, fam: str, d: int) -> tuple[pl.DataFrame, list[str], str | None]:
    df = pl.read_parquet(pm / fam / str(d) / "samplerR.parquet").with_columns(pl.col("sid").cast(pl.Int64))  # PM stores sid as float
    qcols = [c for c in df.columns if re.fullmatch(r"(as|ps|ab|pb|bs)\.q\d+", c)]
    other = [c for c, t in df.schema.items() if t.is_float() and c not in qcols]
    bar = other[0] if fam == "ZZAC" and other else None
    if bar:
        u = np.sort(df[bar].unique().to_numpy())
        df = df.with_columns(pl.col(bar).replace_strict(u.tolist(), list(range(len(u)))).cast(pl.Int64).alias("bar"))
    return df, qcols, bar


def add_pop_args(ap: argparse.ArgumentParser) -> None:
    ap.add_argument("--min-fills", type=int, default=1, help="cr: keep orders with at least this many fills in the role")
    ap.add_argument("--weight", choices=("none", "fills"), default="none", help="cr: fills = each order counted once per fill")


def set_pop(a: argparse.Namespace) -> None:
    global MIN_FILLS, WEIGHT
    MIN_FILLS, WEIGHT = a.min_fills, a.weight


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--raw", type=Path, required=True)
    ap.add_argument("--pm", type=Path, required=True, help="dir holding <FAM>/<D>/samplerR.parquet")
    ap.add_argument("--family", choices=("ZZCR", "ZZAC"), required=True)
    ap.add_argument("--tables", required=True, help="PM table days: A..B or a comma list")
    ap.add_argument("--session", default="all,cont")
    ap.add_argument("--methods", default=",".join(METHODS))
    ap.add_argument("--windows", default="day,med5,med11,med22,med33,med44,pool5,pool10,pool22,pool33,pool44")
    ap.add_argument("--top", type=int, default=25)
    ap.add_argument("--unit", choices=("cr", "crt", "crq", "crc"), default="cr",
                    help="ZZCR population: filled sum / per fill / order size / running cum per fill")
    add_pop_args(ap)
    a = ap.parse_args()
    set_pop(a)
    fam = a.family
    if fam == "ZZCR":
        PREFIX["ZZCR"] = a.unit
    days = raw_days(a.raw, fam)
    tables = [d for d in expand(a.tables, sorted(int(p.name) for p in (a.pm / fam).iterdir() if p.name.isdigit()))]
    key = group_key(fam)
    pm0, qcols, _ = pm_table(a.pm, fam, tables[0])
    qs = sorted({int(c.split(".q")[1]) / 100 for c in qcols})
    sids = sorted({int(x) for x in pm0["sid"].to_list()})  # cast to Int64 in pm_table
    groups = sorted({c.split(".")[0] for c in qcols})
    print(f"{fam}: raw days {days[0]}..{days[-1]} ({len(days)}), tables {tables[0]}..{tables[-1]} ({len(tables)}), "
          f"quantiles {qs}, groups {groups}", flush=True)
    windows = [w for w in a.windows.split(",") if w]
    need_n = max([1] + [int(re.sub(r"\D", "", w)) for w in windows if w != "day"]) + 1
    results: dict[tuple, dict[str, list]] = {}
    for session in a.session.split(","):
        sizes: dict[int, dict[tuple, np.ndarray]] = {}
        per_q: dict[tuple[int, str], dict[tuple, np.ndarray]] = {}
        for t in tables:
            pm, _, _ = pm_table(a.pm, fam, t)
            for lag in (0, 1):
                upto = [d for d in days if d <= t]
                if lag:
                    upto = [d for d in upto if d < t]
                upto = upto[-need_n:]
                if not upto:
                    continue
                for d in upto:
                    if d not in sizes:
                        sizes[d] = size_lists(load_raw(a.raw, fam, d, session, sids), key)
                for method in a.methods.split(","):
                    for d in upto:
                        if (d, method) not in per_q:
                            per_q[(d, method)] = quantiles(sizes[d], qs, method)
                    for w in windows:
                        kind_w, n = ("day", 1) if w == "day" else (re.match(r"[a-z]+", w).group(0), int(re.sub(r"\D", "", w)))
                        win = upto[-n:]
                        if len(win) < n:
                            continue
                        est: dict[tuple, np.ndarray] = {}
                        if kind_w == "pool":
                            keys = set().union(*(sizes[d].keys() for d in win))
                            for k in keys:
                                v = np.concatenate([sizes[d][k] for d in win if k in sizes[d]])
                                if len(v):
                                    est[k] = np.quantile(v, qs, method=method)
                        else:
                            keys = set().union(*(per_q[(d, method)].keys() for d in win))
                            for k in keys:
                                m = np.array([per_q[(d, method)][k] for d in win if k in per_q[(d, method)]])
                                est[k] = m[-1] if kind_w == "day" else (np.median(m, axis=0) if kind_w == "med" else m.mean(axis=0))
                        rows = []
                        for k, v in est.items():
                            rows.append((*k, *v))
                        if not rows:
                            continue
                        ours = pl.DataFrame(rows, schema=key + [f"q{int(round(q * 100))}" for q in qs], orient="row")
                        for g in groups:
                            code = KINDS[g] if fam == "ZZCR" else SIDES[g]
                            o = ours.filter(pl.col(key[1]) == code).drop(key[1])
                            j = pm.join(o, on=[c for c in key if c != key[1]], how="inner")
                            for q in qs:
                                c = f"{g}.q{int(round(q * 100))}"
                                if c not in j.columns:
                                    continue
                                x = j[f"q{int(round(q * 100))}"].to_numpy().astype(np.float64)
                                y = j[c].to_numpy().astype(np.float64)
                                r = results.setdefault((c, session, method, w, lag), {"x": [], "y": []})
                                r["x"].append(x)
                                r["y"].append(y)
        print(f"session {session}: done", flush=True)
    by_field: dict[str, list] = {}
    for (c, session, method, w, lag), r in results.items():
        x, y = np.concatenate(r["x"]), np.concatenate(r["y"])
        ok = np.isfinite(x) & np.isfinite(y) & (y != 0)
        if ok.sum() < 10:
            continue
        x, y = x[ok], y[ok]
        rx = pl.Series(x).rank().to_numpy()
        ry = pl.Series(y).rank().to_numpy()
        sp = float(np.corrcoef(rx, ry)[0, 1])
        ratio = np.quantile(x / y, [0.05, 0.5, 0.95])
        by_field.setdefault(c, []).append((sp, ratio, float((x == y).mean()), len(x), session, method, w, lag))
    for c in sorted(by_field):
        print(f"== {c}")
        for sp, ratio, ex, n, session, method, w, lag in sorted(by_field[c], key=lambda r: -r[0])[: a.top]:
            print(f"  {session:4s} {method:8s} {w:6s} L{lag} spearman {sp:.4f} ratio {ratio[0]:.3f} / {ratio[1]:.3f} / "
                  f"{ratio[2]:.3f} exact {ex:.3f} cells {n}")


if __name__ == "__main__":
    main()
