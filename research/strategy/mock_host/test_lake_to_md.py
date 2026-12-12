"""lake_to_md on SYNTHETIC lake files with tickaudit's schema: both exchanges' scales, the sentinels, the merge order.

With MOCK_HOST_BIN and RUN_S_SO set (build.sh sets them), the converted files are also run through the mock host.
Runs under pytest, or as ``python test_lake_to_md.py`` where pytest is not installed (the WSL venv).
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

import numpy as np
import polars as pl

try:
    import pytest
except ImportError:  # plain runner at the bottom; only what this file uses
    import contextlib
    import math
    import types

    class _Approx:
        def __init__(self, x: float) -> None:
            self.x = x

        def __eq__(self, y: object) -> bool:
            return isinstance(y, int | float) and math.isclose(y, self.x, rel_tol=1e-6)

    @contextlib.contextmanager
    def _raises(exc: type[BaseException]):  # noqa: ANN202
        try:
            yield
        except exc:
            return
        raise AssertionError(f"{exc.__name__} not raised")

    def _skipif(cond: bool, reason: str = ""):  # noqa: ANN202, ARG001
        return lambda f: types.SimpleNamespace(skip=cond, f=f) if cond else f

    pytest = types.SimpleNamespace(fixture=lambda f: f, raises=_raises, approx=_Approx,
                                   mark=types.SimpleNamespace(skipif=_skipif))  # fmt: skip

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lake_to_md as L

DATE = "20261204"
T0 = L.beijing_midnight_ns(DATE) + (9 * 3600 + 30 * 60) * 10**9  # 09:30:00 Beijing
A = L.ABSENT


def snap_rows(sse: bool) -> pl.DataFrame:
    """Three rows of one exchange: two stocks (one with absent / no-limit fields) and one non-stock row."""
    ps, pre, qm, val = (1e3, 1e3, 1000, 1e5) if sse else (1e6, 1e4, 100, 1e4)
    sid = [600000, 688001, 510300] if sse else [1, 300750, 159915]
    stream = ["sse_ua3202_stock", "sse_ua3202_stock", "sse_ua3202_fund"] if sse else \
        ["szse_300111_stock", "szse_300111_stock", "szse_300111_fund"]  # fmt: skip
    # SH rows at T0+100 ms / +300 ms (local), SZ rows at +200 ms / +50 ms; the second SZ row has no local clock
    tns = [T0, T0 + 10**8, T0] if sse else [T0 + 10**8, T0 + 50 * 10**6, T0]
    lns = [T0 + 10**8, T0 + 3 * 10**8, T0 + 10**8] if sse else [T0 + 2 * 10**8, 0, T0 + 10**8]
    d: dict[str, list] = {"securityId": sid, "stream": stream, "timeNs": tns, "localNs": lns}

    def px(x: float) -> int:
        return round(x * ps)

    d["lastPx"] = [px(10.5), px(20.0), px(4.0)]
    d["preClosePx"] = [round(10.0 * pre), round(19.5 * pre), round(4.0 * pre)]
    d["openPx"] = [px(10.1), A, px(4.0)]
    d["highPx"] = [px(10.6), px(20.1), px(4.0)]
    d["lowPx"] = [px(10.0), px(19.9), px(4.0)]
    d["totalVolume"] = [123400 * qm, 500 * qm, 1 * qm]
    d["totalValue"] = [round(1295700.5 * val), round(10000.0 * val), 0]
    d["highLimitPx"] = [px(11.0), L.SZ_NO_LIMIT if not sse else px(23.4), px(4.4)]
    d["lowLimitPx"] = [px(9.0), L.SZ_NO_LIMIT if not sse else px(15.6), px(3.6)]
    for i in range(1, 11):
        d[f"bid{i}_price"] = [px(10.49 - 0.01 * (i - 1)), A if i == 10 else px(19.99), px(3.99)]
        d[f"ask{i}_price"] = [px(10.50 + 0.01 * (i - 1)), px(20.01), px(4.01)]
        d[f"bid{i}_qty"] = [1000 * i * qm, A if i == 10 else 200 * qm, qm]
        d[f"ask{i}_qty"] = [300 * i * qm, 250 * qm, qm]
        d[f"bid{i}_orders"] = [i, i, 1]
        d[f"ask{i}_orders"] = [i, i, 1]
    d["status" if sse else "phase"] = ["T", "T", "T"]
    return pl.DataFrame(d, schema_overrides={"securityId": pl.UInt32})


@pytest.fixture
def lake(tmp_path: Path) -> Path:
    """SH in the per-table layout, SZ in the per-stream layout (both resolved by snap_path)."""
    return make_lake(tmp_path)


def make_lake(tmp_path: Path) -> Path:
    """Write the synthetic lake under tmp_path."""
    sh = tmp_path / "lake" / "tick" / "sse_snap" / f"day={DATE}" / "source=synth" / "data.parquet"
    sz = (
        tmp_path
        / "lake"
        / "tick"
        / "XSHE"
        / "szse_300111_stock"
        / f"day={DATE}"
        / "source=synth"
        / "data.parquet"
    )
    for p, df in ((sh, snap_rows(True)), (sz, snap_rows(False))):
        p.parent.mkdir(parents=True)
        df.write_parquet(p)
    return tmp_path / "lake"


def read_bin(path: Path, magic: bytes, dtype: np.dtype) -> np.ndarray:
    """Check the md.hpp header and return the records."""
    raw = path.read_bytes()
    assert raw[:16] == L.header(magic, dtype)
    return np.frombuffer(raw[16:], dtype)


def test_md_scales_sentinels_and_merge(lake: Path, tmp_path: Path) -> None:
    """Prices / quantities scaled per exchange, absent -> 0, no-limit -> 0, merged by local time, stocks only."""
    out = tmp_path / "md.bin"
    assert L.convert_md(lake, DATE, "synth", None, out) == 4
    r = read_bin(out, L.MD_MAGIC, L.MD_DTYPE)
    assert [s.decode() for s in r["symbol"]] == ["300750.SZ", "600000.SH", "000001.SZ", "688001.SH"]
    sz2, sh1, sz1, sh2 = r
    # localNs 0 -> the exchange time
    assert sz2["local_ns"] == sz2["exch_ns"] == T0 + 50 * 10**6
    assert sh1["local_ns"] == T0 + 10**8
    assert sh1["exch_ns"] == T0
    # SSE: prices x1e3, qty x1e3, value x1e5
    assert sh1["last"] == 10.5
    assert sh1["pre_close"] == 10.0
    assert sh1["up_limit"] == 11.0
    assert sh1["down_limit"] == 9.0
    assert sh1["bid_px"][0] == 10.49
    assert sh1["ask_px"][9] == 10.59
    assert sh1["bid_qty"][0] == 1000
    assert sh1["ask_qty"][2] == 900
    assert sh1["volume"] == 123400
    assert sh1["amount"] == 1295700.5
    # absent fields -> 0
    assert sh2["open"] == 0.0
    assert sh2["bid_px"][9] == 0.0
    assert sh2["bid_qty"][9] == 0
    assert sh2["up_limit"] == 23.4
    # SZSE: preClose x1e4, other prices x1e6, qty x1e2, value x1e4, no-limit sentinel -> no band
    assert sz1["last"] == 10.5
    assert sz1["pre_close"] == 10.0
    assert sz1["up_limit"] == 11.0
    assert sz1["bid_qty"][0] == 1000
    assert sz1["volume"] == 123400
    assert sz1["amount"] == 1295700.5
    assert sz2["pre_close"] == 19.5
    assert sz2["up_limit"] == 0.0
    assert sz2["down_limit"] == 0.0


def test_md_symbol_filter(lake: Path, tmp_path: Path) -> None:
    """--symbols keeps only the listed stocks, read from a holding csv."""
    h = tmp_path / "holding.csv"
    h.write_text(
        "symbol,yesterday_qty,today_qty,sellable_qty\n600000.SH,100,0,100\n000001.SZ,100,0,100\nCASH,,,\n"
    )
    out = tmp_path / "md.bin"
    assert L.convert_md(lake, DATE, "synth", L.read_symbols(str(h)), out) == 2
    with pytest.raises(SystemExit):
        L.convert_md(lake, DATE, "nosuchsource", None, out)


def test_signals(tmp_path: Path) -> None:
    """Column names from the CLI, date filter, symbol forms, latency, null values dropped, ordered by delivery."""
    src = tmp_path / "alpha.parquet"
    pl.DataFrame({
        "date": [20261204, 20261204, 20261204, 20261203, 20261204],
        "sid": ["600000", "000001.SZ", "SH688001", "600000", "300750.XSHE"],
        "lt": [T0 + 3 * 10**8, T0 + 10**8, T0 + 2 * 10**8, T0, T0 + 4 * 10**8],
        "et": [T0 + 2 * 10**8, T0, T0 + 10**8, T0, T0 + 3 * 10**8],
        "pred": [0.001, -0.002, 0.003, 9.0, None],
    }).write_parquet(src)  # fmt: skip
    out = tmp_path / "sig.bin"
    n, dropped = L.convert_signals(
        src, DATE, out, "sid", "lt", "et", "pred", "date", "ns", 500, "alpha.1", 1.0
    )
    assert (n, dropped) == (3, 1)
    r = read_bin(out, L.SIG_MAGIC, L.SIG_DTYPE)
    assert [s.decode() for s in r["symbol"]] == ["000001.SZ", "688001.SH", "600000.SH"]
    assert list(r["recv_ns"] - r["md_recv_ts_ns"]) == [500_000] * 3
    assert r["md_ts_ns"][0] == T0
    assert r["prediction"][0] == -0.002
    assert r["name"][0] == b"alpha.1"
    # Beijing seconds of day
    sod = tmp_path / "sod.parquet"
    pl.DataFrame({"sid": [600000], "t": [34200.25], "v": [0.5]}).write_parquet(sod)
    L.convert_signals(sod, DATE, out, "sid", "t", None, "v", None, "sod", 0, "x", 1e-4)
    r = read_bin(out, L.SIG_MAGIC, L.SIG_DTYPE)
    assert r["md_recv_ts_ns"][0] == T0 + 250_000_000 == r["md_ts_ns"][0]
    assert r["prediction"][0] == pytest.approx(0.5e-4)


@pytest.mark.skipif(
    not (os.environ.get("MOCK_HOST_BIN") and os.environ.get("RUN_S_SO")),
    reason="no mock_host build",
)
def test_mock_host_reads_the_converted_files(lake: Path, tmp_path: Path) -> None:
    """The C++ host accepts both files (header, record size, time order) and sees every record."""
    md, sig = tmp_path / "md.bin", tmp_path / "sig.bin"
    L.convert_md(lake, DATE, "synth", None, md)
    src = tmp_path / "alpha.parquet"
    pl.DataFrame(
        {"sid": [600000, 1], "lt": [T0 + 10**8, T0 + 2 * 10**8], "v": [0.001, -0.001]}
    ).write_parquet(src)
    L.convert_signals(src, DATE, sig, "sid", "lt", None, "v", None, "ns", 0, "a", 1.0)
    h = tmp_path / "holding.csv"
    h.write_text("symbol,yesterday_qty,today_qty,sellable_qty,avg_cost\n600000.SH,1000,0,1000,10\n")
    out = tmp_path / "run"
    p = subprocess.run([os.environ["MOCK_HOST_BIN"], "--plugin", os.environ["RUN_S_SO"], "--holding", str(h),
                        "--capital", "100000", "--md", str(md), "--signals", str(sig), "--out", str(out)],
                       capture_output=True, text=True, check=False)  # fmt: skip
    assert p.returncode == 0, p.stderr
    summary = dict(
        line.split(" ", 1) for line in (out / "summary.txt").read_text().splitlines()[:2]
    )
    assert summary == {"md": "4", "signals": "2"}


if __name__ == "__main__":
    import tempfile

    for name, fn in list(globals().items()):
        if not name.startswith("test_"):
            continue
        if not callable(fn):  # skipped
            print(f"SKIP {name}")
            continue
        with tempfile.TemporaryDirectory() as d:
            tmp = Path(d)
            args = {"tmp_path": tmp}
            if "lake" in fn.__code__.co_varnames[: fn.__code__.co_argcount]:
                args["lake"] = make_lake(tmp)
            fn(**{k: args[k] for k in fn.__code__.co_varnames[: fn.__code__.co_argcount]})
        print(f"PASS {name}")
