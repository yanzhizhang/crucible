"""Synthetic self-test of zzds_daily.py: a tiny lake-shaped day (one SH and one SZ stock, fixed-point as the lake stores it),
every cut boundary checked against values written out by hand below, then the --compare path on a fake PM sampler.nc
and run_s_daily.py --source ticks on three fake days.

    python research/pm_daily/zzds_daily_check.py        (prints OK or stops at the first failure)

What each boundary is tested by (600000.SH):
  10:00 row  a snapshot AT 10:00:00 is in h / l (<= L) but not in c, the means or vr (< L); a one-sided quote (a1 = 0) at
             09:59:57 is out of the means but its trade step is in vr; a repeat at 09:30:03 (no volume) carries the VWAP;
             the 09:15 / 09:25 snapshots are out of the means (< 09:30), the 09:25 auction step is in vr.
  11:30 row  every cut is < 13:00:00: the 11:30:01 snapshot (a trade, new high) and the 12:00 lunch repeat are in h / l / c,
             the means and vr; the 13:00:00 snapshot is out.
  15:00 row  h / l from the 14:57:00 snapshot, not the 14:58:30 one (higher high); c from 14:59:57 (< 15:00:00, the
             closing call), not 15:00:00; the means take 14:59:57 but not the one-sided 14:58:30; vr takes the 14:58:30 step.
"""

from __future__ import annotations

import calendar
import math
import sys
import tempfile
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_s_daily as R  # noqa: E402
import zzds_daily as Z  # noqa: E402

DATE = 20261203
MIDNIGHT_UTC_NS = (calendar.timegm((2026, 12, 3, 0, 0, 0)) - 8 * 3600) * 10**9  # local 00:00 of DATE as UTC epoch ns
ABSENT = -(2**63)

# (time, trade qty, trade px, last, open, high, low, b1, a1, b1 qty, a1 qty); cumulative volume / amount summed from the trades
SH = [
    ("09:15:00", 0, 0, 0, 0, 0, 0, 9.99, 10.01, 100, 200),
    ("09:25:00", 1000, 10.00, 10.00, 10.00, 10.00, 10.00, 9.99, 10.01, 100, 200),
    ("09:30:00", 500, 10.05, 10.05, 10.00, 10.05, 10.00, 10.01, 10.03, 300, 500),
    ("09:30:03", 0, 0, 10.05, 10.00, 10.05, 10.00, 10.02, 10.04, 100, 100),
    ("09:59:57", 1000, 10.10, 10.10, 10.00, 10.10, 10.00, 10.10, 0, 800, 0),
    ("10:00:00", 500, 10.08, 10.08, 10.00, 10.12, 10.00, 10.07, 10.09, 200, 400),
    ("11:29:59", 800, 10.04, 10.04, 10.00, 10.12, 9.95, 10.03, 10.05, 1000, 3000),
    ("11:30:01", 200, 10.13, 10.13, 10.00, 10.13, 9.95, 10.12, 10.14, 600, 600),
    ("12:00:00", 0, 0, 10.13, 10.00, 10.13, 9.95, 10.12, 10.14, 600, 600),
    ("13:00:00", 1000, 10.20, 10.20, 10.00, 10.25, 9.95, 10.19, 10.21, 500, 500),
    ("14:57:00", 1000, 10.30, 10.30, 10.00, 10.40, 9.90, 10.29, 10.31, 100, 300),
    ("14:58:30", 500, 10.35, 10.35, 10.00, 10.42, 9.90, 10.34, 0, 800, 0),
    ("14:59:57", 0, 0, 10.35, 10.00, 10.42, 9.90, 10.33, 10.37, 700, 900),
    ("15:00:00", 1000, 10.45, 10.45, 10.00, 10.45, 9.90, 10.44, 10.46, 50, 50),
    ("15:00:03", 0, 0, 10.45, 10.00, 10.45, 9.90, 10.44, 10.46, 50, 50),
]
SZ = [
    ("09:25:00", 1000, 12.00, 12.00, 12.00, 12.00, 12.00, 11.99, 12.01, 1000, 1000),
    ("09:30:00", 2000, 12.02, 12.02, 12.00, 12.05, 11.98, 12.01, 12.03, 400, 600),
    ("14:57:00", 1000, 12.10, 12.10, 12.00, 12.20, 11.95, 12.09, 12.11, 200, 200),
    ("15:00:00", 3000, 12.15, 12.15, 12.00, 12.20, 11.95, 0, 0, 0, 0),
]


def vr(*vwap: float) -> float:
    return 240.0 * sum(math.log(b / a) ** 2 for a, b in zip(vwap[:-1], vwap[1:]))


def mean(*x: float) -> float:
    return sum(x) / len(x)


