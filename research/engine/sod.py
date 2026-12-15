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
import os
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
    # the 30-minute ZZDS sampler of the latest data day before D (not the sod samplerS), first time row: ZZSO's ctor reads
    # 'vr' there (PM's runtime, 1203 / 1204: sqrt(vr / 240) equals the term's stored value exactly on both traced stocks)
    "ZZDS30": "hstats/HS300/ZZDS/{P}/sampler.nc",
}

# engine key, source, variable in that file, status (docs/specs/<FAM>.md)
TABLE = [
    # ZZPE's first field is STREVRSL (zzpe.a == float32(STREVRSL) on every sampled stock of the 1202 capture; the lookup is
    # exact, so that is the name PM passes -- the earlier "STREVRS" came from a misread rodata spacing)
    ("zzpe.a", "barexp", "STREVRSL", "spec"),  # the style exposures are in _exp.nc (97 relay, 2026-12-02), not _stats.nc
    ("zzpe.b", "barexp", "RESVOL", "spec"),
    ("zzpe.c", "barexp", "MOMENTUM", "spec"),
    ("zzpe.d", "barexp", "LIQUIDTY", "spec"),
    ("zzpe.e", "barexp", "EARNYILD", "spec"),
    ("zzel.a", "ZZDS", "msr", "guessed"),  # docs/STATUS.md / ZZEL.md; pm_factors/decoded.py has a and b the other way round
    ("zzel.b", "barra", "SRisk", "guessed"),
    ("zzop.h", "ZZSQ", "ab", "spec"),  # ZZSQ samplerS of file D, one time row (I = 0); zzop.i / j exact on 1202 (relay 2026-12-03)
    ("zzop.i", "ZZSQ", "a", "spec"),
    ("zzop.j", "ZZSQ", "b", "spec"),
    ("zzzl.beta", "barra", "PBeta", "spec"),
    ("zzwa.fs", "dsod", "freeshare", "spec"),  # ZZWA's FS = [0x140]
    ("zzlf.ms30", "ZZDS30", "ms", "probe"),  # zzlf's scale candidates from the same file (its ctor also takes sqrt(x / 240))
    ("zzlf.msr30", "ZZDS30", "msr", "probe"),
    ("zzlf.mb30", "ZZDS30", "mb", "probe"),
    ("zzso.vr", "ZZDS30", "vr", "spec"),  # the raw table value; ZZSO [0x198] = sqrt(vr / 240), taken in the family
]


# Our own CED (research/ced, Parquet) in place of PM's CEDxr4d netCDF: CRUCIBLE_CED_STORE = the store root holding
# <dataset>/date=YYYYMMDD/part.parquet (one row per Wind symbol). Each CEDxr4d file maps to a dataset and a day by CED's read
# rule: barra (stats / exp) at the previous trading day, daily_sod at D, the p{k} lag files at the k-th trading day before D.
# The store's own partitions are the trading calendar. Values must match PM's files field for field (research/compare_ced.py).
CED_STORE = os.environ.get("CRUCIBLE_CED_STORE")
CED_MAP = {  # PM path template -> (dataset, lag in trading days; "k" = the template's p{k})
    "CEDxr4d/sod/barra/{D}_stats.nc": ("barra_stats", 1),
    "CEDxr4d/sod/barra/{D}_exp.nc": ("barra_exp", 1),
    "CEDxr4d/daily/{D}_SOD.nc": ("daily_sod", 0),
    "CEDxr4d/daily/p{k}/{D}_SOD.nc": ("daily_sod", "k"),
    "CEDxr4d/daily/p{k}/{D}_EOD.nc": ("daily_eod", "k"),
    "CEDxr4d/index/daily_eod/p{k}/{D}.nc": ("index_eod", "k"),
}


