r"""pmtrace binary -> parquet (one row per record). python pmtrace_read.py <trace.bin> <out.parquet>

Columns: id (probe index), is_ret, tid, ret (return address), rdi rsi rdx rcx rbx rbp r12 r13 r14 r15 rsp rax (u64),
x0..x3 (xmm low lanes, f64), a0..a11 / b0..b11 (the two 12-qword memory blocks, u64; view as f64 with
pl.col(..).reinterpret or numpy .view). Layout: research/pm_daily/pmtrace.c.
"""

from __future__ import annotations

import sys

import numpy as np
import polars as pl

GP = ["rdi", "rsi", "rdx", "rcx", "rbx", "rbp", "r12", "r13", "r14", "r15"]
DT = np.dtype(
    [("id", "<u4"), ("tid", "<u4"), ("ret", "<u8")]
    + [(g, "<u8") for g in GP]
    + [("rsp", "<u8"), ("rax", "<u8")]
    + [(f"x{i}", "<f8") for i in range(4)]
    + [(f"a{i}", "<u8") for i in range(12)]
    + [(f"b{i}", "<u8") for i in range(12)]
)
assert DT.itemsize == 336


def read(path: str) -> pl.DataFrame:
    raw = np.fromfile(path, dtype=DT)
    cols = {n: raw[n] for n in DT.names}
    df = pl.DataFrame(cols)
    return df.with_columns((pl.col("id") >= 0x100).alias("is_ret"), (pl.col("id") & 0xFF).alias("id"))


if __name__ == "__main__":
    d = read(sys.argv[1])
    d.write_parquet(sys.argv[2])
    print(f"pmtrace_read: {d.height} records -> {sys.argv[2]}; by probe: "
          + " ".join(f"{i}{'r' if r else 'e'}:{n}" for i, r, n in d.group_by(["id", "is_ret"]).len().sort(["id", "is_ret"]).iter_rows()))
