r"""Start-of-day constants for the engine (sod.bin): the per-stock values PM's terms read once at start-up, under PM's output names.

Files are opened the way PM's cfg names them, under its prod root, with {D} = the trading day (sod naming: a file named D
holds what was known at the end of D-1):
  barra   <prod>/CEDxr4d/sod/barra/{D}_stats.nc          (ZZEL SRisk, ZZZL PBeta)
  barexp  <prod>/CEDxr4d/sod/barra/{D}_exp.nc            (ZZPE style exposures)
  dsod    <prod>/CEDxr4d/daily/{D}_SOD.nc                (ZZWA freeshare; this file holds day D itself)
  ZZSQ    <prod>/hstats/sod/HS300/ZZSQ/{D}/samplerS.nc   (ZZOP's order-age priors ab / a / b)
  ZZDS    <prod>/hstats/sod/HS300/ZZDS/{D}/samplerS.nc   (ZZEL's msr)
Each output is one row of TABLE: (engine key, source, variable, status). status 'spec' = the source and variable are decoded;
'guessed' = something about the source is still open (see docs/specs). The engine exposes every key as a --marks / --rows
column, 0 before the open (PM's slot 8 gate), and NaN for a stock the file does not have.

    python research/engine/sod.py --date 20261126 --prod /work/crucible_data/prodfiles_224 --out work/20261126/sod.bin
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pm_factors"))
from decoded import _nc_table  # noqa: E402  (x[S, 0, I, V] by S code -> {V: value})

SOURCES = {
    "barra": "CEDxr4d/sod/barra/{D}_stats.nc",
    "barexp": "CEDxr4d/sod/barra/{D}_exp.nc",
    "dsod": "CEDxr4d/daily/{D}_SOD.nc",
    "ZZSQ": "hstats/sod/HS300/ZZSQ/{D}/samplerS.nc",
    "ZZDS": "hstats/sod/HS300/ZZDS/{D}/samplerS.nc",
}

# engine key, source, variable in that file, status (docs/specs/<FAM>.md)
TABLE = [
    # ZZPE's names go through pm_field: "STREVRS" (7 chars in rodata) reads STREVRSL (verified on the 1202 capture)
    ("zzpe.a", "barexp", "STREVRS", "spec"),  # the style exposures are in _exp.nc (97 relay, 2026-12-02), not _stats.nc
    ("zzpe.b", "barexp", "RESVOL", "spec"),
    ("zzpe.c", "barexp", "MOMENTUM", "spec"),
    ("zzpe.d", "barexp", "LIQUIDTY", "spec"),
    ("zzpe.e", "barexp", "EARNYILD", "spec"),
    ("zzel.a", "ZZDS", "msr", "guessed"),  # STATUS.md / ZZEL.md; pm_factors/decoded.py has a and b the other way round
    ("zzel.b", "barra", "SRisk", "guessed"),
    ("zzop.h", "ZZSQ", "ab", "guessed"),  # ZZOP.md open: the I index inside ZZSQ (r230's I = 0 of D-1 did not match)
    ("zzop.i", "ZZSQ", "a", "guessed"),
    ("zzop.j", "ZZSQ", "b", "guessed"),
    ("zzzl.beta", "barra", "PBeta", "spec"),
    ("zzwa.fs", "dsod", "freeshare", "spec"),  # ZZWA's FS = [0x140]  # input of ZZZL (not an output; ZZZL also needs the live index, not built)
]


def f32(v: float) -> float:
    """PM's 4D loader stores cube values as float32 (97, 1202 capture: every start-of-day constant == float32(file value))."""
    return float(np.float32(v))


def pm_field(names, var: str) -> str | None:
    """PM's field lookup by name (0x136230): the exact label if present, else the first label (file order) starting with it
    -- "STREVRS" reads STREVRSL (97, 1202 capture: zzpe.a == float32(STREVRSL) on every sampled stock). Exact-first keeps
    one-letter names like 'a' off 'ab'; the precise compare in 0x136230 is still to be read."""
    names = list(names)
    if var in names:
        return var
    return next((n for n in names if n.startswith(var)), None)


def load(date: int, prod: Path, i_slot: int = 0) -> tuple[list[str], dict[int, list[float]], list[str]]:
    """(keys, sid -> values in key order, notes): every TABLE row whose file exists; a missing file is a note, not an error."""
    tabs, notes = {}, []
    for src, tmpl in SOURCES.items():
        p = prod / tmpl.format(D=date)
        if p.exists():
            tabs[src] = _nc_table(p, i_slot if not src.startswith("bar") else 0)
            notes.append(f"{src}: {p} ({len(tabs[src])} stocks)")
        else:
            notes.append(f"{src}: MISSING {p}")
    keys = [k for k, src, _, _ in TABLE if src in tabs]
    sids = sorted({s for t in tabs.values() for s in t})
    vals = {}
    for s in sids:
        row = []
        for k, src, var, _ in TABLE:
            if src in tabs:
                kv = tabs[src].get(s)
                fld = pm_field(kv, var) if kv is not None else None
                if k.startswith("zzpe.") and fld is None:  # no such field (or stock): the output keeps its initial 0
                    row.append(0.0)
                    continue
                if kv is not None and fld is None:
                    raise SystemExit(f"{SOURCES[src]}: no variable {var!r} (has {sorted(kv)[:12]} ...)")
                row.append(f32(kv[fld]) if kv is not None else float("nan"))
        vals[s] = row
    return keys, vals, notes


