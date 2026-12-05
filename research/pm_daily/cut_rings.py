r"""Cut a day's two DataYes ring files at a local (receive) time: the copy holds the longest PREFIX of records whose
receive time is <= the cut, so PM's replay ends there and its dumpCp state is the state at that moment.

    python cut_rings.py <src rings dir> <out dir> <YYYYMMDD> <HHMMSS[.fff]>   (Asia/Shanghai wall clock)

Ring layout as research/engine/lake_rings.py writes it (the real rings share it): 128-byte header (total, mask, each,
type @0..0x18, tail = record count @64) + 2^k slots; descriptor (2 MiB, no _buffer suffix) = u64 176, 1, the _buffer's
absolute path @0x10, total / each / slots / type @0x90. The copy gets the smallest power-of-two capacity holding the prefix
and a descriptor naming the copy. Receive time: MD slot timestamp_s @16 * 1e9 + timestamp_ns @24; OT slot localtime @16
(epoch ns). A few records are out of receive order in the real rings: the prefix stops at the first record past the cut.
"""

from __future__ import annotations

import struct
import sys
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

import numpy as np

CHUNK = 1 << 30  # bytes copied per write


def cut_ns(day: str, hms: str) -> int:
    whole, _, frac = hms.partition(".")
    t = datetime.strptime(day + whole, "%Y%m%d%H%M%S").replace(tzinfo=ZoneInfo("Asia/Shanghai"))
    return int(t.timestamp()) * 1_000_000_000 + int((frac or "0").ljust(9, "0")[:9])


def recv_ns(slots: np.ndarray, md: bool) -> np.ndarray:
    a = slots[:, 16:24].copy().view("<u8")[:, 0].astype(np.int64)
    return a * 1_000_000_000 + slots[:, 24:32].copy().view("<i8")[:, 0] if md else a


def cut_one(src: Path, out: Path, name: str, t: int) -> tuple[int, int]:
    raw = np.memmap(src / f"{name}_buffer", dtype=np.uint8, mode="r")
    total, mask, each, type_id = struct.unpack("<4Q", bytes(raw[:32]))
    n = int(raw[64:72].view("<u8")[0])
    assert n <= mask + 1, (name, n, mask)  # one day, no wrap
    slots = raw[128 : 128 + n * each].reshape(n, each)
    ts = recv_ns(slots, each == 568)
    past = np.flatnonzero(ts > t)
    k = int(past[0]) if len(past) else n
    cap = 1 << max(1, int(np.ceil(np.log2(max(k, 2)))))
    tot = 128 + cap * each
    head = struct.pack("<4Q", tot, cap - 1, each, type_id) + b"\0" * 32 + struct.pack("<Q", k) + b"\0" * 56
    dst = out / f"{name}_buffer"
    with dst.open("wb") as f:
        f.write(head)
        body = raw[128 : 128 + k * each]
        for i in range(0, len(body), CHUNK):
            f.write(body[i : i + CHUNK].tobytes())
        f.truncate(tot)  # empty slots: sparse zeros
    desc = bytearray((src / name).read_bytes())
    p = str(dst.resolve()).encode()
    assert len(p) < 0x80
    desc[0x10:0x90] = p + bytes(0x80 - len(p))
    struct.pack_into("<4Q", desc, 0x90, tot, each, cap, type_id)
    (out / name).write_bytes(bytes(desc))
    last = int(ts[k - 1]) if k else 0
    return k, last


def main() -> None:
    src, out, day, hms = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4]
    out.mkdir(parents=True, exist_ok=True)
    t = cut_ns(day, hms)
    for name in ("datayes_shares", "datayes_shares_order_transaction"):
        k, last = cut_one(src, out, name, t)
        lt = datetime.fromtimestamp(last / 1e9, ZoneInfo("Asia/Shanghai")).strftime("%H:%M:%S.%f") if k else "-"
        print(f"{name}: {k} records, last receive {lt} (cut {hms})")


if __name__ == "__main__":
    main()