def _ced_day(dataset: str, date: int, lag: int) -> str | None:
    """Return the store's partition day of ``dataset`` lag trading days before ``date`` (0 = date itself), or None."""
    root = Path(CED_STORE) / dataset
    days = sorted(p.name[5:] for p in root.glob("date=*") if (p / "part.parquet").exists()) if root.exists() else []
    if lag == 0:
        return str(date) if str(date) in days else None
    before = [d for d in days if d < str(date)]
    return before[-lag] if len(before) >= lag else None


def _ced_frame(tmpl: str, date: int, k: int = 0) -> tuple[Path, object]:
    """(path, polars frame) of the dataset day a CEDxr4d template stands for, or (path, None)."""
    import polars as pl
    dataset, lag = CED_MAP[tmpl]
    day = _ced_day(dataset, date, k if lag == "k" else lag)
    p = Path(CED_STORE) / dataset / f"date={day}" / "part.parquet"
    return p, (pl.read_parquet(p) if day else None)


def _code(sym: str) -> int | None:
    c = str(sym).split(".")[0]
    return int(c) if c.isdigit() else None


def ced_table(tmpl: str, date: int, k: int = 0) -> tuple[Path, dict[int, dict[str, float]] | None]:
    """_nc_table's shape (code -> field -> value) from our store."""
    p, df = _ced_frame(tmpl, date, k)
    if df is None:
        return p, None
    cols = [c for c in df.columns if c not in ("symbol", "date")]
    out = {}
    for row in df.select(["symbol", *cols]).iter_rows():
        c = _code(row[0])
        if c is not None:
            out[c] = {f: (float(v) if v is not None else float("nan")) for f, v in zip(cols, row[1:], strict=True)}
    return p, out


def ced_cube(tmpl: str, date: int, k: int = 0) -> tuple[Path, tuple[list[str], dict[int, np.ndarray]] | None]:
    """_raw_cube's shape (V names, code -> x[1, V]) from our store, or None."""
    p, t = ced_table(tmpl, date, k)
    if not t:
        return p, None
    names = list(next(iter(t.values())))
    return p, (names, {c: np.array([[kv.get(v, float("nan")) for v in names]]) for c, kv in t.items()})


# Our own 1min_src (research/pm_daily/min1_build.py, Parquet) in place of PM's 1min_src netCDF: CRUCIBLE_MIN1_STORE = the
# --out root holding min1/date=YYYYMMDD/{stock,index}.parquet, keyed by DATA day; PM's p{k}/{D}.nc is the k-th trading day
# before D, the store's own partitions being the calendar (as _ced_day).
MIN1_STORE = os.environ.get("CRUCIBLE_MIN1_STORE")
MIN1_MAP = {"1min_src/p{k}/{D}.nc": "stock", "index/1min_src/p{k}/{D}.nc": "index"}


def min1_cube(tmpl: str, date: int, k: int) -> tuple[Path, tuple[list[str], dict[int, np.ndarray]] | None]:
    """_raw_cube's shape (V names, code -> x[257, V]) of our min1 day k trading days before date, or (path, None)."""
    import polars as pl
    root = Path(MIN1_STORE) / "min1"
    kind = MIN1_MAP[tmpl]
    days = sorted(p.name[5:] for p in root.glob("date=*") if (p / f"{kind}.parquet").exists()) if root.exists() else []
    before = [d for d in days if d < str(date)]
    day = before[-k] if k >= 1 and len(before) >= k else None
    p = root / f"date={day}" / f"{kind}.parquet"
    if day is None:
        return p, None
    df = pl.read_parquet(p).sort("sid", "label")
    names = [c for c in df.columns if c not in ("sid", "mkt", "label")]
    nI = df.select("label").n_unique()
    x = df.select(names).to_numpy().astype(np.float64)
    sids = df.get_column("sid").to_numpy()
    out = {}
    for i in range(0, len(sids), nI):
        out[int(sids[i])] = np.ascontiguousarray(x[i:i + nI])
    return p, (names, out)


def pm_field(names, var: str) -> str | None:
    """PM's field lookup by name (0x136230 -> 0x8cb60): unordered_map<string, int>::find on the cube's V labels, an EXACT
    match (relay asm read 2026-12-03); a miss is PM's error path."""
    return var if var in names else None


