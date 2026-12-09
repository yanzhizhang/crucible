r"""PM's daily ZZDS sampler values per stock (o h l c ms msr mb vr, PM's hstats/HS300/ZZDS/<D>/sampler.nc) from the snapshots.

PM's daily sampler.nc has a 15:00:00 row and on most days one earlier row whose label rotates (10:00 .. 14:30). The strategy
(run_s_daily.py) uses mb, vr, msr of the 15:00 row through a 22-day median. This script rebuilds every row from the day's
L2 snapshots, so that table no longer needs PM's daily file. Definitions as established on 97 against PM's sampler.nc
(2026-12-09); per stock, per row with label L; "time" is the snapshot's EXCHANGE time, "last" is in receive order:

    o    the snapshot's open-price field (any snapshot of the day: the last one with open > 0)          exact (100 %)
    h, l the highest / lowest-price field of the LAST snapshot with time <= cut; cut = L on an early     exact (100 % / 99.8 %)
         row, 14:57:00 on the 15:00 row
    c    the last-price field of the last snapshot with time STRICTLY < L (15:00 row: < 15:00:00, the    exact
         closing call included)
    ms   mean of (a1 - b1) / 2 over the snapshots with 09:30:00 <= time < L, a1 > 0 AND b1 > 0; lunch    exact to 1e-9 (5 of 6 rows)
         snapshots included, unweighted, no de-duplication
    msr  mean of (a1 - b1) / 2 / mid, mid = (a1 + b1) / 2, same snapshots                                exact to 1e-9 (5 of 6 rows)
    mb   mean of (a1 qty + b1 qty) / 2, same snapshots                                                   exact on early rows; APPROX
         on the 15:00 row (PM's slightly smaller: the 14:57-15:00 closing call is treated some other way, rule unknown)
    vr   240 x sum over consecutive snapshots of ln(VWAP_t / VWAP_t-1)^2, VWAP_t = (amount_t - amount_t-1) /  APPROX (ratio
         (volume_t - volume_t-1) of the cumulative fields; a step without volume carries the previous VWAP;  1.000 +- 0.1-0.5 %)
         steps of snapshots with 09:25:00 <= time < L (the opening auction's step, against the snapshot
         before it or 0, included)

The 11:30 row: every "< L" / "<= L" cut is "< 13:00:00" (before the afternoon session; the lunch snapshots are in). For
h / l / c this is established; for the ms / msr / mb set it is the current best guess (not confirmed), so those are APPROX
on that row, with vr. The `approx` column lists, per row, the fields that are not exact by this evidence.
Choices of this script where the definition is silent: a step whose volume falls or whose amount does not rise carries
the previous VWAP; vr is NaN with no VWAP before the cut, 0 with one; o / h / l / c / means are NaN with no snapshot.

Input: tickaudit's lake (research/engine/lake.py), the snapshot partitions tick/XSHG/sse_ua3202_stock and
tick/XSHE/szse_300111_stock (day=D/source=<--snap-source>; older layout tick/sse_snap|szse_snap), rows with stream
'*_stock'. Fixed-point int64 -> yuan / shares as lake.py: SH price / qty x1e3, amount (totalValue) x1e5; SZ price x1e6,
qty x1e2, amount x1e4; INT64_MIN (absent) = 0 for prices / sizes, NULL for the cumulative volume / amount. time = timeNs
(UTC epoch ns, exchange) + 8 h; receive order = localNs (timeNs when 0), then timeNs, then the file's row order.
--ring <datayes_shares_buffer> reads PM's own MD ring file instead (records of trading day D, slot order = receive order,
exchange_time hhmmssmmm, volume / amount / prices as the ring's doubles).

Output csv: symbol (the S label, 600000.SH), row (HH:MM:SS), o, h, l, c, ms, msr, mb, vr, approx (';'-separated).

    python research/pm_daily/zzds_daily.py --date 20261204 --lake /work/tickaudit_lake --rows 15:00,10:30 --out /work/run_s/zzds/zzds_20261204.csv
    python research/pm_daily/zzds_daily.py --date 20261204 --lake /work/tickaudit_lake \
        --compare /work/crucible_data/prodfiles_224/hstats/HS300/ZZDS/20261204/sampler.nc --out /work/run_s/zzds/zzds_20261204.csv

--compare: the rows of PM's file (its I labels, unless --rows is given), joined on (symbol, row); per row and field: rows
joined, share bit-equal, share within 1e-9 / 1e-6 relative, median of ours / PM's. --show K prints the K worst stocks.
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
import lake as L  # noqa: E402

FIELDS = ("o", "h", "l", "c", "ms", "msr", "mb", "vr")
MB_ANY = __import__("os").environ.get("ZZDS_MB") == "any"  # probe, see the mb line in day_rows
NS = 1_000_000_000
DAY_NS = 86400 * NS


def hms_ns(h: int, m: int, s: int = 0) -> int:
    return (h * 3600 + m * 60 + s) * NS


T0925, T0930, T1130, T1300, T1457, T1500 = hms_ns(9, 25), hms_ns(9, 30), hms_ns(11, 30), hms_ns(13, 0), hms_ns(14, 57), hms_ns(15, 0)


def parse_label(x: str) -> int:
    """'15:00' / '15:00:00' / '1500' / '150000' -> ns of day."""
    d = "".join(ch for ch in str(x) if ch.isdigit())
    if len(d) in (3, 4):
        d = d.zfill(4) + "00"
    if len(d) == 5:
        d = d.zfill(6)
    if len(d) != 6:
        raise SystemExit(f"row label {x!r}: need HH:MM[:SS]")
    return hms_ns(int(d[:2]), int(d[2:4]), int(d[4:]))


def label_str(ns: int) -> str:
    s = ns // NS
    return f"{s // 3600:02d}:{s // 60 % 60:02d}:{s % 60:02d}"


def cuts(lab: int) -> tuple[int, int, bool]:
    """(strict cut: time < it for c / the means / vr, h-l cut, h-l cut inclusive) of a row label."""
    if lab == T1500:
        return T1500, T1457, True
    if lab == T1130:
        return T1300, T1300, False
    return lab, lab, True


def approx(lab: int) -> str:
    if lab == T1500:
        return "mb;vr"
    if lab == T1130:
        return "ms;msr;mb;vr"
    return "vr"


def seqsum(x: np.ndarray) -> float:
    """Left-to-right sum (np.cumsum is sequential, np.sum is pairwise)."""
    return float(np.cumsum(x)[-1]) if len(x) else 0.0


def last_of(v: np.ndarray, m: np.ndarray) -> float:
    i = np.flatnonzero(m)
    return float(v[i[-1]]) if len(i) else float("nan")


def stock_rows(s: dict[str, np.ndarray], labels: list[int]) -> list[dict[str, float]]:
    """One stock's snapshots in receive order (tod = exchange ns of day; last open high low vol amt b1 a1 b1q a1q) ->
    one dict of FIELDS per label."""
    tod = s["tod"]
    o = last_of(s["open"], s["open"] > 0)
    out = []
    for lab in labels:
        strict, hl, incl = cuts(lab)
        before = tod < strict
        mh = tod <= hl if incl else tod < hl
        r = {"o": o, "h": last_of(s["high"], mh), "l": last_of(s["low"], mh), "c": last_of(s["last"], before)}
        q = before & (tod >= T0930) & (s["a1"] > 0) & (s["b1"] > 0)
        a1, b1, n = s["a1"][q], s["b1"][q], int(q.sum())
        half = (a1 - b1) / 2
        nan = float("nan")
        r["ms"] = seqsum(half) / n if n else nan
        r["msr"] = seqsum(half / ((a1 + b1) / 2)) / n if n else nan
        r["mb"] = seqsum((s["a1q"][q] + s["b1q"][q]) / 2) / n if n else nan
        # probe ZZDS_MB=any: mb over the snapshots with either side quoted (a locked stock's huge one-sided queue counts;
        # 603893 1208 15:00: ours 2,059 vs PM 143,265 with the both-sides set)
        if MB_ANY:
            qa = before & (tod >= T0930) & ((s["a1"] > 0) | (s["b1"] > 0))
            na = int(qa.sum())
            a1q = np.where(s["a1"][qa] > 0, s["a1q"][qa], 0.0)
            b1q = np.where(s["b1"][qa] > 0, s["b1q"][qa], 0.0)
            r["mb"] = seqsum((a1q + b1q) / 2) / na if na else nan
        # vr: every snapshot before the cut with both cumulative fields, steps from the previous one (0 before the first)
        k = before & np.isfinite(s["vol"]) & np.isfinite(s["amt"])
        vol, amt, t = s["vol"][k], s["amt"][k], tod[k]
        dv, da = np.diff(vol, prepend=0.0), np.diff(amt, prepend=0.0)
        ok = (t >= T0925) & (dv > 0) & (da > 0)
        vw = da[ok] / dv[ok]  # the steps that carry the previous VWAP add ln(1)^2 = 0: only the defined ones matter
        r["vr"] = 240.0 * seqsum(np.log(vw[1:] / vw[:-1]) ** 2) if len(vw) else nan
        out.append(r)
    return out


COLS = ("last", "open", "high", "low", "vol", "amt", "b1", "a1", "b1q", "a1q")


def load_lake(date: int, lake: Path, src: str, sids: list[int] | None) -> pl.DataFrame:
    """sym, tod, last .. a1q of every stock snapshot of the day, sorted (sym, receive order)."""
    import duckdb

    con = duckdb.connect()
    parts = []
    if sids is not None:
        con.register("want", pl.DataFrame({"sid": sids}))
    for table, mk in (("sse_snap", "SH"), ("szse_snap", "SZ")):
        p = L.snap(table, date, src, lake)
        if not p.exists():
            print(f"WARNING {date}: no {mk} snapshots {p}", file=sys.stderr)
            continue
        ps, qs, val = (1e3, 1e3, 1e5) if mk == "SH" else (1e6, 1e2, 1e4)
        have = set(con.sql(f"DESCRIBE SELECT * FROM read_parquet('{p}')").pl()["column_name"].to_list())

        def cum(c: str, sc: float) -> str:
            if c not in have:
                print(f"WARNING {date}: {p} has no {c}: vr is NaN for {mk}", file=sys.stderr)
                return "NULL::DOUBLE"
            return f"(CASE WHEN {c} = {L.ABSENT} THEN NULL ELSE {c} / {sc!r} END)::DOUBLE"

        join = "JOIN want w ON w.sid = x.securityId::INT" if sids is not None else ""
        parts.append(
            f"SELECT securityId::INT AS sid, '{mk}' AS mk, ((timeNs + {8 * 3600 * NS}) % {DAY_NS})::BIGINT AS tod, "
            f"(CASE WHEN localNs > 0 THEN localNs ELSE timeNs END)::BIGINT AS rk, timeNs::BIGINT AS tns, file_row_number AS fr, "
            f"{L.f('lastPx', ps)} AS last, {L.f('openPx', ps)} AS open, {L.f('highPx', ps)} AS high, {L.f('lowPx', ps)} AS low, "
            f"{cum('totalVolume', qs)} AS vol, {cum('totalValue', val)} AS amt, {L.f('bid1_price', ps)} AS b1, "
            f"{L.f('ask1_price', ps)} AS a1, {L.f('bid1_qty', qs)} AS b1q, {L.f('ask1_qty', qs)} AS a1q "
            f"FROM read_parquet('{p}', file_row_number = true) x {join} WHERE stream LIKE '%_stock'")
    if not parts:
        raise SystemExit(f"{date}: no snapshot partition in {lake} (source {src})")
    df = con.sql(f"SELECT * FROM ({' UNION ALL '.join(parts)}) ORDER BY mk, sid, rk, tns, fr").pl()
    con.close()
    sym = pl.format("{}.{}", pl.col("sid").cast(pl.Utf8).str.zfill(6), pl.col("mk"))
    return df.select(sym.alias("sym"), "tod", *COLS)


def load_ring(date: int, path: Path, sids: list[int] | None, chunk: int = 2_000_000) -> pl.DataFrame:
    """The same frame from PM's MD ring file (lake_rings.MD_DTYPE records; header: mask @8, each @16, tail @64)."""
    from lake_rings import MD_DTYPE
    from wind_ids import stock_sid

    raw = np.memmap(path, dtype=np.uint8, mode="r")
    _total, mask, each = struct.unpack_from("<3Q", raw[:24].tobytes())
    n = struct.unpack_from("<Q", raw[64:72].tobytes())[0]
    cap = mask + 1
    if each != MD_DTYPE.itemsize:
        raise SystemExit(f"{path}: slot size {each}, not an MD ring ({MD_DTYPE.itemsize})")
    slots = raw[128:128 + cap * each].view(MD_DTYPE)
    order = np.arange(n, dtype=np.int64) if n <= cap else np.arange(n - cap, n, dtype=np.int64) & mask
    if n > cap:
        print(f"WARNING {path}: {n} records in {cap} slots, the oldest {n - cap} are overwritten", file=sys.stderr)
    day, want = str(date).encode(), None if sids is None else np.asarray(sids, dtype=np.int64)
    got = []
    for i in range(0, len(order), chunk):
        r = slots[order[i:i + chunk]]
        r = r[r["trading_day"] == day]
        sid = stock_sid(r["instrument_id"], require=False)
        keep = sid >= 0 if want is None else np.isin(sid, want)
        r, sid = r[keep], sid[keep]
        et = r["exchange_time"].astype(np.int64)
        tod = ((et // 10_000_000) * 3600 + (et // 100_000 % 100) * 60 + (et // 1000 % 100)) * NS + (et % 1000) * 1_000_000
        mk = np.char.partition(np.asarray(r["instrument_id"]).astype(str), ".")[:, 2]
        got.append(pl.DataFrame({
            "sym": [f"{c:06d}.{m}" for c, m in zip(sid.tolist(), mk.tolist())], "tod": tod, "rk": np.arange(len(r)) + i,
            "last": r["last_price"], "open": r["open_price"], "high": r["highest_price"], "low": r["lowest_price"],
            "vol": r["volume"], "amt": r["amount"], "b1": r["bid_price"][:, 0], "a1": r["ask_price"][:, 0],
            "b1q": r["bid_volume"][:, 0], "a1q": r["ask_volume"][:, 0]}))
    del slots, raw  # release the mapping (Windows keeps the file locked while it is open)
    if not got or sum(g.height for g in got) == 0:
        raise SystemExit(f"{path}: no stock record of trading day {date}")
    return pl.concat(got).sort("sym", "rk", maintain_order=True).drop("rk")


def build(df: pl.DataFrame, labels: list[int]) -> dict[tuple[str, int], dict[str, float]]:
    """(symbol, label ns) -> FIELDS, from a frame sorted by (sym, receive order)."""
    sym = df["sym"].to_numpy()
    arr = {c: df[c].cast(pl.Float64).fill_null(float("nan")).to_numpy() for c in COLS}
    arr["tod"] = df["tod"].cast(pl.Int64).to_numpy()
    cut = np.flatnonzero(sym[1:] != sym[:-1]) + 1
    bounds = np.concatenate([[0], cut, [len(sym)]])
    out = {}
    for a, b in zip(bounds[:-1], bounds[1:]):
        s = {k: v[a:b] for k, v in arr.items()}
        for lab, r in zip(labels, stock_rows(s, labels)):
            out[(str(sym[a]), lab)] = r
    return out


def write_csv(res: dict[tuple[str, int], dict[str, float]], path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="ascii", newline="\n") as fh:
        fh.write("symbol,row," + ",".join(FIELDS) + ",approx\n")
        for (sym, lab), r in sorted(res.items()):
            fh.write(f"{sym},{label_str(lab)}," + ",".join(repr(float(r[k])) for k in FIELDS) + f",{approx(lab)}\n")


def norm_label(t: str) -> str:
    """PM's daily sampler labels a stock by its bare code without padding or market ('1', '600000'); ours is 600000.SH.
    A code starting with 6 or 9 is Shanghai, the rest Shenzhen (the HS300 has no Beijing stock). Already-suffixed labels pass."""
    if "." in t:
        return t
    c = t.strip().zfill(6)
    return c + (".SH" if c[0] in "69" else ".SZ")


def pm_file(path: Path) -> tuple[list[str], list[int], list[str], np.ndarray]:
    """(S labels, I labels as ns of day, V names, x[S, I, V]) of a PM sampler file (x[S, 0, I, V], run_s_daily.cube)."""
    import h5netcdf

    with h5netcdf.File(path, "r") as f:
        def lab(k: str) -> list[str]:
            return [x.decode() if isinstance(x, bytes) else str(x) for x in np.asarray(f.variables[k][...]).ravel().tolist()]

        s, i, v = [norm_label(t) for t in lab("S")], lab("I"), lab("V")
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :]
    return s, [parse_label(t) for t in i], v, x


def same(a: float, b: float) -> bool:
    return (a == b) or (a != a and b != b)


def close(a: float, b: float, tol: float) -> bool:
    return same(a, b) or abs(a - b) <= tol * max(abs(a), abs(b))


def compare(res: dict[tuple[str, int], dict[str, float]], path: Path, show: int = 0) -> dict[tuple[str, str], dict]:
    """Per (row, field): n joined, bit-equal / 1e-9 / 1e-6 shares, median ratio ours / PM; printed and returned."""
    s, i, v, x = pm_file(path)
    ours = sorted({lab for _, lab in res})
    print(f"PM {path}: {len(s)} stocks, rows {[label_str(t) for t in i]}, fields {v}")
    stats = {}
    for j, lab in enumerate(i):
        if lab not in ours:
            print(f"row {label_str(lab)}: not computed (give it in --rows)")
            continue
        mine = {sym for sym, t in res if t == lab}
        both = [sym for sym in s if sym in mine]
        si = {sym: k for k, sym in enumerate(s)}
        print(f"row {label_str(lab)}: {len(both)} stocks joined, {len(set(s) - mine)} only in PM, {len(mine - set(s))} only ours "
              f"(approx here: {approx(lab)})")
        print(f"  {'field':5} {'joined':>7} {'bit-eq':>7} {'1e-9':>7} {'1e-6':>7} {'med ours/PM':>14}")
        for k in FIELDS:
            if k not in v:
                print(f"  {k:5} not in PM's file")
                continue
            a = np.array([res[(sym, lab)][k] for sym in both], dtype=np.float64)
            b = np.array([x[si[sym], j, v.index(k)] for sym in both], dtype=np.float64)
            n = len(both)
            eq = sum(same(p, q) for p, q in zip(a, b))
            t9 = sum(close(p, q, 1e-9) for p, q in zip(a, b))
            t6 = sum(close(p, q, 1e-6) for p, q in zip(a, b))
            ok = np.isfinite(a) & np.isfinite(b) & (b != 0)
            med = float(np.median(a[ok] / b[ok])) if ok.any() else float("nan")
            sh = (lambda c: c / n if n else float("nan"))  # noqa: E731
            st = {"n": n, "bit": sh(eq), "e9": sh(t9), "e6": sh(t6), "ratio": med}
            stats[(label_str(lab), k)] = st
            print(f"  {k:5} {n:7d} {st['bit']:7.4f} {st['e9']:7.4f} {st['e6']:7.4f} {med:14.9f}")
            if show and n:
                with np.errstate(all="ignore"):
                    rel = np.where(np.isfinite(a) & np.isfinite(b), np.abs(a - b) / np.maximum(np.abs(a), np.abs(b)), np.inf)
                rel[[same(p, q) for p, q in zip(a, b)]] = 0.0
                for w in np.argsort(-rel, kind="stable")[:show]:
                    if rel[w] > 0:
                        print(f"      {both[w]} ours {float(a[w])!r} PM {float(b[w])!r} rel {rel[w]:.3g}")
    return stats


def read_sids(spec: str) -> list[int]:
    """A file (one sid or S label per line) or a comma list; '600000.SH' -> 600000."""
    p = Path(spec)
    items = p.read_text().split() if p.exists() else spec.split(",")
    return sorted({int(t.strip().split(".")[0]) for t in items if t.strip()})


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--snap-source", default="datayes")
    ap.add_argument("--ring", type=Path, help="read PM's MD ring file (datayes_shares_buffer) instead of the lake")
    ap.add_argument("--rows", help="row labels, e.g. 15:00,10:30 (default: 15:00, or PM's rows with --compare)")
    ap.add_argument("--sids", help="file (one sid or S label per line) or comma list; default every stock")
    ap.add_argument("--out", type=Path)
    ap.add_argument("--compare", type=Path, help="PM's daily sampler.nc of the same day")
    ap.add_argument("--show", type=int, default=0, help="with --compare: the K worst stocks per field")
    a = ap.parse_args()
    if a.out is None and a.compare is None:
        raise SystemExit("give --out and / or --compare")
    if a.rows:
        labels = sorted({parse_label(t) for t in a.rows.split(",") if t.strip()})
    elif a.compare:
        labels = sorted(set(pm_file(a.compare)[1]))
    else:
        labels = [T1500]
    sids = read_sids(a.sids) if a.sids else None
    df = load_ring(a.date, a.ring, sids) if a.ring else load_lake(a.date, a.lake, a.snap_source, sids)
    print(f"{a.date}: {df.height} snapshots, {df['sym'].n_unique()} stocks, rows {[label_str(t) for t in labels]}")
    res = build(df, labels)
    if a.out:
        write_csv(res, a.out)
        print(f"wrote {a.out}: {len(res)} lines")
    if a.compare:
        compare(res, a.compare, a.show)


if __name__ == "__main__":
    main()
