r"""Fingerprint a model column from PM's captured values alone (offline, no PM run), PM and engine side by side.

    python research/pm_daily/fingerprint.py --pm <capture.bin.pm.parquet> --matrix <matrix_<D>.parquet> --date <D> \
        --cols 'zzts,zzpz.*,zzyg*' [--lake /work/tickaudit_lake] [--snap-source datayes] [--out fp.txt]

One block per column, aggregates only (no per-stock value, no cfg). Lines prefixed pm / en; the differences between the
two are usually the answer. Rows = the scored snapshots (09:30:00 .. 14:56:59 exchange time), per stock in time order.

  shape   NaN / zero / negative share, mean sign, quantiles q0 q1 q5 q25 q50 q75 q95 q99 q100, distinct values,
          bounds hit ([-1,1] / [0,1] / [0,100]), integer share, smallest step between distinct values and the share of
          values on that grid
  ratio   for v in [-1, 1]: share of rows where v is an exact small rational (denominator <= 2000) and where
          (1 + v) / (1 - v) is (an (a - b) / (a + b) count imbalance); median denominator = the size of the counts
  cadence share of consecutive rows whose value changes; P(change | trade in the interval), P(change | no trade, an order
          or cancel), P(change | no event); stepped share at 60 / 300 s
  memory  autocorrelation of the level at lags 1 / 10 / 100 rows (median over stocks), the implied half-life in seconds
          (lag 1 and lag 10), monotone share (stocks whose day is a non-decreasing or non-increasing path)
  tod     mean and sd per half hour, the first scored row (mean, zero share), |jump| at the first row after 13:00 and after
          11:00 over the median |change|
  scale   slopes of log median |value| per stock on log price, log spread in ticks, log day volume, log mean order size
          (one at a time, then all together)
  event   per-stock standardised change between rows on the interval's buy / sell trade qty, bid / ask order qty,
          bid / ask cancel qty, up / down trade-price move (pooled OLS t-values), and Spearman of the change with each
  family  (--family) Spearman between this column and every other selected column of the same family, PM and engine
"""

from __future__ import annotations

import argparse
import fnmatch
import sys
from fractions import Fraction
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
import lake as L  # noqa: E402

Q = (0, 1, 5, 25, 50, 75, 95, 99, 100)
EV = ("tb", "ts", "ob", "oa", "cb", "ca", "up", "dn")
HALF = [(34200 + 1800 * i, 34200 + 1800 * (i + 1)) for i in range(4)] + [(46800 + 1800 * i, 46800 + 1800 * (i + 1)) for i in range(4)]


def tod(epoch: pl.Expr) -> pl.Expr:
    return ((epoch + 28800) % 86400).cast(pl.Float64)


