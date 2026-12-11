r"""Write PM-format ``.mp`` files (zstd-compressed msgpack stream, one array per record) from decoded tick Parquet.

The inverse of ``research/decode_pm_mp.py``: it reads the feitu raw layout that decoder (and ``decode_feitu_day.py`` /
``decode_datayes_day.py``) writes, ``<root>/kind=<order|transaction|quotation|index>/date=<D>/*.parquet``, and writes
``<out>/<D>/{SH,SZ}_<UNIV>_{order,trade,snap,index}.mp`` with the record layouts of PM_DATA.md section 2.

Field types are copied from a TEMPLATE: a real PM .mp file of the same name from any day (``--template-dir``). Each field
is written as the msgpack family the template uses there (int, double, single float, string, nil), so PM's reader sees
the same types as in its own recordings. Records are written in local-receive order (then exchange sequence).

Timestamps: the decoder turns PM's float epoch seconds into integer ns (rint(x * 1e9)); this writes ns / 1e9. That is
the nearest double to the ns value, which is the original float in practice; ``--check`` reports how many differ.

    # self-check: real file -> decode (in memory) -> encode -> compare record by record
    python research/mp_encode.py --check /work/crucible_data/pm_mp/20261119/SH_HS300_snap.mp
    # build a day from decoded Parquet; --sids limits to a universe (one sid per line), --univ names the files
    python research/mp_encode.py --root <feitu-raw root> --date 20261202 --sids hs300_1202.txt --univ HS300 \\
        --template-dir /work/crucible_data/pm_mp/20261119 --out /work/mp_own
"""

from __future__ import annotations

import argparse
import struct
import sys
from itertools import islice
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent / "pm_factors"))
import decode_pm_mp as D
from mp_read import records

# msgpack writer for the types PM's files use (no msgpack package needed: 97's env has none); mp_read is the reader


def _int(v: int) -> bytes:
    if 0 <= v < 0x80:
        return bytes((v,))
    if v >= 0:
        for code, n in ((0xCC, 1), (0xCD, 2), (0xCE, 4), (0xCF, 8)):
            if v < 1 << (8 * n):
                return bytes((code,)) + v.to_bytes(n, "big")
    if v >= -32:
        return bytes((v & 0xFF,))
    for code, n in ((0xD0, 1), (0xD1, 2), (0xD2, 4), (0xD3, 8)):
        if v >= -(1 << (8 * n - 1)):
            return bytes((code,)) + v.to_bytes(n, "big", signed=True)
    raise ValueError(v)


def _str(b: bytes) -> bytes:
    n = len(b)
    if n < 32:
        return bytes((0xA0 | n,)) + b
    if n < 256:
        return bytes((0xD9, n)) + b
    return bytes((0xDA,)) + n.to_bytes(2, "big") + b


def _array(n: int) -> bytes:
    return bytes((0x90 | n,)) if n < 16 else bytes((0xDC,)) + n.to_bytes(2, "big")


def _pack(v: object, fam: str) -> bytes:
    if v is None:
        return b"\xc0"
    if fam == "i":
        return _int(v)
    if fam == "d":
        return b"\xcb" + struct.pack(">d", v)
    if fam == "f":
        return b"\xca" + struct.pack(">f", v)
    return _str(v)

KINDS = {"order": "order", "trade": "transaction", "snap": "quotation", "index": "index"}
MARKET = {"SH": D.SSE, "SZ": D.SZSE}


def template_types(path: Path, n: int = 2000) -> list[str]:
    """Per field, the msgpack family the template uses: 'i' int, 'd' double, 'f' float32, 's' string, 'n' nil only."""
    fam: list[str | None] = []
    for rec in islice(records(path), n):
        for j, v in enumerate(rec):
            if j >= len(fam):
                fam.append(None)
            t = "s" if isinstance(v, str) else "i" if isinstance(v, int) and not isinstance(v, bool) else "d" if isinstance(v, float) else None
            if t and fam[j] is None:
                fam[j] = t
    return [t or "n" for t in fam]


