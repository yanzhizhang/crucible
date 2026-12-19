"""Backs: SZ offset. Raw MD ring records (lake_rings layout) of a few instruments after a time of day: local stamp, exchange
time, last / bid1 / ask1 / high / low / volume, to see which late snapshots exist in what PM was fed.
usage: ringlate.py <datayes_shares_buffer> <after hhmmss> <inst,inst,...>"""
import sys, numpy as np
sys.path.insert(0, "/work/crucible/research/engine"); from lake_rings import MD_DTYPE
raw = np.memmap(sys.argv[1], np.uint8, "r"); n = int(np.frombuffer(bytes(raw[64:72]), np.uint64)[0])
r = np.frombuffer(raw[128:128 + n * MD_DTYPE.itemsize], MD_DTYPE)
after = int(sys.argv[2])
for inst in sys.argv[3].split(","):
    x = r[r["instrument_id"] == inst.encode()]
    tod = ((x["timestamp_s"] + 8 * 3600) % 86400)
    hh = tod // 3600 * 10000 + tod // 60 % 60 * 100 + tod % 60
    y = x[hh >= after]; y = y[hh[hh >= after] <= (int(sys.argv[5]) if len(sys.argv) > 5 else 240000)]
    print(f"{inst}: {len(x)} records, {len(y)} at/after {after}")
    for q in y[:int(sys.argv[4]) if len(sys.argv) > 4 else 25]:
        t = (int(q["timestamp_s"]) + 8 * 3600) % 86400
        print(f"  local {t // 3600:02d}:{t // 60 % 60:02d}:{t % 60:02d}.{int(q['timestamp_ns']) // 1000000:03d} exch {int(q['exchange_time'])} last {q['last_price']:.2f} "
              f"b1 {q['bid_price'][0]:.2f} a1 {q['ask_price'][0]:.2f} hi {q['highest_price']:.2f} lo {q['lowest_price']:.2f} vol {q['volume']:.0f}")