def load(date: int, prod: Path, i_slot: int = 0) -> tuple[list[str], dict[int, list[float]], list[str]]:
    """(keys, sid -> values in key order, notes): every TABLE row whose file exists; a missing file is a note, not an error."""
    tabs, notes = {}, []
    for src, tmpl in SOURCES.items():
        if "{P}" in tmpl:  # the latest dated folder before D that holds the file
            root = prod / tmpl.split("{P}")[0]
            tail = tmpl.split("{P}")[1].lstrip("/")
            days = sorted(d.name for d in root.glob("2*") if d.name < str(date) and (d / tail).exists()) if root.exists() else []
            p = root / days[-1] / tail if days else root / "MISSING" / tail
        else:
            p = prod / tmpl.format(D=date)
        if CED_STORE and tmpl in CED_MAP:
            p, t = ced_table(tmpl, date)
            if t is not None:
                tabs[src] = t
                notes.append(f"{src}: {p} (our CED, {len(t)} stocks)")
            else:
                notes.append(f"{src}: MISSING {p} (our CED)")
            continue
        if p.exists():
            tabs[src] = _nc_table(p, 0 if src.startswith("bar") or src == "ZZDS30" else i_slot)
            notes.append(f"{src}: {p} ({len(tabs[src])} stocks)")
        else:
            notes.append(f"{src}: MISSING {p}")
    keys = [k for k, src, _, _ in TABLE if src in tabs]
    sids = sorted({s for t in tabs.values() for s in t})
    vals = {}
    for s in sids:
        row = []
        for k, src, var, st in TABLE:
            if src in tabs:
                kv = tabs[src].get(s)
                fld = pm_field(kv, var) if kv is not None else None
                if st == "probe" and fld is None:  # a probe key whose field the file lacks: NaN, not an error
                    row.append(float("nan"))
                    continue
                if k.startswith("zzpe.") and kv is None:  # a stock not in the file: the output keeps its initial 0
                    row.append(0.0)
                    continue
                if kv is not None and fld is None:
                    raise SystemExit(f"{SOURCES[src]}: no variable {var!r} (has {sorted(kv)[:12]} ...)")
                row.append(kv[fld] if kv is not None else float("nan"))  # double, as PM's loader (NcVar::getVar(double*))
        vals[s] = row
    zk, zv, _, zn = zzzl_refs(date, prod)
    notes += zn
    if zv:
        nan = [float("nan")] * len(zk)
        for s in set(vals) | set(zv):
            vals[s] = vals.get(s, [float("nan")] * len(keys)) + zv.get(s, nan)
        keys = keys + zk
    jk, jv, _, jn = zzja_refs(date, prod)
    notes += jn
    if jv:
        nan = [float("nan")] * len(jk)
        for s in set(vals) | set(jv):
            vals[s] = vals.get(s, [float("nan")] * len(keys)) + jv.get(s, nan)
        keys = keys + jk
    return keys, vals, notes


# ZZZL's references (docs/specs/ZZZL.md): lags k = 1..3 of the stock's open / close and minute midPriceLastValid, scaled by
# ret_adj(D) * prod_{j<=k} ret_adj(p_j) (the spec's inclusive chain, reproduced as is), and the index's open / close / minute
# lastTradePrice raw. Paths confirmed on the 97 prod mirror (relay, 2026-12-03): every file and label as below.
ZZZL_FILES = {
    "adj0": "CEDxr4d/daily/{D}_SOD.nc",            # ret_adj(D)
    "adj": "CEDxr4d/daily/p{k}/{D}_SOD.nc",        # ret_adj(p_k)
    "eod": "CEDxr4d/daily/p{k}/{D}_EOD.nc",        # open / close of D-k
    "min": "1min_src/p{k}/{D}.nc",                 # midPriceLastValid, I = 0 = 09:15 (prod root, not CEDxr4d)
    "ieod": "CEDxr4d/index/daily_eod/p{k}/{D}.nc",  # index open / close
    "imin": "index/1min_src/p{k}/{D}.nc",           # index lastTradePrice (prod root)
}
ZZZL_INDEX = 399300  # HS300 -> 399300.SZ; index files code it 10000000 + code