# Prior-day time tables (samplerS with an I axis of 'HH:MM:SS' local labels): read per stock at the current time.
CUBES = {f: f"hstats/sod/HS300/{f}/{{D}}/samplerS.nc" for f in ("ZZWA", "ZZMS", "ZZAL", "ZZQI", "ZZUG", "ZZVC", "ZZDS", "ZZXC", "ZZHL")}
CUBES["ZZUGSS"] = "hstats/sod/HS300/ZZUG/{D}/samplerSS.nc"  # the daily ZZUG cube (V ab cd s m a c b d) zzyj / zzxt / zzlk read


def hms(x: str) -> float:
    """'HH:MM:SS' -> seconds of day."""
    h, m, sec = (int(v) for v in x.split(":"))
    return float(h * 3600 + m * 60 + sec)


def nc_cube(path: Path) -> tuple[list[float], list[str], dict[int, np.ndarray]]:
    """(label seconds per I, V names, sid -> x[I, V]) of one samplerS file (x[S, 0, I, V])."""
    import h5netcdf
    with h5netcdf.File(path, "r") as f:
        lab = lambda k: [x.decode() if isinstance(x, bytes) else str(x) for x in np.asarray(f.variables[k][...]).ravel().tolist()]  # noqa: E731
        S, I, V = lab("S"), lab("I"), lab("V")
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :].astype(np.float32).astype(np.float64)  # PM: float32
    out = {}
    for i, sc in enumerate(S):
        code = sc.split(".")[0]
        if code.isdigit():
            out[int(code)] = np.ascontiguousarray(x[i])
    return [hms(v) for v in I], V, out


def load_tables(date: int, prod: Path) -> tuple[list[tuple[str, list[float], list[str], dict[int, np.ndarray]]], list[str]]:
    """Every CUBES file that exists for the day, and a note per file."""
    tabs, notes = [], []
    for name, tmpl in CUBES.items():
        p = prod / tmpl.format(D=date)
        if p.exists():
            lab, fields, v = nc_cube(p)
            tabs.append((name, lab, fields, v))
            notes.append(f"table {name}: {p} ({len(v)} stocks, {len(lab)} rows x {len(fields)} fields)")
        else:
            notes.append(f"table {name}: MISSING {p}")
    return tabs, notes


def write_tables(tabs: list, dst: Path) -> int:
    """tab.bin: "CRUTB001", n_tables (u64); per table: name, n_rows (u32), n_fields (u32), labels f64[n_rows], fields
    (newline-joined), n_sids (u64), then sid (i64) + x[n_rows][n_fields] f64. Strings are a u64 length + bytes."""
    def text(b: str) -> bytes:
        e = b.encode()
        return struct.pack("<Q", len(e)) + e
    with dst.open("wb") as f:
        f.write(b"CRUTB001" + struct.pack("<Q", len(tabs)))
        for name, lab, fields, v in tabs:
            f.write(text(name) + struct.pack("<II", len(lab), len(fields)) + np.asarray(lab, "<f8").tobytes())
            f.write(text("".join(x + "\n" for x in fields)) + struct.pack("<Q", len(v)))
            for sid, x in v.items():
                f.write(struct.pack("<q", sid) + np.asarray(x, "<f8").tobytes())
    return len(tabs)


def write(keys: list[str], vals: dict[int, list[float]], dst: Path) -> int:
    """sod.bin: "CRUSD001", n_keys (u32), pad, keys length (u64), keys (newline-joined), n_sids (u64), then sid (i64) + values."""
    text = "".join(k + "\n" for k in keys).encode()
    with dst.open("wb") as f:
        f.write(b"CRUSD001" + struct.pack("<II", len(keys), 0) + struct.pack("<Q", len(text)) + text + struct.pack("<Q", len(vals)))
        for s, row in vals.items():
            f.write(struct.pack("<q", s) + np.asarray(row, "<f8").tobytes())
    return len(vals)


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--prod", type=Path, required=True, help="PM's prod root (the cfg's prod_root, or 97's copy of it)")
    ap.add_argument("--i-slot", type=int, default=0, help="I index read from the samplerS files (ZZOP.md: still open)")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    keys, vals, notes = load(a.date, a.prod, a.i_slot)
    print("\n".join(notes))
    print(f"{write(keys, vals, a.out)} stocks x {len(keys)} keys -> {a.out}")


if __name__ == "__main__":
    main()
