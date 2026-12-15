r"""PM's model matrix from the engine: the featFile's 209 columns, in order, at every L2 snapshot PM scores, plus a coverage report.

PM's alpha.parquet has one row per snapshot with exchange time 09:30:00 .. 14:56:59, keyed (sid, src_epoch). The engine's
``--rows`` mode writes exactly that grid: after each such snapshot is applied, one row of the requested keys. A featFile
column is filled only when the engine has a key of that exact name (or one given by ``--alias``); every other column is NaN,
which is what LightGBM's missing-value branches see. Nothing is guessed: an unbuilt column stays NaN.

Used by ``run_cpp.py --matrix <featFile csv>``; standalone, it reads a rows.bin the engine already wrote:

    python research/engine/matrix.py --rows work/20261130/rows.bin --date 20261130 --feature-csv <csv> --out data/engine
"""

from __future__ import annotations

import argparse
import datetime as dt
from pathlib import Path

import numpy as np
import polars as pl

CST = dt.timezone(dt.timedelta(hours=8))


def feature_names(csv: Path) -> list[str]:
    """The model's columns in order: Column_i = data row i of the featFile (the first line is a 'name' header)."""
    lines = [ln.strip() for ln in csv.read_text(errors="replace").splitlines() if ln.strip()]
    names = [ln.split(",")[0].strip() for ln in lines]
    return names[1:] if names and names[0].lower() == "name" else names


def read_alias(path: Path | None) -> dict[str, str]:
    """featFile name -> engine key, one 'name<TAB>key' per line ('#' comments); only for a decoded name mismatch."""
    if path is None:
        return {}
    out = {}
    for ln in path.read_text().splitlines():
        if ln.strip() and not ln.startswith("#"):
            name, key = ln.split("\t")[:2]
            out[name.strip()] = key.strip()
    return out


def write_cols(names: list[str], alias: dict[str, str], dst: Path) -> list[str]:
    """cols.txt for the engine: the engine key of each featFile column, in featFile order."""
    keys = [alias.get(n, n) for n in names]
    dst.write_text("".join(k + "\n" for k in keys))
    return keys


def read_rows(path: Path) -> tuple[list[str], np.ndarray, np.ndarray]:
    """rows.bin -> (keys, resolved flag per key, records with sid / s / t / lsod / v[n])."""
    b = path.read_bytes()
    if b[:8] != b"CRURW001":
        raise SystemExit(f"bad rows header in {path}")
    nc = int(np.frombuffer(b, "<u4", 1, 8)[0])
    kl = int(np.frombuffer(b, "<u8", 1, 16)[0])
    keys = b[24: 24 + kl].decode().split("\n")[:nc]
    o = 24 + kl
    flags = np.frombuffer(b, "u1", nc, o).astype(bool)
    o += (nc + 7) // 8 * 8
    dtype = np.dtype([("sid", "<i8"), ("s", "<f8"), ("t", "<f8"), ("lsod", "<f8"), ("v", "<f8", (nc,))])
    n, rest = divmod(len(b) - o, dtype.itemsize)
    if rest:
        raise SystemExit(f"{path}: {rest} trailing bytes, the engine run was cut short")
    return keys, flags, np.frombuffer(b, dtype, n, o)


def midnight_epoch(date: int) -> float:
    """Epoch seconds of 00:00 CST on date (src_epoch = this + the exchange second of day)."""
    d = dt.datetime.strptime(str(date), "%Y%m%d").replace(tzinfo=CST)
    return d.timestamp()


def build(rows: Path, date: int, names: list[str], out: Path, gain: Path | None = None) -> tuple[Path, Path]:
    """Write matrix_<date>.parquet and coverage_<date>.tsv; return both paths."""
    keys, flags, rec = read_rows(rows)
    # CRUCIBLE_VARIANTS columns "<col>@<tag>" (engine families/variants.hpp) ride after the featFile's, and only those
    extra = keys[len(names):]
    if len(keys) < len(names) or any("@" not in k for k in extra):
        raise SystemExit(f"{rows} has {len(keys)} columns, the featFile {len(names)} (extras must be <col>@<tag> variants)")
    base = midnight_epoch(date)
    cols: dict[str, np.ndarray] = {"sid": rec["sid"], "src_epoch": base + rec["s"], "s": rec["s"], "t": rec["t"], "lsod": rec["lsod"]}
    v = rec["v"]
    for i, n in enumerate(names):
        cols[n] = v[:, i]
    for i, n in enumerate(extra, start=len(names)):
        cols[n] = v[:, i]
    out.mkdir(parents=True, exist_ok=True)
    mx = out / f"matrix_{date}.parquet"
    # one row order whatever the engine's thread schedule: (sid, t, s, src_epoch) is unique per row, so the file is
    # byte-identical across runs of the same day (rows arrive in per-thread order otherwise)
    pl.DataFrame(cols).sort(["sid", "t", "s", "src_epoch"]).write_parquet(mx)
    g = read_gain(gain, len(names)) if gain else None
    nrow = max(len(rec), 1)
    finite = np.isfinite(v).sum(axis=0) / nrow if len(rec) else np.zeros(len(names))
    lines = ["col\tname\tkey\tbuilt\tfinite_share" + ("\tgain_share" if g is not None else "")]
    for i, n in enumerate(names):
        ln = f"Column_{i}\t{n}\t{keys[i]}\t{int(flags[i])}\t{finite[i]:.4f}"
        if g is not None:
            ln += f"\t{g[i]:.5f}"
        lines.append(ln)
    built = int(flags.sum())
    tail = f"# {built} of {len(names)} columns built"
    if g is not None:
        tail += f", gain share built {g[flags].sum():.4f}"
    dup = pl.DataFrame({"sid": rec["sid"], "s": rec["s"]}).is_duplicated().sum() if len(rec) else 0
    tail += f"; {len(rec)} rows, {len(np.unique(rec['sid']))} sids, {dup} rows share (sid, s)"
    lines.append(tail)
    cov = out / f"coverage_{date}.tsv"
    cov.write_text("\n".join(lines) + "\n")
    print(tail[2:])
    return mx, cov


def read_gain(path: Path, n: int) -> np.ndarray:
    """Gain share per column from a 'col<TAB>gain' file (col = index or Column_i), normalised to sum 1."""
    g = np.zeros(n)
    for ln in path.read_text().splitlines():
        if not ln.strip() or ln.startswith("#"):
            continue
        c, x = ln.split("\t")[:2]
        try:
            i = int(c.removeprefix("Column_"))
            g[i] += float(x)
        except ValueError:
            continue
    return g / g.sum() if g.sum() > 0 else g


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--rows", type=Path, required=True)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--feature-csv", type=Path, default=Path("/work/crucible_data/prod_models/lgb_fn_v1_209_cte.csv"))
    ap.add_argument("--gain", type=Path, help="'col<TAB>gain' per column (the model's split-gain share) for the coverage report")
    ap.add_argument("--out", type=Path, default=Path("data/engine"))
    a = ap.parse_args()
    build(a.rows, a.date, feature_names(a.feature_csv), a.out, a.gain)


if __name__ == "__main__":
    main()