# the expected values, by hand from the tables above
WANT = {
    ("600000.SH", "10:00:00"): dict(o=10.00, h=10.12, l=10.00, c=10.10, ms=0.01, msr=mean(0.01 / 10.02, 0.01 / 10.03),
                                    mb=mean(400, 100), vr=vr(10.00, 10.05, 10.10)),
    ("600000.SH", "11:30:00"): dict(o=10.00, h=10.13, l=9.95, c=10.13, ms=0.01,
                                    msr=mean(*(0.01 / m for m in (10.02, 10.03, 10.08, 10.04, 10.13, 10.13))),
                                    mb=mean(400, 100, 300, 2000, 600, 600), vr=vr(10.00, 10.05, 10.10, 10.08, 10.04, 10.13)),
    ("600000.SH", "15:00:00"): dict(o=10.00, h=10.40, l=9.90, c=10.35, ms=mean(*[0.01] * 8, 0.02),
                                    msr=mean(*(0.01 / m for m in (10.02, 10.03, 10.08, 10.04, 10.13, 10.13, 10.20, 10.30)), 0.02 / 10.35),
                                    mb=mean(400, 100, 300, 2000, 600, 600, 500, 200, 800),
                                    vr=vr(10.00, 10.05, 10.10, 10.08, 10.04, 10.13, 10.20, 10.30, 10.35)),
    ("000001.SZ", "10:00:00"): dict(o=12.00, h=12.05, l=11.98, c=12.02, ms=0.01, msr=0.01 / 12.02, mb=500, vr=vr(12.00, 12.02)),
    ("000001.SZ", "11:30:00"): dict(o=12.00, h=12.05, l=11.98, c=12.02, ms=0.01, msr=0.01 / 12.02, mb=500, vr=vr(12.00, 12.02)),
    ("000001.SZ", "15:00:00"): dict(o=12.00, h=12.20, l=11.95, c=12.10, ms=0.01, msr=mean(0.01 / 12.02, 0.01 / 12.10), mb=mean(500, 200),
                                    vr=vr(12.00, 12.02, 12.10)),
}


def ns(hms: str) -> int:
    h, m, s = (int(x) for x in hms.split(":"))
    return MIDNIGHT_UTC_NS + (h * 3600 + m * 60 + s) * 10**9


def frame(rows: list, sid: int, stream: str, ps: float, qs: float, val: float) -> pl.DataFrame:
    """Lake fixed-point columns for one stock (bid / ask qty absent where the price is 0, as an empty level)."""
    out, vol, amt = [], 0, 0.0
    for t, q, px, last, op, hi, lo, b1, a1, b1q, a1q in rows:
        vol, amt = vol + q, amt + q * px
        fx = lambda x, s: int(round(x * s))  # noqa: E731
        out.append(dict(securityId=sid, stream=stream, timeNs=ns(t), localNs=ns(t) + 3_000_000, lastPx=fx(last, ps), openPx=fx(op, ps),
                        highPx=fx(hi, ps), lowPx=fx(lo, ps), totalVolume=fx(vol, qs), totalValue=fx(amt, val),
                        bid1_price=fx(b1, ps), ask1_price=fx(a1, ps), bid1_qty=fx(b1q, qs) if b1 else ABSENT,
                        ask1_qty=fx(a1q, qs) if a1 else ABSENT))
    return pl.DataFrame(out)


def write_lake(root: Path) -> None:
    sh = frame(SH, 600000, "sse_ua3202_stock", 1e3, 1e3, 1e5)
    # a fund row in the same file: not '*_stock', must be ignored
    sh = pl.concat([sh, frame(SH[:3], 510300, "sse_ua3202_fund", 1e3, 1e3, 1e5)])
    sz = frame(SZ, 1, "szse_300111_stock", 1e6, 1e2, 1e4)
    for df, mic, stream in ((sh, "XSHG", "sse_ua3202_stock"), (sz, "XSHE", "szse_300111_stock")):
        p = root / "tick" / mic / stream / f"day={DATE}" / "source=datayes" / "data.parquet"
        p.parent.mkdir(parents=True)
        df.write_parquet(p)


def write_ring(path: Path) -> None:
    """The same day as an MD ring file (lake_rings layout), plus one record of another trading day that must be skipped."""
    from lake_rings import MD_DTYPE, write_ring as wr

    recs = []
    for rows, iid, day in ((SH, b"600000.SH", b"20261203"), (SZ, b"000001.SZ", b"20261203"), (SH[:1], b"600000.SH", b"20261202")):
        vol, amt = 0, 0.0
        for t, q, px, last, op, hi, lo, b1, a1, b1q, a1q in rows:
            vol, amt = vol + q, amt + q * px
            r = np.zeros(1, dtype=MD_DTYPE)
            h, m, s = (int(x) for x in t.split(":"))
            r["exchange_time"] = h * 10_000_000 + m * 100_000 + s * 1000
            r["instrument_id"], r["trading_day"] = iid, day
            r["last_price"], r["open_price"], r["highest_price"], r["lowest_price"] = last, op, hi, lo
            r["volume"], r["amount"] = vol, amt
            r["bid_price"][0, 0], r["ask_price"][0, 0], r["bid_volume"][0, 0], r["ask_volume"][0, 0] = b1, a1, b1q, a1q
            recs.append((ns(t), r))
    recs.sort(key=lambda x: x[0])
    # raw 568-byte rows: numpy's structured concatenate would drop the padding (lake_rings.main)
    wr(path, np.concatenate([r.view(np.uint8).reshape(-1, 568) for _, r in recs]).reshape(-1).view(MD_DTYPE), 0)


