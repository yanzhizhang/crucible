"""Decode what PM sent to chrono in a sandboxed replay (pm_sandbox.sh -> chrono_sink.py -> <run>/chrono_sink.bin).

    python research/pm_daily/chrono_frames.py <run dir> [--out <parquet>]

The sink stores each recv chunk as (int64 ns since sink start, int32 connection id, int32 length, bytes). Chunks are joined
per connection into the TCP byte stream, which is chrono_wire frames (sht-demo sdk/chrono_wire/wire.hpp, restated here with
the same offsets so this file stands alone on 97):

    frame_header (16 B, packed, little-endian): magic u32 'CHRN' = 0x4E524843 | type u16 (1 signal, 4 heartbeat) |
        version u16 | body_len u32 (multiple of 8, <= 4096) | body_crc32c u32 (0 = not computed)
    signal_v1 (64 B): ts_ns i64 | symbol char[16] NUL-padded | px f64 | vol f64 (signed: sign = side) | prediction f64 |
        confidence f64 | reserved char[8] (sender must zero it)

Raises on a bad magic or an implausible body_len (a desynced stream must not decode into plausible rows). Writes one row per
frame: conn, recv_ns (of the chunk that completed the frame), type, version, body_len, crc_field, crc_ok, and for signals
ts_ns, symbol, px, vol, prediction, confidence, reserved_zero.
"""

from __future__ import annotations

import argparse
import struct
from collections import defaultdict
from pathlib import Path

import polars as pl

MAGIC = 0x4E524843
HDR = struct.Struct("<IHHII")
SIG = struct.Struct("<q16sdddd8s")
REC = struct.Struct("<qii")
MAX_BODY = 4096
T_SIGNAL, T_HEARTBEAT = 1, 4
assert HDR.size == 16 and SIG.size == 64 and REC.size == 16


def _crc_table() -> list[int]:
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ (0x82F63B78 if c & 1 else 0)
        t.append(c)
    return t


_T = _crc_table()


def crc32c(b: bytes) -> int:
    c = 0xFFFFFFFF
    for x in b:
        c = (c >> 8) ^ _T[(c ^ x) & 0xFF]
    return c ^ 0xFFFFFFFF


assert crc32c(b"123456789") == 0xE3069283  # the CRC-32C check value


def read_chunks(path: Path) -> dict[int, list[tuple[int, bytes]]]:
    """connection id -> [(recv ns, bytes)] in arrival order."""
    raw = path.read_bytes()
    out: dict[int, list[tuple[int, bytes]]] = defaultdict(list)
    o = 0
    while o < len(raw):
        if o + REC.size > len(raw):
            raise ValueError(f"{path}: truncated chunk header at {o}")
        ns, cid, n = REC.unpack_from(raw, o)
        o += REC.size
        if o + n > len(raw):
            raise ValueError(f"{path}: truncated chunk body at {o} (conn {cid}, {n} B)")
        out[cid].append((ns, raw[o:o + n]))
        o += n
    return out


def frames(cid: int, chunks: list[tuple[int, bytes]]) -> list[dict]:
    buf, rows, at = b"", [], 0  # at = stream offset of buf[0], for error messages
    for ns, b in chunks:
        buf += b
        while len(buf) >= HDR.size:
            magic, typ, ver, blen, crc = HDR.unpack_from(buf, 0)
            if magic != MAGIC:
                raise ValueError(f"conn {cid}: bad magic {magic:#x} at stream offset {at} (desync)")
            if blen > MAX_BODY or blen % 8:
                raise ValueError(f"conn {cid}: implausible body_len {blen} at stream offset {at}")
            if len(buf) < HDR.size + blen:
                break
            body = buf[HDR.size:HDR.size + blen]
            r = {"conn": cid, "recv_ns": ns, "type": typ, "version": ver, "body_len": blen, "crc_field": crc,
                 "crc_ok": crc == 0 or crc == crc32c(body)}
            if typ == T_SIGNAL and blen >= SIG.size:
                ts, sym, px, vol, pred, conf, res = SIG.unpack_from(body, 0)
                r.update(ts_ns=ts, symbol=sym.split(b"\0", 1)[0].decode("ascii", "replace"), px=px, vol=vol,
                         prediction=pred, confidence=conf, reserved_zero=res == b"\0" * 8)
            rows.append(r)
            buf = buf[HDR.size + blen:]
            at += HDR.size + blen
    if buf:
        rows.append({"conn": cid, "recv_ns": chunks[-1][0], "type": -1, "version": 0, "body_len": len(buf), "crc_field": 0,
                     "crc_ok": False})  # a partial frame left when the connection closed
    return rows


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("run", type=Path)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    src = a.run / "chrono_sink.bin"
    rows = [r for cid, ch in sorted(read_chunks(src).items()) for r in frames(cid, ch)]
    df = pl.DataFrame(rows, infer_schema_length=None)
    out = a.out or a.run / "chrono_frames.parquet"
    df.write_parquet(out)
    print(f"{src}: {df.height} frames over {df['conn'].n_unique() if df.height else 0} connection(s) -> {out}")
    if not df.height:
        return
    print(df.group_by("type", "version").agg(pl.len().alias("n"), pl.col("crc_ok").all().alias("crc_all_ok"),
                                              (pl.col("crc_field") == 0).sum().alias("crc_zero")).sort("type"))
    s = df.filter(pl.col("type") == T_SIGNAL)
    if s.height:
        print(f"signals: {s.height}, symbols {s['symbol'].n_unique()}, reserved all zero: {s['reserved_zero'].all()}, "
              f"vol > 0: {(s['vol'] > 0).sum()}, vol < 0: {(s['vol'] < 0).sum()}, vol == 0: {(s['vol'] == 0).sum()}")
        print(s.select(pl.col("ts_ns", "px", "vol", "prediction", "confidence")).describe())


if __name__ == "__main__":
    main()
