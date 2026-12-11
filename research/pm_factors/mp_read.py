r"""Read PM's .mp market-data files (zstd-compressed stream of msgpack arrays, one array per record).

Decoded with the msgpack package (pyproject hf extra). ``records(path)`` yields
each record as a list; ``frame(path)`` returns a numpy float64 table (records x fields; non-numbers -> NaN). The CLI is for
working out the layout: ``--show`` prints records, ``--stats`` prints per-field type / min / median / max over a sample.
Read-only.

    python research/pm_factors/mp_read.py /work/crucible_data/pm_mp/20261119/SH_HS300_snap.mp --skip 200000 --show 3 --stats 50000
"""

from __future__ import annotations

import argparse
from collections import Counter
from collections.abc import Iterator
from pathlib import Path

import numpy as np


def records(path: Path) -> Iterator[list]:
    """Each record as a list; strings come back as str (latin-1), as before."""
    import msgpack
    import zstandard

    with Path(path).open("rb") as f:
        up = msgpack.Unpacker(zstandard.ZstdDecompressor().stream_reader(f), raw=True, strict_map_key=False,
                              max_buffer_size=2**31 - 1)
        for rec in up:
            yield [v.decode("latin-1") if isinstance(v, bytes) else v for v in rec]


def frame(path: Path, limit: int | None = None) -> np.ndarray:
    """Return records x fields as float64 (NaN for non-numbers / missing); width = the widest record seen."""
    rows = []
    for i, r in enumerate(records(path)):
        if limit is not None and i >= limit:
            break
        rows.append([float(v) if isinstance(v, (int, float)) and not isinstance(v, bool) else np.nan for v in r])
    w = max((len(r) for r in rows), default=0)
    out = np.full((len(rows), w), np.nan)
    for i, r in enumerate(rows):
        out[i, :len(r)] = r
    return out


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("path", type=Path)
    ap.add_argument("--skip", type=int, default=0)
    ap.add_argument("--show", type=int, default=3)
    ap.add_argument("--stats", type=int, default=0, help="records sampled for per-field stats (after --skip)")
    a = ap.parse_args()
    it = records(a.path)
    for _ in range(a.skip):
        next(it, None)
    sample, widths = [], Counter()
    for i, r in enumerate(it):
        if i < a.show:
            print(f"   rec {a.skip + i}: {r}")
        if i < a.stats:
            sample.append(r)
            widths[len(r)] += 1
        if i >= max(a.show, a.stats):
            break
    if sample:
        print(f"   {len(sample)} records sampled; widths {dict(widths)}")
        w = max(widths)
        for j in range(w):
            col = [r[j] for r in sample if len(r) > j]
            nums = np.array([float(v) for v in col if isinstance(v, (int, float)) and not isinstance(v, bool)])
            types = Counter(type(v).__name__ for v in col)
            if nums.size:
                print(f"   f{j:<2} {dict(types)}  min {nums.min():.10g}  med {np.median(nums):.10g}  max {nums.max():.10g}  distinct {len(np.unique(nums))}")
            else:
                print(f"   f{j:<2} {dict(types)}  e.g. {col[:3]}")
    print("[done]")


if __name__ == "__main__":
    main()