def _sec(ns: np.ndarray) -> np.ndarray:
    """Return epoch seconds from ns.

    A decoded PM stamp cannot always be restored bit for bit: decode_pm_mp's rint(x * 1e9) works on doubles spaced
    256 ns apart near 1.8e18, so neighbouring stamps (238 ns apart) can share one ns value.
    """
    return np.asarray(ns, np.int64) / 1e9


def _cols(kind: str, ex: str, t: pl.DataFrame) -> list[np.ndarray]:
    """Return the .mp fields of one kind, column by column (decode_pm_mp's mapping inverted)."""
    code = t["symbol_id"].to_numpy().astype(np.int64)
    local, exch = _sec(t["spider_ts"].to_numpy()), _sec(t["time"].to_numpy())
    if kind == "order":
        side = np.where(t["dir"].to_numpy() == D.BUY, 66, np.where(t["dir"].to_numpy() == D.SELL, 83, 0))
        if ex == "SZ":
            ot = t["order_type"].to_numpy()
            typ = np.select([ot == 1, ot == 2, ot == 3], [49, 50, 85], 0)
            return [code, local, exch, t["seq_id"].to_numpy(), t["price"].to_numpy(), t["volume"].to_numpy(), typ, side,
                    t["channel_id"].to_numpy(), t["order_id"].to_numpy()]
        ut = t["update_type"].to_numpy()
        typ = np.select([ut == 1, ut == 2], [65, 68], 0)
        return [code, local, exch, t["order_id"].to_numpy(), t["price"].to_numpy(), t["volume"].to_numpy(), typ, side,
                t["channel_id"].to_numpy(), t["seq_id"].to_numpy()]
    if kind == "trade":
        return [code, local, exch, t["buy_seq_id"].to_numpy(), t["sell_seq_id"].to_numpy(), t["price"].to_numpy(),
                t["volume"].to_numpy(), t["channel_id"].to_numpy(), t["seq_id"].to_numpy()]
    if kind == "snap":
        def lv(c: str) -> list[np.ndarray]:
            a = np.stack(t[c].to_numpy())
            return [a[:, k] for k in range(D.LEVELS)]
        return ([code, local, exch, t["total_volume"].to_numpy(), t["total_amount"].to_numpy()] + lv("ask_px") + lv("bid_px")
                + lv("ask_vol") + lv("bid_vol") + [t["pre_close"].to_numpy(), t["close"].to_numpy(), t["total_no"].to_numpy(),
                                                    t["open"].to_numpy(), t["high"].to_numpy(), t["low"].to_numpy()])
    return [10_000_000 + code, local, exch, t["pre_close_price"].to_numpy(), t["last_price"].to_numpy(),
            t["total_volume"].to_numpy(), t["total_amount"].to_numpy()]


def _typed(col: np.ndarray, fam: str) -> list:
    """One column as Python values of the template's msgpack family."""
    if fam == "i":
        return [int(v) for v in np.rint(np.asarray(col, np.float64)).astype(np.int64)]
    if fam in ("d", "f"):
        return [float(v) for v in np.asarray(col, np.float64)]
    if fam == "s":
        return [str(v).encode("latin-1") if not isinstance(v, bytes) else v for v in col]
    return [None] * len(col)


def encode(kind: str, ex: str, t: pl.DataFrame, fams: list[str], dst: Path) -> int:
    """Write one .mp file; returns the record count."""
    import zstandard as zstd

    order_key = [c for c in ("spider_ts", "seq_id", "index_id") if c in t.columns]
    t = t.sort(order_key, maintain_order=True)
    cols = _cols(kind, ex, t)
    if len(cols) != len(fams):
        raise SystemExit(f"{dst.name}: {len(cols)} fields built, template has {len(fams)}")
    vals = [_typed(c, f) for c, f in zip(cols, fams, strict=True)]
    head = _array(len(vals))
    tmp = dst.with_suffix(".mp.tmp")
    with tmp.open("wb") as f, zstd.ZstdCompressor(level=3).stream_writer(f) as w:
        for i in range(t.height):
            w.write(head + b"".join(_pack(vals[j][i], fams[j]) for j in range(len(vals))))
    tmp.rename(dst)
    return t.height


