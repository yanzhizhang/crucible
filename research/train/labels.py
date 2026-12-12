r"""Training labels for the tk5m skeleton: a registry of forward-return definitions chosen by name in the config.

A label function takes the panel (sorted by date, sid, exchange time; one row per scored snapshot), the column names,
an optional index price series and its own parameters, and returns one float64 per row (NaN = no label: the row is
dropped from training). A new definition is one function decorated with ``@register("name")``.

Time: the exchange second of day (Beijing). Forward values are looked up by an explicit (group, clock) search, never by
shifting rows, so a gap (suspension, sparse snapshots) cannot pair a row with the wrong future. Two clocks:

* ``trading`` (default): seconds since 09:30 with the 11:30-13:00 break removed; a horizon may span the break.
* ``session``: the plain second of day; a horizon that would leave the morning (11:30) or pass ``day_end`` gives NaN.

Either way a target past ``day_end`` (default 14:57:00, the end of continuous trading) gives NaN.

Common parameters (all variants):

* ``price``: panel column of the row's price (mid or last); required.
* ``horizon_s`` (seconds on the clock) or ``horizon_rows`` (rows of the same date and sid); exactly one.
* ``units``: ``ret`` (p1 / p0 - 1), ``bp`` (ret x 1e4), ``log`` (ln p1 / p0).
* ``clip``: a number c (clip to [-c, c]) or [lo, hi], in the output units; applied last.
* ``clock``, ``day_end``, ``max_stale_s`` (as-of price older than this before the target gives NaN; default off).
* ``hedge``: optional table: ``index_col`` (a panel column holding the index price at each row; the series is the
  distinct (date, time, price) of the panel) or ``index_file`` (parquet with ``date``, ``index_time_col`` (default
  ``s``), ``index_price_col`` (default ``price``)); ``method`` ``diff`` (stock - index) or ``beta`` (stock - beta x
  index) with ``beta`` a number or ``ols`` (per sid over the labeled rows of the training window).
"""

from __future__ import annotations

from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import numpy as np
import polars as pl

MORNING_START, MORNING_END, AFTERNOON_START = 34200.0, 41400.0, 46800.0
DAY_END = 53820.0  # 14:57:00, end of continuous trading
KEY_STRIDE = 1.0e5  # > any clock value: group * stride + clock is one sorted search key

LabelFn = Callable[..., np.ndarray]
LABELS: dict[str, LabelFn] = {}


def register(name: str) -> Callable[[LabelFn], LabelFn]:
    """Register a label function under ``name``."""

    def deco(fn: LabelFn) -> LabelFn:
        if name in LABELS:
            raise ValueError(f"label {name!r} registered twice")
        LABELS[name] = fn
        return fn

    return deco


@dataclass(frozen=True)
class Cols:
    """Panel column names."""

    date: str = "date"
    sid: str = "sid"
    exch: str = "s"
    local: str = "lsod"


def trading_clock(s: np.ndarray) -> np.ndarray:
    """Return seconds since 09:30 with the lunch break removed (a lunch time maps to 11:30)."""
    return np.where(
        s <= MORNING_END,
        s - MORNING_START,
        np.where(s < AFTERNOON_START, MORNING_END - MORNING_START, s - AFTERNOON_START + 7200.0),
    )


def to_units(ratio: np.ndarray, units: str) -> np.ndarray:
    """Turn a price ratio p1 / p0 into the label units."""
    with np.errstate(divide="ignore", invalid="ignore"):
        if units == "ret":
            return ratio - 1.0
        if units == "bp":
            return (ratio - 1.0) * 1e4
        if units == "log":
            return np.log(ratio)
    raise ValueError(f"units {units!r}: expected ret, bp or log")