def events(date: int, sids: list[int], lake: Path, snap_src: str) -> tuple[pl.DataFrame, pl.DataFrame]:
    """Per (sid, second): buy / sell trade qty, bid / ask order qty, bid / ask cancel qty, last trade price; and per stock
    the scale inputs (mean trade price, day volume, mean order qty, median spread in ticks)."""
    sh, so, st, qs, qz = L.check(date, snap_src, lake)
    con = duckdb.connect()
    con.register("want", pl.DataFrame({"sid": sids}))
    s = lambda c: f"floor(((({c}) / 1e9 + 28800) % 86400))"  # noqa: E731
    j = "JOIN want w ON w.sid = x.securityId::INT WHERE stream LIKE '%_stock'"
    q = f"""
    SELECT securityId::INT sid, {s('tickTimeNs')} sec,
      CASE WHEN type='T' THEN 'T' WHEN type='A' THEN 'O' ELSE 'C' END k,
      CASE WHEN type='T' THEN (CASE flag WHEN 'B' THEN 1 WHEN 'S' THEN -1 ELSE (CASE WHEN buyOrderNo > sellOrderNo THEN 1 ELSE -1 END) END)
           ELSE (CASE flag WHEN 'B' THEN 1 ELSE -1 END) END d, qty / 1e3 q, CASE WHEN type='T' THEN price / 1e3 END p
      FROM read_parquet('{sh}') x {j} AND type IN ('T','A','D')
    UNION ALL SELECT securityId::INT, {s('transactTimeNs')}, 'O', CASE side WHEN '1' THEN 1 ELSE -1 END, orderQty / 1e2, NULL
      FROM read_parquet('{so}') x {j}
    UNION ALL SELECT securityId::INT, {s('transactTimeNs')}, CASE WHEN execType='F' THEN 'T' ELSE 'C' END,
      CASE WHEN execType='F' THEN (CASE WHEN bidApplSeqNum > offerApplSeqNum THEN 1 ELSE -1 END)
           ELSE (CASE WHEN bidApplSeqNum <> 0 THEN 1 ELSE -1 END) END, lastQty / 1e2, CASE WHEN execType='F' THEN lastPx / 1e4 END
      FROM read_parquet('{st}') x {j} AND execType IN ('F','4')"""
    ev = con.sql(f"""SELECT sid, sec,
        sum(q) FILTER (k='T' AND d=1) tb, sum(q) FILTER (k='T' AND d=-1) ts, sum(q) FILTER (k='O' AND d=1) ob,
        sum(q) FILTER (k='O' AND d=-1) oa, sum(q) FILTER (k='C' AND d=1) cb, sum(q) FILTER (k='C' AND d=-1) ca,
        last(p ORDER BY p IS NULL DESC) lp
        FROM ({q}) GROUP BY sid, sec ORDER BY sid, sec""").pl().fill_null(0.0)
    sc = con.sql(f"""SELECT sid, avg(p) FILTER (k='T') px, sum(q) FILTER (k='T') vol, avg(q) FILTER (k='O') osz
        FROM ({q}) WHERE sec >= 34200 GROUP BY sid""").pl()
    sp = con.sql(" UNION ALL ".join(
        f"SELECT securityId::INT sid, median((ask1_price - bid1_price) / {d}) spr FROM read_parquet('{f}') x {j} "
        f"AND bid1_price > 0 AND ask1_price > bid1_price AND {s('timeNs')} BETWEEN 34200 AND 53820 GROUP BY 1"
        for f, d in ((qs, 10.0), (qz, 1e4)))).pl()  # one 0.01 tick: SH price x1e3, SZ snapshot price x1e6
    con.close()
    i64 = pl.col("sid").cast(pl.Int64)
    return ev.with_columns(i64, pl.col("sec").cast(pl.Float64)), sc.with_columns(i64).join(sp.with_columns(i64), on="sid", how="left")


def at_rows(rows: pl.DataFrame, ev: pl.DataFrame) -> pl.DataFrame:
    """Per scored row: the events since the previous row of the stock (by second), and the trade-price move."""
    cum = ev.sort("sid", "sec").with_columns([pl.col(c).cum_sum().over("sid").alias(c) for c in EV[:6]])
    cum = cum.with_columns(pl.when(pl.col("lp") > 0).then(pl.col("lp")).forward_fill().over("sid").alias("lp"))
    r = rows.select("sid", "_r", "_t").with_columns(pl.col("_t").floor().alias("sec")).sort("sid", "sec")
    r = r.join_asof(cum.select("sid", "sec", *EV[:6], "lp"), on="sec", by="sid", strategy="backward").sort("_r")
    r = r.with_columns([pl.col(c).fill_null(0.0) for c in EV[:6]])
    d = [(pl.col(c) - pl.col(c).shift(1).over("sid")).alias(c) for c in EV[:6]]
    mv = (pl.col("lp") - pl.col("lp").shift(1).over("sid"))
    return r.with_columns(d + [mv.clip(lower_bound=0).alias("up"), (-mv).clip(lower_bound=0).alias("dn")]).select("_r", *EV)