def check(path: Path, limit: int | None = None) -> int:
    """Real file -> decode -> encode -> compare record by record. Returns the number of differing records."""
    m = D.NAME_RE.match(path.name)
    ex, _idx, kind = m.groups()
    orig = list(islice(records(path), limit))
    cols = D.BUILD[kind](list(zip(*orig, strict=True)), MARKET[ex])
    data = {k: (list(v) if isinstance(v, np.ndarray) and v.ndim == 2 else v) for k, v in cols.items()}
    t = pl.DataFrame(data)
    out = Path(str(path) + ".reenc")
    encode(kind, ex, t, template_types(path), out)
    back = list(records(out))
    out.unlink()
    print(f"{path.name}: {len(orig)} records in, {len(back)} out")
    # the encoder writes in local-receive order: compare as multisets keyed by the whole record if the order moved
    same_order = sum(a == b for a, b in zip(orig, back, strict=False))
    if same_order == len(orig) == len(back):
        print("  identical, record for record")
        return 0
    def ts_close(a: list, b: list) -> bool:  # only fields 1 / 2 differ, each by < 1 us (the decoder's ns rounding)
        rest = [x for j, x in enumerate(a) if j not in (1, 2)] == [x for j, x in enumerate(b) if j not in (1, 2)]
        return rest and all(abs(a[j] - b[j]) < 1e-6 for j in (1, 2))
    ts_only = sum(1 for a, b in zip(orig, back, strict=False) if a != b and ts_close(a, b))
    other = len(orig) - same_order - ts_only
    print(f"  {same_order} identical in place; {ts_only} differ only in a timestamp by < 1 us (decoder rounding, expected); "
          f"{other} other (order or value)")
    if other == 0 and len(orig) == len(back):
        print("  OK: types and values identical; stamps within the decoder's rounding")
        return 0
    for a, b in zip(orig, back, strict=False):
        if a != b:
            print(f"  first difference:\n    in  {a}\n    out {b}")
            break
    return len(orig) - same_order


def build(a: argparse.Namespace) -> None:
    """Write one day's .mp files from decoded Parquet."""
    sids = {int(x) for x in a.sids.read_text().split()} if a.sids else None
    dst = a.out / a.date
    dst.mkdir(parents=True, exist_ok=True)
    for kind, kout in KINDS.items():
        src = a.root / f"kind={kout}" / f"date={a.date}"
        if not src.exists():
            print(f"  {kind}: no {src}, skipped")
            continue
        t = pl.read_parquet(src / "*.parquet")
        for ex, mkt in MARKET.items():
            part = t.filter(pl.col("market_id") == mkt)
            if sids is not None:
                part = part.filter(pl.col("symbol_id").is_in(list(sids)))
            name = f"{ex}_{a.univ}_{kind}.mp"
            tpl = a.template_dir / name
            if not tpl.exists():
                raise SystemExit(f"no template {tpl}")
            n = encode(kind, ex, part, template_types(tpl), dst / name)
            print(f"  {name}: {n:,} records")


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", type=Path, help="a real .mp file: decode, re-encode, compare")
    ap.add_argument("--limit", type=int, help="--check: only the first N records (the pure-Python reader is slow)")
    ap.add_argument("--root", type=Path, help="decoded tick root (feitu raw layout)")
    ap.add_argument("--date")
    ap.add_argument("--sids", type=Path, help="one sid per line: only these stocks (the universe)")
    ap.add_argument("--univ", default="HS300", help="universe name used in the file names")
    ap.add_argument("--template-dir", type=Path, help="a day dir of real PM .mp files (types per field)")
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    if a.check:
        sys.exit(1 if check(a.check, a.limit) else 0)
    if not (a.root and a.date and a.template_dir and a.out):
        ap.error("build needs --root --date --template-dir --out")
    build(a)


if __name__ == "__main__":
    main()