@dataclass
class Series:
    """Values sorted by (group, clock), with the search key and running sums for window means."""

    group: np.ndarray
    clock: np.ndarray
    value: np.ndarray

    def __post_init__(self) -> None:
        """Build the key and prefix sums."""
        self.key = self.group * KEY_STRIDE + self.clock
        if np.any(np.diff(self.key) < 0):
            raise ValueError("series not sorted by (group, clock)")
        nan = ~np.isfinite(self.value)
        self.csum = np.concatenate([[0.0], np.cumsum(np.where(nan, 0.0, self.value))])
        self.cnan = np.concatenate([[0], np.cumsum(nan)])

    def asof(self, group: np.ndarray, clock: np.ndarray, max_stale: float | None) -> np.ndarray:
        """Return the last value at or before ``clock`` in the same group (NaN when none or too stale)."""
        j = np.searchsorted(self.key, group * KEY_STRIDE + clock, side="right") - 1
        jc = np.clip(j, 0, len(self.key) - 1)
        ok = (j >= 0) & (self.group[jc] == group)
        if max_stale is not None:
            ok &= clock - self.clock[jc] <= max_stale
        return np.where(ok, self.value[jc], np.nan)

    def window_mean(self, group: np.ndarray, c0: np.ndarray, c1: np.ndarray) -> np.ndarray:
        """Return the mean of the values with clock in (c0, c1] of the same group (NaN when empty or any NaN)."""
        lo = np.searchsorted(self.key, group * KEY_STRIDE + c0, side="right")
        hi = np.searchsorted(self.key, group * KEY_STRIDE + c1, side="right")
        n = hi - lo
        with np.errstate(divide="ignore", invalid="ignore"):
            m = (self.csum[hi] - self.csum[lo]) / n
        return np.where((n > 0) & (self.cnan[hi] - self.cnan[lo] == 0), m, np.nan)


def _groups(panel: pl.DataFrame, c: Cols) -> np.ndarray:
    """Return a group id per row, one per (date, sid) run; the panel must be sorted by (date, sid, exch)."""
    d, sid = panel[c.date].to_numpy(), panel[c.sid].to_numpy()
    change = (d[1:] != d[:-1]) | (sid[1:] != sid[:-1])
    return np.concatenate([[0], np.cumsum(change)]).astype(np.float64)


def _date_ids(dates: np.ndarray, universe: np.ndarray) -> np.ndarray:
    """Map dates onto positions in the sorted ``universe`` (-1 when absent)."""
    pos = np.searchsorted(universe, dates)
    pos = np.clip(pos, 0, max(len(universe) - 1, 0))
    return np.where(universe[pos] == dates, pos, -1).astype(np.float64)


def _in_day(s: np.ndarray, day_end: float) -> np.ndarray:
    """Return whether an exchange time is inside continuous trading (09:30 .. day_end, not the break)."""
    return (s >= MORNING_START) & (s <= day_end) & ~((s > MORNING_END) & (s < AFTERNOON_START))


@dataclass
class Targets:
    """Per row: start clock, target clock, and whether a forward value exists."""

    c0: np.ndarray
    c1: np.ndarray
    valid: np.ndarray
    in_day: np.ndarray
    row: np.ndarray | None  # target row index for a row horizon