def check(res: dict, tol: float = 1e-12) -> None:
    labs = {Z.label_str(lab) for _, lab in res}
    got = {(s, Z.label_str(lab)): r for (s, lab), r in res.items()}
    assert set(got) == set(WANT), f"rows {sorted(got)} != {sorted(WANT)} (labels {labs})"
    for key, want in WANT.items():
        for k, w in want.items():
            g = got[key][k]
            assert abs(g - w) <= tol * max(abs(w), 1.0), f"{key} {k}: got {g!r}, want {w!r}"


def write_pm(path: Path, res: dict, bump: float) -> None:
    """A PM-shaped sampler.nc (x[S, D=1, I, V], string labels) holding WANT, mb of 600000.SH 15:00 times `bump`."""
    import h5netcdf

    s = ["600000.SH", "000001.SZ", "600001.SH"]
    i = ["10:00:00", "15:00:00"]
    v = ["ms", "msr", "mb", "vr", "o", "h", "l", "c"]
    x = np.full((len(s), 1, len(i), len(v)), np.nan)
    for a, sym in enumerate(s):
        for b, lab in enumerate(i):
            for c, k in enumerate(v):
                if (sym, lab) in WANT:
                    x[a, 0, b, c] = WANT[(sym, lab)][k] * (bump if (sym, lab, k) == ("600000.SH", "15:00:00", "mb") else 1.0)
    with h5netcdf.File(path, "w") as f:
        f.dimensions = {"S": len(s), "D": 1, "I": len(i), "V": len(v)}
        f.create_variable("S", ("S",), data=np.array(s, dtype="S16"))
        f.create_variable("I", ("I",), data=np.array(i, dtype="S8"))
        f.create_variable("V", ("V",), data=np.array(v, dtype="S4"))
        f.create_variable("x", ("S", "D", "I", "V"), data=x)


def main() -> None:
    labels = [Z.parse_label(t) for t in ("10:00", "11:30", "1500")]
    assert labels == [Z.T0930 + 30 * 60 * 10**9, Z.T1130, Z.T1500], labels
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        write_lake(root / "lake")
        df = Z.load_lake(DATE, root / "lake", "datayes", None)
        assert sorted(df["sym"].unique().to_list()) == ["000001.SZ", "600000.SH"], df["sym"].unique().to_list()
        res = Z.build(df, labels)
        check(res)
        print("cuts: every row / field matches the hand values (1e-12)")
        only = Z.build(Z.load_lake(DATE, root / "lake", "datayes", [600000]), labels)
        assert {s for s, _ in only} == {"600000.SH"}, only.keys()
        ring = root / "rings" / "datayes_shares_buffer"
        ring.parent.mkdir()
        write_ring(ring)
        check(Z.build(Z.load_ring(DATE, ring, None), labels))
        print("--ring: the same values from an MD ring file")

        out = root / "zzds.csv"
        Z.write_csv(res, out)
        lines = out.read_text().splitlines()
        assert lines[0] == "symbol,row,o,h,l,c,ms,msr,mb,vr,approx", lines[0]
        assert lines[1].startswith("000001.SZ,10:00:00,") and lines[1].endswith(",vr"), lines[1]
        assert any(x.startswith("600000.SH,15:00:00,") and x.endswith(",mb;vr") for x in lines), lines
        assert any(x.startswith("600000.SH,11:30:00,") and x.endswith(",ms;msr;mb;vr") for x in lines), lines

        nc = root / "sampler.nc"
        write_pm(nc, res, 1.001)
        st = Z.compare(res, nc)
        assert set(st) == {(r, k) for r in ("10:00:00", "15:00:00") for k in Z.FIELDS}, sorted(st)
        for (r, k), x in st.items():
            assert x["n"] == 2, (r, k, x)
            want9 = 0.5 if (r, k) == ("15:00:00", "mb") else 1.0
            assert x["e9"] == want9, (r, k, x)
        assert abs(st[("15:00:00", "mb")]["ratio"] - (1 + 1 / 1.001) / 2) < 1e-12, st[("15:00:00", "mb")]
        print("compare: joined 2 stocks per row, the bumped mb cell is the only one off")

        tdir = root / "ticks"
        tdir.mkdir()
        for day, k in ((20261130, 1.0), (20261201, 2.0), (20261202, 4.0)):  # median of 1, 2, 4 = 2
            scaled = {key: {f: val * k for f, val in r.items()} for key, r in res.items()}
            Z.write_csv(scaled, tdir / f"zzds_{day}.csv")
        tab, days = R.build(None, 20261203, short=True, ticks=tdir)
        assert days == [20261130, 20261201, 20261202], days
        w = WANT[("600000.SH", "15:00:00")]
        assert np.allclose(tab["600000.SH"], [2 * w["mb"], 2 * w["vr"], 2 * w["msr"]], rtol=1e-12, atol=0), tab["600000.SH"]
        print("run_s_daily --source ticks: median of the 15:00 rows")
    print("OK")


if __name__ == "__main__":
    main()
