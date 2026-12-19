r"""SAM S1 / S3: fit the over-days roll from SCS daily sampler rows to a rolled table (SCS sampler.nc or 224 samplerS.nc).

Backs: STATUS 0d SAM (S1 ZZWA aq / bq / bn / an as ratio profiles; S3 the roll of ZZXC ZZTS ZZQO ZZAL ZZMS).

    python research/pm_daily/sam_roll.py --fam ZZWA --target <rolled .nc> --upto 20261204 \
        [--daily-root /work/pm_ref/23/scs_hstats_r/HS300] [--out out.txt]

Daily rows: <daily-root>/<FAM>/<D>/sampler.parquet (sid, date, src_epoch, rec_epoch, fields), data days D <= --upto.
Target: netCDF x(S, D, I, V), I = 'HH:MM:SS' labels (last D used). For every target variable name it builds the daily
series to roll:
- a name that is a daily column (q, n, qa, ...) is rolled as is;
- ZZWA ratio names: aq = qa / tq, bq = qb / tq, bn = qb / (ds - tq), an = qa / (ds - tq) (ZZWA.md "Outputs": the
  consumer divides askQ / Q by aq etc.), and also a ratio of rolled parts (roll(qa) / roll(tq), ...).
Candidates: median and mean over the last N data days, N in 3 5 10 20 22, ending at --upto or the day before; label
alignment shift 0 / -300 / +300 / -60 / +60 s. Score per (variable, candidate): exact (rel 1e-12), rel 1e-6, rel 1e-3,
median ratio target / ours, pearson, n. Prints the best candidate per variable first.
"""

from __future__ import annotations

import argparse
from datetime import datetime, timedelta, timezone
from pathlib import Path

import numpy as np
import polars as pl
import xarray as xr

CST = timezone(timedelta(hours=8))
RATIO = {"aq": ("qa", "tq", None), "bq": ("qb", "tq", None), "bn": ("qb", "ds", "tq"), "an": ("qa", "ds", "tq")}


def tod(sec: int) -> str:
    return f"{sec // 3600:02d}:{sec // 60 % 60:02d}:{sec % 60:02d}"


def load_target(p: Path) -> tuple[pl.DataFrame, list[str]]:
    x = xr.open_dataset(p)
    vn = [v.decode() if isinstance(v, bytes) else str(v) for v in x["V"].values]
    il = [i.decode() if isinstance(i, bytes) else str(i) for i in x["I"].values]
    codes = []
    for c in x["S"].values:
        s = c.decode() if isinstance(c, bytes) else str(c)
        codes.append(int(float(s[:6])) if s[:6].replace(".", "").isdigit() else int(float(s)))
    arr = x["x"].isel(D=-1).values.astype(float)  # S, I, V
    rows = []
    for si, code in enumerate(codes):
        for ii, lab in enumerate(il):
            rows.append([code, lab[:8], *arr[si, ii, :].tolist()])
    df = pl.DataFrame(rows, schema=["sid", "tod"] + vn, orient="row")
    df = df.unique(subset=["sid", "tod"], keep="first")
    return df, vn


def load_daily(root: Path, fam: str, upto: str) -> tuple[list[str], dict[str, pl.DataFrame]]:
    days = sorted(p.name for p in (root / fam).iterdir() if p.name.isdigit() and p.name <= upto
                  and (p / "sampler.parquet").exists())
    out = {}
    for d in days:
        df = pl.read_parquet(root / fam / d / "sampler.parquet")
        df = df.with_columns(pl.col("sid").cast(pl.Float64).cast(pl.Int64))
        secs = [int(datetime.fromtimestamp(float(e), CST).strftime("%H")) * 3600
                + int(datetime.fromtimestamp(float(e), CST).strftime("%M")) * 60
                + int(datetime.fromtimestamp(float(e), CST).strftime("%S")) for e in df["rec_epoch"].to_list()]
        out[d] = df.with_columns(pl.Series("sec", secs))
    return days, out


def daily_series(df: pl.DataFrame, name: str) -> pl.Series | None:
    if name in df.columns:
        return df[name].cast(pl.Float64)
    if name in RATIO:
        a, b, c = RATIO[name]
        if not all(k in df.columns for k in (a, b) + ((c,) if c else ())):
            return None
        den = df[b].cast(pl.Float64) - (df[c].cast(pl.Float64) if c else 0.0)
        return pl.Series(name, np.where(den.to_numpy() != 0, df[a].cast(pl.Float64).to_numpy() / den.to_numpy(), np.nan))
    return None