def _turnover_targets(
    panel: pl.DataFrame, c: Cols, p: dict[str, Any], cl: np.ndarray, in_day: np.ndarray
) -> Targets:
    """Return the volume-clock targets: the first row whose cumulative turnover / volume reaches this row's + N.

    ``turnover_col`` names the cumulative turnover or volume column, N = ``horizon_turnover``; none when the day (or the
    morning, under the session clock) ends first. Return variance scales with traded volume, so such a label has a
    near-constant std across sessions. ``horizon_turnover_k`` = k instead makes N activity-scaled per (date, sid):
    k x the median turnover per 60-s bucket of exchange time over ``activity_window`` = [lo, hi) seconds of day (default
    the whole continuous day), the same-day value (a label may look ahead).
    """
    if "turnover_col" not in p:
        raise ValueError(
            "label: horizon_turnover needs 'turnover_col' (a cumulative turnover or volume column)"
        )
    cum = panel[p["turnover_col"]].to_numpy().astype(np.float64)
    s_all = panel[c.exch].to_numpy().astype(np.float64)
    g = _groups(panel, c)
    idx = np.arange(len(cum))
    # rows are sorted by (date, sid, exch) and cum is non-decreasing within a group: search each group's slice
    starts = np.r_[0, np.flatnonzero(np.diff(g)) + 1]
    ends = np.r_[starts[1:], len(g)]
    j = np.full(len(cum), -1, dtype=np.int64)
    k = p.get("horizon_turnover_k")
    lo_w, hi_w = (float(x) for x in p.get("activity_window", (MORNING_START, DAY_END + 1)))
    for a, b in zip(starts, ends, strict=True):
        seg = np.maximum.accumulate(np.nan_to_num(cum[a:b], nan=-np.inf))
        if k is None:
            n = float(p["horizon_turnover"])
        else:  # k x the median 60-s bucket turnover of this stock-day inside the activity window
            ss = s_all[a:b]
            inc = np.diff(np.where(np.isfinite(seg), seg, np.nan), prepend=np.nan)
            m = np.isfinite(inc) & (ss >= lo_w) & (ss < hi_w) & _in_day(ss, DAY_END)
            if not m.any():
                continue
            bk = np.floor(ss[m] / 60.0)
            u, inv = np.unique(bk, return_inverse=True)
            per = np.bincount(inv, weights=inc[m], minlength=len(u))
            n = float(k) * float(np.median(per))
            if not n > 0:
                continue
        j[a:b] = a + np.searchsorted(seg, seg + n, side="left")
    ok = (j < len(cum)) & (j >= 0)
    jc = np.clip(j, 0, len(cum) - 1)
    ok &= (g[jc] == g) & in_day[jc] & np.isfinite(cum) & (jc > idx)
    s = panel[c.exch].to_numpy().astype(np.float64)
    if p.get("clock", "trading") == "session":
        ok &= (s[jc] <= MORNING_END) == (s <= MORNING_END)
    return Targets(cl, cl[jc], in_day & ok, in_day, jc)


def targets(panel: pl.DataFrame, c: Cols, p: dict[str, Any]) -> Targets:
    """Compute the forward target of every row from the horizon / clock / day_end parameters."""
    s = panel[c.exch].to_numpy().astype(np.float64)
    clock = p.get("clock", "trading")
    day_end = float(p.get("day_end", DAY_END))
    keys = ("horizon_s", "horizon_rows", "to", "horizon_turnover", "horizon_turnover_k")
    if sum(k in p for k in keys) != 1:
        raise ValueError(f"label: give exactly one of {', '.join(keys)}")
    cl = trading_clock(s) if clock == "trading" else s
    if clock not in ("trading", "session"):
        raise ValueError(f"label clock {clock!r}: expected trading or session")
    in_day = _in_day(s, day_end)
    if "horizon_turnover" in p or "horizon_turnover_k" in p:
        return _turnover_targets(panel, c, p, cl, in_day)
    # "to": "close" = the day end; "bar:<s>" = the end of the current <s>-second bar of the trading clock
    if "to" in p:
        if clock != "trading":
            raise ValueError("label 'to' needs the trading clock")
        end = trading_clock(np.array([day_end]))[0]
        to = str(p["to"])
        if to == "close":
            c1 = np.full_like(cl, end)
        elif to.startswith("bar:"):
            w = float(to[4:])
            c1 = np.minimum((np.floor(cl / w) + 1.0) * w, end)
        else:
            raise ValueError(f"label to {to!r}: expected close or bar:<seconds>")
        return Targets(cl, c1, in_day & (c1 > cl), in_day, None)
    if "horizon_s" in p:
        h = float(p["horizon_s"])
        c1 = cl + h
        if clock == "trading":
            ok = c1 <= trading_clock(np.array([day_end]))[0]
        else:  # c1 is a second of day here: stay in the row's half of the day
            ok = np.where(s <= MORNING_END, c1 <= MORNING_END, c1 <= day_end)
        return Targets(cl, c1, in_day & ok, in_day, None)
    n = int(p["horizon_rows"])
    if n < 1:
        raise ValueError("horizon_rows must be >= 1")
    g = _groups(panel, c)
    j = np.arange(len(s)) + n
    jc = np.clip(j, 0, max(len(s) - 1, 0))
    ok = (j < len(s)) & (g[jc] == g) & in_day[jc]
    if clock == "session":
        ok &= (s[jc] <= MORNING_END) == (s <= MORNING_END)
    return Targets(cl, cl[jc], in_day & ok, in_day, jc)