# ZZJA (docs/specs/ZZJA.md, solved 2026-12-04 on the 1203 capture): zzja = ssqrt(cum_amount / H[k] * S), H[k] = mean over
# p1..pN of 1min_src dollarVolumeTotal[k] (I = 0 = 09:15), S = mean over p1..pN of CEDxr4d/daily/p{d}/{D}_EOD.nc 'tot';
# N = the private cfg zzja.prevDays, so every N = 1..10 is written (table ZZJAH fields h1..h10, sod keys zzja.s1..s10) and
# the C++ family picks its own. Days summed in order p1, p2, ... then divided by N (float64).
ZZJA_DAYS = 10


def zzja_refs(date: int, prod: Path):
    """(sod keys, sid -> values, the ZZJAH table or None, notes)."""
    notes, mins, eods = [], [], []
    for d in range(1, ZZJA_DAYS + 1):
        pm_, pe = prod / f"1min_src/p{d}/{date}.nc", prod / f"CEDxr4d/daily/p{d}/{date}_EOD.nc"
        if MIN1_STORE:
            pm_, cube = min1_cube("1min_src/p{k}/{D}.nc", date, d)
            mins.append(cube)
        else:
            mins.append(_raw_cube(pm_) if pm_.exists() else None)
        if CED_STORE:
            pe, cube = ced_cube("CEDxr4d/daily/p{k}/{D}_EOD.nc", date, d)
            eods.append(cube)
        else:
            eods.append(_raw_cube(pe) if pe.exists() else None)
        if mins[-1] is None or eods[-1] is None:
            notes.append(f"zzja p{d}: MISSING {pm_ if mins[-1] is None else pe}")
    keys = [f"zzja.s{n}" for n in range(1, ZZJA_DAYS + 1)]
    if mins[0] is None or eods[0] is None:
        return keys, {}, None, notes
    sids = sorted(mins[0][1])
    nI = mins[0][1][sids[0]].shape[0]
    vals, tab = {}, {}
    for sid in sids:
        hs = np.full((nI, ZZJA_DAYS), np.nan)
        ss = [float("nan")] * ZZJA_DAYS
        acc_h, acc_s = np.zeros(nI), 0.0
        for n in range(1, ZZJA_DAYS + 1):
            m, e = mins[n - 1], eods[n - 1]
            if m is None or e is None:
                break
            xm, xe = m[1].get(sid), e[1].get(sid)
            col = xm[:, m[0].index("dollarVolumeTotal")] if xm is not None else np.full(nI, np.nan)
            acc_h = acc_h + col
            acc_s = acc_s + (float(xe[0, e[0].index("tot")]) if xe is not None else float("nan"))
            hs[:, n - 1] = acc_h / n
            ss[n - 1] = acc_s / n
        tab[sid] = hs
        vals[sid] = ss
    notes.append(f"zzja: {len(sids)} stocks, {nI} minutes, N = 1..{ZZJA_DAYS}")
    return keys, vals, ("ZZJAH", [float(i) for i in range(nI)], [f"h{n}" for n in range(1, ZZJA_DAYS + 1)], tab), notes


def _raw_cube(path: Path) -> tuple[list[str], dict[int, np.ndarray]]:
    """(V names, code -> x[I, V]) of x[S, 0, I, V]; S may be '600000.SH' or a number (index: 10000000 + code)."""
    import h5netcdf
    with h5netcdf.File(path, "r") as f:
        lab = lambda k: [x.decode() if isinstance(x, bytes) else str(x) for x in np.asarray(f.variables[k][...]).ravel().tolist()]  # noqa: E731
        S, V = lab("S"), lab("V")
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :]
    out = {}
    for i, sc in enumerate(S):
        code = sc.split(".")[0]
        if code.replace(".0", "").isdigit():
            c = int(float(code))
            out[c % 10000000 if c >= 10000000 else c] = np.ascontiguousarray(x[i])
    return V, out