def rat_share(v: np.ndarray, maxden: int = 2000) -> tuple[float, float]:
    if len(v) == 0:
        return float("nan"), float("nan")
    hit, den = 0, []
    for x in v:
        f = Fraction(float(x)).limit_denominator(maxden)
        if abs(float(f) - x) <= 1e-12 * max(1.0, abs(x)):
            hit += 1
            den.append(f.denominator)
    return hit / len(v), float(np.median(den)) if den else float("nan")


def fmt(x: float) -> str:
    if x != x:
        return "nan"
    a = abs(x)
    return f"{x:.0f}" if a >= 1e5 else f"{x:.4g}"


def shape(v: np.ndarray, rng: np.random.Generator) -> list[str]:
    n = len(v)
    fin = v[np.isfinite(v)]
    out = [f"n {n} nan {1 - len(fin) / max(n, 1):.3f}"]
    if len(fin) == 0:
        return out + ["all NaN"]
    qs = np.percentile(fin, Q)
    u = np.unique(fin)
    gaps = np.diff(u)
    step = float(gaps[gaps > 0].min()) if len(u) > 1 else float("nan")
    ongrid = float(np.mean(np.abs(fin / step - np.round(fin / step)) < 1e-6)) if step == step and step > 0 else float("nan")
    out.append(f"zero {np.mean(fin == 0):.3f} neg {np.mean(fin < 0):.3f} sign {np.mean(np.sign(fin)):+.3f} "
               f"distinct {len(u)} int {np.mean(fin == np.round(fin)):.3f} step {fmt(step)} ongrid {ongrid:.3f}")
    out.append("q " + " ".join(fmt(x) for x in qs))
    b = [nm for nm, lo, hi in (("[-1,1]", -1, 1), ("[0,1]", 0, 1), ("[0,100]", 0, 100)) if qs[0] >= lo and qs[-1] <= hi]
    sub = fin[(fin >= -1) & (fin <= 1)]
    sub = rng.choice(sub, size=min(len(sub), 4000), replace=False) if len(sub) else sub
    r1, d1 = rat_share(sub)
    ab = sub[np.abs(sub) < 1]
    r2, d2 = rat_share((1 + ab) / (1 - ab))
    out.append(f"bounds {' '.join(b) or '-'} rational v {r1:.3f} (den {fmt(d1)}) a/b {r2:.3f} (den {fmt(d2)})")
    return out


RTOL = 0.0  # --rtol