def _index_series(panel: pl.DataFrame, c: Cols, hedge: dict[str, Any], clock: str) -> Series:
    """Build the index price series named by ``hedge`` (panel column or parquet file), grouped by date."""
    if "index_col" in hedge:
        df = panel.select(
            pl.col(c.date).alias("d"),
            pl.col(c.exch).alias("t"),
            pl.col(hedge["index_col"]).alias("px"),
        )
    elif "index_file" in hedge:
        df = pl.read_parquet(Path(hedge["index_file"])).select(
            pl.col(hedge.get("index_date_col", "date")).alias("d"),
            pl.col(hedge.get("index_time_col", "s")).alias("t"),
            pl.col(hedge.get("index_price_col", "price")).alias("px"),
        )
    else:
        raise ValueError("hedge: give index_col or index_file")
    df = df.unique(["d", "t"], keep="first").sort("d", "t")
    dates = np.unique(panel[c.date].to_numpy())
    g = _date_ids(df["d"].to_numpy(), dates)
    t = df["t"].to_numpy().astype(np.float64)
    keep = (g >= 0) & _in_day(t, DAY_END)
    cl = trading_clock(t) if clock == "trading" else t
    return Series(g[keep], cl[keep], df["px"].to_numpy().astype(np.float64)[keep])


def _apply_hedge(
    panel: pl.DataFrame, c: Cols, y: np.ndarray, x: np.ndarray, hedge: dict[str, Any]
) -> np.ndarray:
    """Subtract the index part: y - x (diff) or y - beta x (beta: number or per-sid ols)."""
    method = hedge.get("method", "diff")
    if method == "diff":
        return y - x
    if method != "beta":
        raise ValueError(f"hedge method {method!r}: expected diff or beta")
    beta = hedge.get("beta", 1.0)
    if beta != "ols":
        return y - float(beta) * x
    df = pl.DataFrame({"sid": panel[c.sid], "y": y, "x": x})
    fit = df.filter(pl.col("y").is_finite() & pl.col("x").is_finite())
    b = fit.group_by("sid").agg((pl.cov("x", "y") / pl.col("x").var()).alias("beta"))
    bb = (
        df.join(b, on="sid", how="left", maintain_order="left")["beta"]
        .fill_nan(None)
        .fill_null(0.0)
    )
    return y - bb.to_numpy() * x


def _clip(y: np.ndarray, clip: Any) -> np.ndarray:
    """Clip to [-c, c] or [lo, hi]; None = no clip."""
    if clip is None:
        return y
    lo, hi = (-float(clip), float(clip)) if np.isscalar(clip) else (float(clip[0]), float(clip[1]))
    return np.clip(y, lo, hi)


def _forward(
    panel: pl.DataFrame,
    c: Cols,
    p: dict[str, Any],
    reduce: str,
    index: Series | None,
) -> np.ndarray:
    """Shared body: stock (and index) forward value / now, in units, hedged when asked."""
    if "price" not in p:
        raise ValueError("label: 'price' (the panel column of the row's price) is required")
    tg = targets(panel, c, p)
    g = _groups(panel, c)
    px = panel[p["price"]].to_numpy().astype(np.float64)
    stale = p.get("max_stale_s")
    m = tg.in_day  # the forward series holds continuous-trading rows only
    ser = Series(g[m], tg.c0[m], px[m])
    p0 = px
    if reduce == "point":
        p1 = px[tg.row] if tg.row is not None else ser.asof(g, tg.c1, stale)
    else:
        p1 = ser.window_mean(g, tg.c0, tg.c1)
    with np.errstate(divide="ignore", invalid="ignore"):
        y = to_units(p1 / p0, p.get("units", "ret"))
    hedge = p.get("hedge")
    if hedge:
        if index is None:
            raise ValueError("hedge given but no index series")
        dg = _date_ids(panel[c.date].to_numpy(), np.unique(panel[c.date].to_numpy()))
        i0 = index.asof(dg, tg.c0, stale)
        i1 = (
            index.asof(dg, tg.c1, stale)
            if reduce == "point"
            else index.window_mean(dg, tg.c0, tg.c1)
        )
        with np.errstate(divide="ignore", invalid="ignore"):
            x = to_units(i1 / i0, p.get("units", "ret"))
        y = _apply_hedge(panel, c, y, x, hedge)
    y = np.where(tg.valid & (p0 > 0) & np.isfinite(y), y, np.nan)
    return y


