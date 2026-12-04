"""Ring instrument ids <-> PM stock sids, keyed on code AND market (docs/PM_DAILY_PIPELINE.md M2).

PM's sid is int(6-digit code) over A-share STOCKS only (sid2symbol: 5014 entries, no index, no suffix). A ring record's
instrument_id is a Wind id ("600000.SH", "000001.SZ", "399300.SZ", "000300.SH"). A bare 6-digit match is wrong:
000001 / 000300 / 000905 are SZ stocks AND SH indices. A record is a stock only if its code is in the A-share range OF ITS
MARKET (quarry.raw.A_SHARE_PREFIXES); everything else (indices, ETFs, suffix-less ids) maps to -1.
"""

from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

import numpy as np

# quarry/raw.py by path: the package __init__ pulls duckdb / polars, and 97's src tree may be partial
_spec = importlib.util.spec_from_file_location("_quarry_raw", Path(__file__).resolve().parents[2] / "src/quarry/raw.py")
assert _spec is not None and _spec.loader is not None
_raw = importlib.util.module_from_spec(_spec)
sys.modules[_spec.name] = _raw  # @dataclass resolves its module through sys.modules
_spec.loader.exec_module(_raw)
PREFIXES: dict[str, tuple[str, ...]] = {"SH": _raw.A_SHARE_PREFIXES["XSHG"], "SZ": _raw.A_SHARE_PREFIXES["XSHE"]}


def stock_sid(iid: np.ndarray, *, require: bool = True) -> np.ndarray:
    """int64 sid per Wind id for A-share stocks, -1 otherwise. ``require``: raise if no id carries a .SH / .SZ suffix
    (an old suffix-less ring would otherwise read as 'no stocks' or, keyed by code alone, as the wrong instruments)."""
    s = np.asarray(iid).astype(str)
    code, mkt = np.char.partition(s, ".")[:, 0], np.char.partition(s, ".")[:, 2]
    if require and not np.isin(mkt, ("SH", "SZ")).any():
        raise ValueError("no instrument id carries a .SH / .SZ suffix: this ring cannot tell an index from a stock")
    ok = np.zeros(s.shape, dtype=bool)
    for m, pre in PREFIXES.items():
        on = (mkt == m) & (np.char.str_len(code) == 6)
        for p in pre:
            ok |= on & np.char.startswith(code, p)
    out = np.full(s.shape, -1, dtype=np.int64)
    out[ok] = code[ok].astype(np.int64)
    return out


def wind_of_sid(sid: int) -> str:
    """A PM stock sid -> its Wind id (stocks only: SH codes start with 6, everything else in sid2symbol is SZ)."""
    c = f"{int(sid):06d}"
    m = "SH" if c.startswith(PREFIXES["SH"]) else "SZ" if c.startswith(PREFIXES["SZ"]) else None
    if m is None:
        raise ValueError(f"sid {sid}: not in the A-share stock range of either market")
    return f"{c}.{m}"