def roll(days: list[str], daily: dict, name: str, n: int, end: int, how: str, shift: int) -> pl.DataFrame | None:
    use = days[max(0, end - n + 1): end + 1]
    if len(use) < n:
        return None
    parts = []
    for d in use:
        s = daily_series(daily[d], name)
        if s is None:
            return None
        parts.append(pl.DataFrame({"sid": daily[d]["sid"], "sec": daily[d]["sec"] + shift, "v": s}))
    long = pl.concat(parts)
    agg = pl.col("v").median() if how == "median" else pl.col("v").mean()
    r = long.group_by(["sid", "sec"]).agg(agg.alias("ours"))
    return r.with_columns(pl.col("sec").map_elements(tod, return_dtype=pl.Utf8).alias("tod")).drop("sec")


def ratio_of_rolls(days, daily, name, n, end, how, shift):
    a, b, c = RATIO[name]
    ra = roll(days, daily, a, n, end, how, shift)
    rb = roll(days, daily, b, n, end, how, shift)
    if ra is None or rb is None:
        return None
    m = ra.join(rb, on=["sid", "tod"], suffix="_b")
    den = m["ours_b"]
    if c:
        rc = roll(days, daily, c, n, end, how, shift)
        if rc is None:
            return None
        m = m.join(rc, on=["sid", "tod"], suffix="_c")
        den = m["ours_b"] - m["ours_c"]
    return m.select("sid", "tod", (m["ours"] / den).alias("ours"))


def score(t: pl.DataFrame, var: str, ours: pl.DataFrame) -> dict | None:
    m = t.select("sid", "tod", pl.col(var).alias("t")).join(ours, on=["sid", "tod"]).drop_nulls()
    m = m.filter(pl.col("t").is_finite() & pl.col("ours").is_finite())
    if m.height < 3:
        return None
    a, b = m["t"].to_numpy(), m["ours"].to_numpy()
    rel = np.abs(a - b) / np.maximum(np.abs(a), 1e-300)
    nz = b != 0
    return {"n": m.height, "exact": float(np.mean(rel <= 1e-12)), "1e-6": float(np.mean(rel <= 1e-6)),
            "1e-3": float(np.mean(rel <= 1e-3)), "r50": float(np.median(a[nz] / b[nz])) if nz.any() else float("nan"),
            "pearson": float(np.corrcoef(a, b)[0, 1]) if a.std() > 0 and b.std() > 0 else float("nan")}


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fam", required=True)
    ap.add_argument("--target", type=Path, required=True)
    ap.add_argument("--upto", required=True)
    ap.add_argument("--daily-root", type=Path, default=Path("/work/pm_ref/23/scs_hstats_r/HS300"))
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    t, vn = load_target(a.target)
    days, daily = load_daily(a.daily_root, a.fam, a.upto)
    lines = [f"target {a.target} vars={vn} rows={t.height}; daily days {days[0] if days else '-'}..{a.upto} n={len(days)}"]
    if days:
        lines.append(f"daily columns: {daily[days[-1]].columns}")
    end_last = len(days) - 1
    for var in vn:
        res = []
        for end, tag in ((end_last, "incl"), (end_last - 1, "excl")):
            if end < 0:
                continue
            for n in (1, 3, 5, 10, 20, 22):
                for how in ("median", "mean"):
                    for shift in (0, -300, 300, -60, 60):
                        cands = [("series", roll(days, daily, var, n, end, how, shift))]
                        if var in RATIO:
                            cands.append(("ratio_of_rolls", ratio_of_rolls(days, daily, var, n, end, how, shift)))
                        for form, ours in cands:
                            if ours is None:
                                continue
                            s = score(t, var, ours)
                            if s:
                                res.append((s["exact"], s["1e-6"], s["pearson"], f"{form} {how} N={n} {tag} shift={shift}", s))
        res.sort(key=lambda r: (r[0], r[1], r[2] if r[2] == r[2] else -1), reverse=True)
        lines.append(f"== {var}: {len(res)} candidates scored")
        for r in res[:6]:
            s = r[4]
            lines.append(f"   {r[3]:<45} exact={s['exact']:.4f} 1e-6={s['1e-6']:.4f} 1e-3={s['1e-3']:.4f} "
                         f"r50={s['r50']:.5f} pearson={s['pearson']:.5f} n={s['n']}")
    text = "\n".join(lines)
    print(text)
    if a.out:
        a.out.write_text(text + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