@register("fwd_return")
def fwd_return(panel: pl.DataFrame, c: Cols, index: Series | None, **p: Any) -> np.ndarray:
    """Point-to-point forward return of ``price`` over the horizon (optionally index-hedged)."""
    return _clip(_forward(panel, c, p, "point", index), p.get("clip"))


@register("fwd_mean_return")
def fwd_mean_return(panel: pl.DataFrame, c: Cols, index: Series | None, **p: Any) -> np.ndarray:
    """Return of the mean ``price`` over (t, t + h] against the price at t (optionally index-hedged)."""
    return _clip(_forward(panel, c, p, "mean", index), p.get("clip"))


@register("fwd_vwap_return")
def fwd_vwap_return(panel: pl.DataFrame, c: Cols, index: Series | None, **p: Any) -> np.ndarray:
    """VWAP over (t, t + h] from cumulative amount / volume, against ``price`` at t (optionally index-hedged).

    ``cum_amount`` / ``cum_volume`` name the panel's cumulative turnover and volume columns. The best match to PM's alpha on
    all four sessions (7 days, 2026-12-12) is this label at h = 1 min against mid(t); hedging barely matters. An index hedge
    uses the index's point return over the same horizon (an index has no volume).
    """
    if "price" not in p or "cum_amount" not in p or "cum_volume" not in p:
        raise ValueError("fwd_vwap_return: 'price', 'cum_amount' and 'cum_volume' are required")
    tg = targets(panel, c, p)
    g = _groups(panel, c)
    m = tg.in_day
    stale = p.get("max_stale_s")
    amt = panel[p["cum_amount"]].to_numpy().astype(np.float64)
    vol = panel[p["cum_volume"]].to_numpy().astype(np.float64)
    a1 = Series(g[m], tg.c0[m], amt[m]).asof(g, tg.c1, stale)
    v1 = Series(g[m], tg.c0[m], vol[m]).asof(g, tg.c1, stale)
    p0 = panel[p["price"]].to_numpy().astype(np.float64)
    with np.errstate(divide="ignore", invalid="ignore"):
        vwap = (a1 - amt) / (v1 - vol)
        y = to_units(vwap / p0, p.get("units", "ret"))
    hedge = p.get("hedge")
    if hedge:
        if index is None:
            raise ValueError("hedge given but no index series")
        dg = _date_ids(panel[c.date].to_numpy(), np.unique(panel[c.date].to_numpy()))
        with np.errstate(divide="ignore", invalid="ignore"):
            x = to_units(
                index.asof(dg, tg.c1, stale) / index.asof(dg, tg.c0, stale), p.get("units", "ret")
            )
        y = _apply_hedge(panel, c, y, x, hedge)
    y = np.where(tg.valid & (p0 > 0) & (v1 > vol) & np.isfinite(y), y, np.nan)
    return _clip(y, p.get("clip"))


@register("fwd_return_xs")
def fwd_return_xs(panel: pl.DataFrame, c: Cols, index: Series | None, **p: Any) -> np.ndarray:
    """``fwd_return`` minus its cross-sectional mean per (date, ``bucket_s`` bucket of exchange time)."""
    y = _forward(panel, c, p, "point", index)
    b = np.floor(panel[c.exch].to_numpy() / float(p.get("bucket_s", 3.0)))
    df = pl.DataFrame({"d": panel[c.date], "b": b, "y": y}).with_columns(pl.col("y").fill_nan(None))
    m = df.select(pl.col("y").mean().over("d", "b")).to_series().fill_null(np.nan).to_numpy()
    return _clip(y - m, p.get("clip"))