def per_stock(df: pl.DataFrame, col: str) -> list[str]:
    """cadence / memory / tod over the (sid, _t, value, events) frame, rows in time order per stock."""
    v = df[col].to_numpy().astype(np.float64)
    sid = df["sid"].to_numpy()
    t = df["_t"].to_numpy()
    same = np.r_[False, sid[1:] == sid[:-1]]
    dv = np.where(same, np.r_[np.nan, np.diff(v)], np.nan)
    ok = same & np.isfinite(dv)
    ch = ok & (dv != 0)
    if RTOL > 0:  # a change only above RTOL relative to the larger of the two values
        vp = np.r_[np.nan, v[:-1]]
        ch = ok & (np.abs(dv) > RTOL * np.maximum(np.abs(v), np.abs(vp)))
    tr = (df["tb"].to_numpy() + df["ts"].to_numpy()) > 0
    oc = ((df["ob"].to_numpy() + df["oa"].to_numpy() + df["cb"].to_numpy() + df["ca"].to_numpy()) > 0) & ~tr
    no = ~tr & ~oc
    pc = lambda m: f"{ch[ok & m].sum() / max((ok & m).sum(), 1):.3f}"  # noqa: E731
    tc = t[ch]
    st = " ".join(f"{s}s:{np.mean((tc % s) < 3):.2f}" for s in (60, 300)) if len(tc) else "-"
    out = [f"cadence change {ch.sum() / max(ok.sum(), 1):.3f} | trade {pc(tr)} order/cancel only {pc(oc)} none {pc(no)} | at step {st}"]
    # memory, per stock
    starts = np.flatnonzero(~same)
    ends = np.r_[starts[1:], len(v)]
    ac = {1: [], 10: [], 100: []}
    mono = []
    dt = []
    for a, b in zip(starts, ends):
        x = v[a:b]
        x = x[np.isfinite(x)]
        if len(x) < 200 or np.std(x) == 0:
            continue
        xc = x - x.mean()
        den = float(xc @ xc)
        for k in ac:
            ac[k].append(float(xc[:-k] @ xc[k:]) / den)
        d = np.diff(x)
        mono.append(np.all(d >= 0) or np.all(d <= 0))
        dt.append(float(np.median(np.diff(t[a:b]))))
    if ac[1]:
        a1, a10, a100 = (float(np.median(ac[k])) for k in (1, 10, 100))
        sec = float(np.median(dt))
        hl = lambda r, k: (k * sec * np.log(2) / -np.log(r)) if 0 < r < 1 else float("nan")  # noqa: E731
        out.append(f"memory acf {a1:.4f} {a10:.4f} {a100:.4f} | half-life s (lag1) {fmt(hl(a1, 1))} (lag10) {fmt(hl(a10, 10))} "
                   f"(lag100) {fmt(hl(a100, 100))} | row dt {sec:.1f}s | monotone {np.mean(mono):.3f}")
    else:
        out.append("memory - (constant or short)")
    hh = []
    for lo, hi in HALF:
        m = (t >= lo) & (t < hi) & np.isfinite(v)
        hh.append(f"{fmt(v[m].mean()) if m.any() else '-'}/{fmt(v[m].std()) if m.any() else '-'}")
    first = v[starts]
    first = first[np.isfinite(first)]
    md = np.median(np.abs(dv[ok & (dv != 0)])) if ch.any() else float("nan")
    jump = lambda s0: np.median(np.abs(dv[ok & (t >= s0) & np.r_[True, t[:-1] < s0]])) / md if md == md and md > 0 else float("nan")  # noqa: E731
    out.append("tod mean/sd per half hour " + " ".join(hh))
    out.append(f"tod first row mean {fmt(first.mean()) if len(first) else '-'} zero {np.mean(first == 0) if len(first) else float('nan'):.3f} "
               f"| jump/median|d| 13:00 {fmt(jump(46800))} 11:00 {fmt(jump(39600))}")
    return out


def scale(df: pl.DataFrame, col: str, sc: pl.DataFrame) -> str:
    m = df.group_by("sid").agg(pl.col(col).abs().median().alias("m")).join(sc, on="sid").filter(
        (pl.col("m") > 0) & (pl.col("px") > 0) & (pl.col("vol") > 0) & (pl.col("osz") > 0) & (pl.col("spr") > 0)).drop_nulls()
    if m.height < 20:
        return "scale -"
    y = np.log(m["m"].to_numpy())
    X = {k: np.log(m[k].to_numpy()) for k in ("px", "spr", "vol", "osz")}
    one = []
    for k, x in X.items():
        b = np.polyfit(x, y, 1)[0]
        one.append(f"{k} {b:+.2f}")
    A = np.column_stack([np.ones(len(y))] + list(X.values()))
    coef, *_ = np.linalg.lstsq(A, y, rcond=None)
    r2 = 1 - np.var(y - A @ coef) / np.var(y)
    return f"scale slope {' '.join(one)} | joint {' '.join(f'{k} {c:+.2f}' for k, c in zip(X, coef[1:]))} R2 {r2:.2f} (n {m.height})"


def rank(x: np.ndarray) -> np.ndarray:
    return pl.Series(x).rank("average").to_numpy()