def zzzl_refs(date: int, prod: Path, lags: int = 3):
    """(sod keys, sid -> values, the ZZZLM minute table or None, notes). Missing files leave their values NaN."""
    notes, have = [], {}
    def get(name, k=0):
        tmpl = ZZZL_FILES[name]
        if CED_STORE and tmpl in CED_MAP:
            if (name, k) not in have:
                pth, cube = ced_cube(tmpl, date, k)
                notes.append(f"zzzl {name} p{k}: {pth} (our CED)" if cube else f"zzzl {name} p{k}: MISSING {pth} (our CED)")
                have[(name, k)] = cube
            return have[(name, k)]
        if MIN1_STORE and tmpl in MIN1_MAP:
            if (name, k) not in have:
                pth, cube = min1_cube(tmpl, date, k)
                notes.append(f"zzzl {name} p{k}: {pth} (our min1)" if cube else f"zzzl {name} p{k}: MISSING {pth} (our min1)")
                have[(name, k)] = cube
            return have[(name, k)]
        pth = prod / tmpl.format(D=date, k=k)
        if not pth.exists():
            notes.append(f"zzzl {name} p{k}: MISSING {pth}")
            return None
        if (name, k) not in have:
            have[(name, k)] = _raw_cube(pth)
            notes.append(f"zzzl {name} p{k}: {pth}")
        return have[(name, k)]
    def var(cube, code, v, row=0):
        if cube is None or code not in cube[1] or v not in cube[0]:
            return float("nan")
        return float(cube[1][code][row, cube[0].index(v)])
    a0 = get("adj0")
    sids = sorted(a0[1]) if a0 else []
    keys = [f"zzzl.{c}{k}" for c in "xuyv" for k in range(1, lags + 1)]
    vals, scale = {}, {}
    for sid in sids:
        sc, row = var(a0, sid, "ret_adj"), {}
        for k in range(1, lags + 1):
            sc = sc * var(get("adj", k), sid, "ret_adj")
            scale[(sid, k)] = sc
            e, ie = get("eod", k), get("ieod", k)
            row[f"zzzl.x{k}"] = var(e, sid, "open") * sc
            row[f"zzzl.u{k}"] = var(e, sid, "close") * sc
            row[f"zzzl.y{k}"] = var(ie, ZZZL_INDEX, "open")
            row[f"zzzl.v{k}"] = var(ie, ZZZL_INDEX, "close")
        vals[sid] = [row[k_] for k_ in keys]
    mins = [get("min", k) for k in range(1, lags + 1)]
    imins = [get("imin", k) for k in range(1, lags + 1)]
    if not sids or not any(m is not None for m in mins):
        return keys, vals, None, notes
    n = max(m[1][next(iter(m[1]))].shape[0] for m in mins if m is not None and m[1])
    fields = [f"s{k}" for k in range(1, lags + 1)] + [f"i{k}" for k in range(1, lags + 1)]
    icol = np.full((n, lags), np.nan)
    for k, im in enumerate(imins):
        if im is not None and ZZZL_INDEX in im[1] and "lastTradePrice" in im[0]:
            c = im[1][ZZZL_INDEX][:, im[0].index("lastTradePrice")]
            icol[: len(c), k] = c
    tab = {}
    for sid in sids:
        x = np.full((n, 2 * lags), np.nan)
        for k, m in enumerate(mins):
            if m is not None and sid in m[1] and "midPriceLastValid" in m[0]:
                c = m[1][sid][:, m[0].index("midPriceLastValid")] * scale[(sid, k + 1)]
                x[: len(c), k] = c
        x[:, lags:] = icol
        tab[sid] = x
    return keys, vals, ("ZZZLM", [float(i) for i in range(n)], fields, tab), notes


