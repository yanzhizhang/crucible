# evidence item 4 from the ring itself: ring day(s), per-index Wind id counts, suffix-less records (must be 0)
import sys, collections; sys.path.insert(0, '/work/crucible/research/engine')
import numpy as np
from lake_rings import MD_DTYPE
from wind_ids import stock_sid
raw = np.memmap(sys.argv[1], dtype=np.uint8, mode='r'); n = int(raw[64:72].view('<u8')[0])
r = raw[128:128 + n * MD_DTYPE.itemsize].view(MD_DTYPE)
iid = np.asarray(r['instrument_id']); days = collections.Counter(np.asarray(r['trading_day']).tolist())
s = iid.astype(str); nosuf = ~(np.char.endswith(s, '.SH') | np.char.endswith(s, '.SZ'))
sid = stock_sid(iid); u, c = np.unique(s[(sid < 0) & ~nosuf], return_counts=True)
idx = {str(k): int(v) for k, v in zip(u, c) if k.startswith(('399', '000300.SH', '000905.SH', '000852.SH', '000016.SH', '000001.SH'))}
print(f"4 suffix-less records {int(nosuf.sum())} (WARNING if > 0) | stocks {int((sid >= 0).sum())} ({len(np.unique(sid[sid >= 0]))} sids)")
print(f"4 rings: {n} MD records | ring day {dict((k.decode(), v) for k, v in days.items())} | expected {sys.argv[2]} | "
      f"stocks {int((sid >= 0).sum())} ({len(np.unique(sid[sid >= 0]))} sids) | indices {idx} | other non-stock ids {len(u) - len(idx)} | "
      f"suffix-less records {int(nosuf.sum())} (WARNING if > 0)")
