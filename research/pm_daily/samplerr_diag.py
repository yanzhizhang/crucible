"""Where our samplerR population differs from PM's (ZZCR / ZZAC), for ONE over-days candidate (samplerr_fit.py's winner).

    python research/pm_daily/samplerr_diag.py --raw /work/zqtc/static/samplerr --pm <hstats HS300 dir> --family ZZCR \
        --tables 20260901..20260930 [--unit cr] [--window pool22] [--method midpoint] [--qs 50,90]

D1  ratio ours / PM, p05 / p50 / p95, by exchange (SH = sid >= 600000) and, for SH, before / from 20260921 (SSE switch).
D2  the same by activity quintile: a sid's mean daily record count over the window (all kinds / sides).
D3  position, independent of PM's sampler: F = where PM's value y sits in our pooled window values v, as a fraction
    (lo = share of v below y, hi = share at or below; F = (lo + hi) / 2, ties on lot sizes make [lo, hi] wide).
    Same population: mean F = q, and q falls inside [lo, hi] when PM uses the whole pool. A random sample of m orders
    spreads F with sd ~ sqrt(q (1 - q) / m), so m_hat = q (1 - q) / sd^2 sizes PM's sample (ties inflate m_hat); by
    activity quintile too: a flat m_hat = a fixed sample count, one growing with activity = a sampling ratio.
    (A member / pair-midpoint test was tried first: on lot-size values chance hits it 100 %, so it says nothing.)
"""
from __future__ import annotations

import argparse
import re
from pathlib import Path

import numpy as np
import polars as pl

import samplerr_fit as F

SSE_SWITCH = 20260921


def position(v: np.ndarray, y: float) -> tuple[float, float]:
    """(lo, hi): share of the sorted pool v below y / at or below y; NaN when y or v is missing."""
    if not np.isfinite(y) or len(v) == 0:
        return np.nan, np.nan
    yy = round(y, 6)
    return np.searchsorted(v, yy, "left") / len(v), np.searchsorted(v, yy, "right") / len(v)