def is_sorted(panel: pl.DataFrame, c: Cols) -> bool:
    """Return whether the panel is sorted by (date, sid, exch)."""
    d, sid, t = (panel[k].to_numpy() for k in (c.date, c.sid, c.exch))
    a, b = slice(None, -1), slice(1, None)
    ok = (d[a] < d[b]) | (
        (d[a] == d[b]) & ((sid[a] < sid[b]) | ((sid[a] == sid[b]) & (t[a] <= t[b])))
    )
    return bool(ok.all())


def _winsor_mad(
    panel: pl.DataFrame, c: Cols, y: np.ndarray, k: float, bucket_s: float
) -> np.ndarray:
    """Clip to median +- k x MAD per cross-section (date, ``bucket_s`` bucket of exchange time); NaN stays NaN."""
    b = np.floor(panel[c.exch].to_numpy() / bucket_s)
    df = pl.DataFrame({"d": panel[c.date], "b": b, "y": y}).with_columns(pl.col("y").fill_nan(None))
    med = pl.col("y").median().over("d", "b")
    mad = (pl.col("y") - med).abs().median().over("d", "b")
    out = (
        df.select(pl.col("y").clip(med - k * mad, med + k * mad))
        .to_series()
        .fill_null(np.nan)
        .to_numpy()
    )
    return np.where(np.isfinite(y), out, np.nan)


def _vol_norm(panel: pl.DataFrame, c: Cols, y: np.ndarray, v: dict[str, Any]) -> np.ndarray:
    """Divide by the stock's trailing std of ``ret_s`` log returns of ``price`` over the last ``window_s`` (trading clock)."""
    px = panel[v.get("price", "mid")].to_numpy().astype(np.float64)
    ret_s, window_s = float(v.get("ret_s", 60)), float(v.get("window_s", 1800))
    g = _groups(panel, c)
    cl = trading_clock(panel[c.exch].to_numpy().astype(np.float64))
    ok = np.isfinite(px) & (px > 0)
    ser = Series(g[ok], cl[ok], np.log(px[ok]))
    with np.errstate(invalid="ignore"):
        r = ser.asof(g, cl, None) - ser.asof(g, cl - ret_s, None)
    fin = np.isfinite(r)
    r1 = Series(g[fin], cl[fin], r[fin])
    r2 = Series(g[fin], cl[fin], r[fin] ** 2)
    m1 = r1.window_mean(g, cl - window_s, cl)
    m2 = r2.window_mean(g, cl - window_s, cl)
    var = m2 - m1 * m1
    # no estimate where the window holds no real variation: for returns var ~ E[r^2] (the mean is small), so a var below 1e-6 E[r^2]
    # is prefix-sum cancellation on a flat price, not volatility
    sd = np.where(var > 1e-6 * m2 + 1e-30, np.sqrt(np.maximum(var, 0.0)), np.nan)
    with np.errstate(divide="ignore", invalid="ignore"):
        return np.where(sd > 0, y / sd, np.nan)


def compute(panel: pl.DataFrame, c: Cols, spec: dict[str, Any]) -> np.ndarray:
    """Run the label named by ``spec['name']`` with the rest of ``spec`` as its parameters.

    Optional post-steps for any label (the booster-implied label scale is nearly flat across sessions while raw returns differ
    2-4x, so PM's label is likely normalized): ``vol_norm`` = {price, ret_s, window_s} divides by the stock's trailing return
    std; then ``winsor_mad`` = k clips to median +- k MAD per (date, ``winsor_bucket_s``) cross-section.
    """
    spec = dict(spec)
    name = spec.pop("name", None)
    vol = spec.pop("vol_norm", None)
    wk = spec.pop("winsor_mad", None)
    wb = float(spec.pop("winsor_bucket_s", 3.0))
    if not is_sorted(panel, c):
        raise ValueError("label: panel must be sorted by (date, sid, exch)")
    if name not in LABELS:
        raise ValueError(f"label {name!r}: registered are {sorted(LABELS)}")
    hedge = spec.get("hedge")
    index = _index_series(panel, c, hedge, spec.get("clock", "trading")) if hedge else None
    y = LABELS[name](panel, c, index, **spec)
    if vol:
        y = _vol_norm(panel, c, y, dict(vol))
    if wk is not None:
        y = _winsor_mad(panel, c, y, float(wk), wb)
    return y
