r"""pmtrace binary -> parquet (one row per record). python pmtrace_read.py <trace.bin> <out.parquet> [nb]

Columns: id (probe index), is_ret, tid, ret (return address), rdi rsi rdx rcx rbx rbp r12 r13 r14 r15 rsp rax (u64),
x0..x3 (xmm low lanes, f64), a0.. / b0.. (the two nb-qword memory blocks, u64; nb = 24, 12 for traces before blocks grew; view as f64 with
pl.col(..).reinterpret or numpy .view). Layout: research/pm_daily/pmtrace.c.
"""

from __future__ import annotations

import sys

import numpy as np
import polars as pl

GP = ["rdi", "rsi", "rdx", "rcx", "rbx", "rbp", "r12", "r13", "r14", "r15"]


def dtype(nb: int = 24) -> np.dtype:
    return np.dtype(
        [("id", "<u4"), ("tid", "<u4"), ("ret", "<u8")]
        + [(g, "<u8") for g in GP]
        + [("rsp", "<u8"), ("rax", "<u8")]
        + [(f"x{i}", "<f8") for i in range(4)]
        + [(f"a{i}", "<u8") for i in range(nb)]
        + [(f"b{i}", "<u8") for i in range(nb)]
    )


assert dtype(12).itemsize == 336 and dtype(24).itemsize == 528


def read(path: str, nb: int = 24) -> pl.DataFrame:
    dt = dtype(nb)
    raw = np.fromfile(path, dtype=dt)
    cols = {n: raw[n] for n in dt.names}
    df = pl.DataFrame(cols)
    return df.with_columns((pl.col("id") >= 0x100).alias("is_ret"), (pl.col("id") & 0xFF).alias("id"))


if __name__ == "__main__":
    d = read(sys.argv[1], int(sys.argv[3]) if len(sys.argv) > 3 else 24)
    d.write_parquet(sys.argv[2])
    print(f"pmtrace_read: {d.height} records -> {sys.argv[2]}; by probe: "
          + " ".join(f"{i}{'r' if r else 'e'}:{n}" for i, r, n in d.group_by(["id", "is_ret"]).len().sort(["id", "is_ret"]).iter_rows()))