def ratio_line(x: np.ndarray, y: np.ndarray) -> str:
    ok = np.isfinite(x) & np.isfinite(y) & (y != 0)
    if ok.sum() < 5:
        return f"n {int(ok.sum())}"
    r = np.quantile(x[ok] / y[ok], [0.05, 0.5, 0.95])
    return f"n {int(ok.sum()):6d}  {r[0]:.3f} / {r[1]:.3f} / {r[2]:.3f}"


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--raw", type=Path, required=True)
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--family", choices=("ZZCR", "ZZAC"), required=True)
    ap.add_argument("--tables", required=True)
    ap.add_argument("--unit", choices=("cr", "crt", "crq", "crc"), default="cr")
    F.add_pop_args(ap)
    ap.add_argument("--window", default="", help="poolN / medN / day (default ZZCR pool22, ZZAC med22)")
    ap.add_argument("--method", default="midpoint")
    ap.add_argument("--qs", default="50,90")
    ap.add_argument("--session", default="all")
    ap.add_argument("--lag", type=int, default=0)
    a = ap.parse_args()
    F.set_pop(a)
    fam = a.family
    if fam == "ZZCR":
        F.PREFIX["ZZCR"] = a.unit
    w = a.window or ("pool22" if fam == "ZZCR" else "med22")
    kind_w, n = ("day", 1) if w == "day" else (re.match(r"[a-z]+", w).group(0), int(re.sub(r"\D", "", w)))
    qwant = [int(x) for x in a.qs.split(",")]
    days = F.raw_days(a.raw, fam)
    tables = F.expand(a.tables, sorted(int(p.name) for p in (a.pm / fam).iterdir() if p.name.isdigit()))
    key = F.group_key(fam)
    pm0, qcols, _ = F.pm_table(a.pm, fam, tables[0])
    sids = sorted({int(x) for x in pm0["sid"].to_list()})
    groups = sorted({c.split(".")[0] for c in qcols})
    print(f"{fam} unit {a.unit if fam == 'ZZCR' else 'ac'} min-fills {a.min_fills} weight {a.weight} window {w} L{a.lag} method {a.method} session {a.session}; "
          f"raw {days[0]}..{days[-1]} ({len(days)}), tables {tables[0]}..{tables[-1]} ({len(tables)})", flush=True)
    sizes: dict[int, dict[tuple, np.ndarray]] = {}
    count: dict[int, dict[int, int]] = {}
    rows = []  # (table, sid, group, q, ours, pm, lo, hi, activity)
    for t in tables:
        pm, _, _ = F.pm_table(a.pm, fam, t)
        upto = [d for d in days if d <= t and (a.lag == 0 or d < t)][-n:]
        if len(upto) < n:
            print(f"  {t}: {len(upto)} raw days < {n}, skipped", flush=True)
            continue
        for d in upto:
            if d not in sizes:
                df = F.load_raw(a.raw, fam, d, a.session, sids)
                sizes[d] = F.size_lists(df, key)
                count[d] = dict(zip(*(c.to_list() for c in df.group_by("sid").len().get_columns())))
        act = {s: np.mean([count[d].get(s, 0) for d in upto]) for s in sids}
        pooled: dict[tuple, np.ndarray] = {}
        for k in set().union(*(sizes[d].keys() for d in upto)):
            pooled[k] = np.sort(np.round(np.concatenate([sizes[d][k] for d in upto if k in sizes[d]]), 6))
        est: dict[tuple, np.ndarray] = {}
        qs = [q / 100 for q in qwant]
        for k, v in pooled.items():
            if kind_w == "pool" or kind_w == "day":
                src = v if kind_w == "pool" else sizes[upto[-1]].get(k)
                if src is not None and len(src):
                    est[k] = np.quantile(src, qs, method=a.method)
            else:
                m = np.array([np.quantile(sizes[d][k], qs, method=a.method) for d in upto if k in sizes[d] and len(sizes[d][k])])
                if len(m):
                    est[k] = np.median(m, axis=0) if kind_w == "med" else m.mean(axis=0)
        for g in groups:
            code = F.KINDS[g] if fam == "ZZCR" else F.SIDES[g]
            for qi, q in enumerate(qwant):
                c = f"{g}.q{q}"
                if c not in pm.columns:
                    continue
                sub = pm.select(["sid"] + (["bar"] if fam == "ZZAC" else []) + [c]).drop_nulls(c)
                ys = sub[c].to_numpy().astype(np.float64)
                for i, r in enumerate(sub.iter_rows()):
                    sid = int(r[0])
                    k = (sid, code) if fam == "ZZCR" else (sid, code, int(r[1]))
                    v = pooled.get(k, np.empty(0))
                    ours = est[k][qi] if k in est else np.nan
                    rows.append((t, sid, g, q, ours, ys[i], *position(v, ys[i]), act[sid]))
        print(f"  {t}: done", flush=True)
    df = pl.DataFrame(rows, schema=["table", "sid", "group", "q", "ours", "pm", "lo", "hi", "act"], orient="row")
    df = df.with_columns(
        pl.when(pl.col("sid") < 600000).then(pl.lit("SZ"))
        .when(pl.col("table") < SSE_SWITCH).then(pl.lit("SH<0921")).otherwise(pl.lit("SH>=0921")).alias("ex"),
        (pl.col("act").rank("ordinal") * 5 / pl.len()).ceil().cast(pl.Int64).clip(1, 5).over(["group", "q"]).alias("aq"))
    for (g, q), d in sorted(df.group_by(["group", "q"]), key=lambda x: x[0]):
        print(f"== {g}.q{q}")
        for ex in ("SZ", "SH<0921", "SH>=0921"):
            e = d.filter(pl.col("ex") == ex)
            print(f"  D1 {ex:8s} {ratio_line(e['ours'].to_numpy(), e['pm'].to_numpy())}")
        for k in range(1, 6):
            e = d.filter(pl.col("aq") == k)
            print(f"  D2 act q{k} (mean rec/day {e['act'].min():8.0f}-{e['act'].max():8.0f}) "
                  f"{ratio_line(e['ours'].to_numpy(), e['pm'].to_numpy())}")
        for ex in ("all", "SZ", "SH<0921", "SH>=0921", "act1", "act2", "act3", "act4", "act5"):
            e = d if ex == "all" else d.filter(pl.col("aq") == int(ex[3])) if ex.startswith("act") else d.filter(pl.col("ex") == ex)
            if not len(e):
                continue
            lo, hi = e["lo"].to_numpy(), e["hi"].to_numpy()
            ok = np.isfinite(lo)
            if ok.sum() < 5:
                continue
            lo, hi, qq = lo[ok], hi[ok], q / 100
            f = (lo + hi) / 2
            sd = float(f.std())
            m_hat = qq * (1 - qq) / sd**2 if sd > 0 else np.inf
            print(f"  D3 {ex:8s} n {ok.sum():6d}  F mean {f.mean():.4f} (q {qq:.2f}) p05/p50/p95 "
                  f"{np.quantile(f, .05):.3f}/{np.median(f):.3f}/{np.quantile(f, .95):.3f} sd {sd:.4f} m_hat {m_hat:8.0f} "
                  f"q in [lo,hi] {((lo <= qq) & (qq <= hi)).mean():.3f} tie width {np.median(hi - lo):.4f}")


if __name__ == "__main__":
    main()