def event(df: pl.DataFrame, col: str) -> str:
    d = df.with_columns((pl.col(col) - pl.col(col).shift(1).over("sid")).alias("_d")).drop_nulls(["_d", *EV]).filter(pl.col("_d").is_finite())
    if d.height < 1000:
        return "event -"
    z = lambda c: ((pl.col(c) - pl.col(c).mean().over("sid")) / pl.col(c).std().over("sid")).fill_nan(0).fill_null(0).alias(c)  # noqa: E731
    d = d.with_columns([z(c) for c in ("_d", *EV)])
    y = d["_d"].to_numpy()
    A = np.column_stack([d[c].to_numpy() for c in EV])
    coef, *_ = np.linalg.lstsq(A, y, rcond=None)
    res = y - A @ coef
    se = np.sqrt(np.diag(np.linalg.pinv(A.T @ A)) * res.var())
    ry = rank(y)
    sp = [np.corrcoef(ry, rank(A[:, i]))[0, 1] for i in range(len(EV))]
    return ("event t " + " ".join(f"{c} {b / s:+.0f}" for c, b, s in zip(EV, coef, se))
            + f" R2 {1 - res.var() / y.var():.3f} | spearman " + " ".join(f"{c} {x:+.3f}" for c, x in zip(EV, sp)))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--cols", required=True, help="comma list of names or globs")
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--snap-source", default="datayes")
    ap.add_argument("--family", action="store_true", help="also the Spearman between the selected columns of one family")
    ap.add_argument("--out", type=Path)
    ap.add_argument("--rtol", type=float, default=0.0, help="cadence: count a change only above this relative size")
    a = ap.parse_args()
    global RTOL
    RTOL = a.rtol
    names = [c for c in pl.read_parquet_schema(a.pm) if c not in ("sid", "src_epoch") and not c.startswith("_")]
    pats = [p.strip() for p in a.cols.split(",") if p.strip()]
    cols = [n for n in names if any(fnmatch.fnmatchcase(n, p) for p in pats)]
    if not cols:
        raise SystemExit(f"no column matches {pats}")
    have = set(pl.read_parquet_schema(a.matrix))
    key = ["sid", "src_epoch"]
    pm = pl.read_parquet(a.pm, columns=key + cols).with_columns(pl.col("sid").cast(pl.Int64))
    en = pl.read_parquet(a.matrix, columns=key + [c for c in cols if c in have]).with_columns(pl.col("sid").cast(pl.Int64))
    en = en.join(pm.select(key), on=key, how="semi")  # the rows PM scored
    sids = sorted(pm["sid"].unique().to_list())
    ev, sc = events(a.date, sids, a.lake, a.snap_source)
    rng = np.random.default_rng(0)
    frames = {}
    for tag, df in (("pm", pm), ("en", en)):
        df = df.sort(key).with_columns(tod(pl.col("src_epoch")).alias("_t")).with_row_index("_r")
        frames[tag] = df.join(at_rows(df, ev), on="_r").sort("_r")
    lines = [f"# fingerprint {a.date}: {len(cols)} columns, {len(sids)} stocks, pm rows {pm.height}, en rows {en.height}"]
    for c in cols:
        lines.append(f"== {c}")
        for tag, df in frames.items():
            if c not in df.columns:
                lines.append(f"  {tag}: not built")
                continue
            block = shape(df[c].to_numpy().astype(np.float64), rng) + per_stock(df, c) + [scale(df, c, sc), event(df, c)]
            lines += [f"  {tag} {ln}" for ln in block]
        if a.family:
            fam = c.split(".")[0].rstrip("0123456789")
            sib = [o for o in cols if o != c and o.split(".")[0].rstrip("0123456789") == fam]
            for tag, df in frames.items():
                if c in df.columns and sib:
                    x = rank(df[c].fill_nan(None).fill_null(0).to_numpy())
                    lines.append(f"  {tag} family " + " ".join(
                        f"{o} {np.corrcoef(x, rank(df[o].fill_nan(None).fill_null(0).to_numpy()))[0, 1]:+.3f}" for o in sib if o in df.columns))
    txt = "\n".join(lines) + "\n"
    if a.out:
        a.out.write_text(txt)
    print(txt, end="")


if __name__ == "__main__":
    main()