# Prior-day time tables (samplerS with an I axis of 'HH:MM:SS' local labels): read per stock at the current time.
CUBES = {f: f"hstats/sod/HS300/{f}/{{D}}/samplerS.nc" for f in ("ZZWA", "ZZMS", "ZZAL", "ZZQI", "ZZUG", "ZZVC", "ZZDS", "ZZXC", "ZZHL", "ZZTS", "ZZGW", "ZZQO")}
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
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :]  # double, as PM (the model input is float32, not this)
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
    for name in ("ZZAC", "ZZCR"):  # samplerR parquet tables (D-1 folder): ZZSO / ZZOE quantiles, ZZWF thresholds
        t, n = samplerR_table(name, date, prod)
        notes.append(n)
        if t is not None:
            tabs.append(t)
    _, _, ztab, zn = zzzl_refs(date, prod)
    if ztab is not None:
        tabs.append(ztab)
        notes.append(f"table ZZZLM: {len(ztab[3])} stocks, {len(ztab[1])} minutes")
    _, _, jtab, _ = zzja_refs(date, prod)
    if jtab is not None:
        tabs.append(jtab)
        notes.append(f"table ZZJAH: {len(jtab[3])} stocks, {len(jtab[1])} minutes")
    return tabs, notes


def tclock(tod: float) -> float:
    """Local second of day -> the lunch-free trading clock (09:30 = 0, 13:00 = 7200)."""
    return tod - 34200.0 if tod < 46800.0 else tod - 39600.0


def samplerR_table(name: str, date: int, prod: Path):
    """hstats/HS300/<name>/<latest folder before D>/samplerR.parquet -> (table, note); labels = the local tod (s) of rec_epoch.
    ZZAC (ZZSO / ZZOE): 48 bins per sid, columns as.q* / bs.q* (relay, 97 mirror 2026-12-03)."""
    import datetime as dt
    import polars as pl
    root = prod / "hstats" / "HS300" / name
    days = sorted(p.name for p in root.glob("2*") if p.name < str(date) and (p / "samplerR.parquet").exists()) if root.exists() else []
    if not days:
        return None, f"table {name}: MISSING samplerR before {date} under {root}"
    df = pl.read_parquet(root / days[-1] / "samplerR.parquet")
    fields = [c for c in df.columns if c not in ("sid", "rec_epoch")]
    if "rec_epoch" not in df.columns:  # per-stock, no time axis (ZZCR): one row at clock 0
        v = {int(r["sid"]): np.array([[float(r[f]) if r[f] is not None else np.nan for f in fields]]) for r in df.iter_rows(named=True)}
        return (name, [0.0], fields, v), f"table {name}: {root / days[-1]} ({len(v)} stocks, no time axis, {len(fields)} fields)"
    ep = df["rec_epoch"].to_numpy().astype(np.float64)
    ep = ep / 1e9 if np.nanmax(ep) > 1e12 else ep
    cst = dt.timezone(dt.timedelta(hours=8))
    tod = np.array([(dt.datetime.fromtimestamp(float(x), cst) - dt.datetime.fromtimestamp(float(x), cst).replace(hour=0, minute=0, second=0, microsecond=0)).total_seconds() for x in ep])
    df = df.with_columns(pl.Series("_clk", [float(int(x)) for x in tod]))  # labels = HH:MM:SS tod (ZZSO.md ROW PLACEMENT), date ignored
    lab = sorted(set(df["_clk"].to_list()))
    pos = {v: i for i, v in enumerate(lab)}
    v = {}
    for sid, g in df.group_by("sid"):
        x = np.full((len(lab), len(fields)), np.nan)
        for row in g.iter_rows(named=True):
            x[pos[row["_clk"]]] = [float(row[f]) if row[f] is not None else np.nan for f in fields]
        v[int(sid[0] if isinstance(sid, tuple) else sid)] = x
    return (name, [float(x) for x in lab], fields, v), f"table {name}: {root / days[-1]} ({len(v)} stocks, {len(lab)} bins x {len(fields)} fields)"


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
