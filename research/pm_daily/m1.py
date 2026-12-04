# M1: lake-built 000300.SH (tickaudit reader scales via lake_rings.index_md) vs the raw 1203 ring's 000300.SH at matching
# exchange times; 399300.SZ as the control (SZ scales already trusted). Ratios lake / raw should be 1.
import sys, argparse; sys.path.insert(0, '/work/crucible/research/engine')
import numpy as np, pandas as pd, duckdb
import lake_rings as LR
from lake_rings import MD_DTYPE
a = argparse.Namespace(index='000300.SH,399300.SZ', lake=LR.L.LAKE if hasattr(LR, 'L') else None, date=20261203, snap_source='datayes', exchange_sh='', exchange_sz='')
from pathlib import Path; a.lake = Path('/work/tickaudit_lake')
_, lk = LR.index_md(duckdb.connect(), a, b'20261203')
raw = np.memmap('/work/pmrun/20261203/rings/datayes_shares_buffer', dtype=np.uint8, mode='r'); n = int(raw[64:72].view('<u8')[0])
rr = raw[128:128 + n * MD_DTYPE.itemsize].view(MD_DTYPE)
F = ['exchange_time', 'last_price', 'volume', 'amount', 'highest_price', 'pre_close_price']
for w in ('000300.SH', '399300.SZ'):
    sel = np.asarray(rr['instrument_id']) == w.encode(); R_ = pd.DataFrame({f: np.asarray(rr[f][sel]) for f in F})
    sl = np.asarray(lk['instrument_id']) == w.encode(); K = pd.DataFrame({f: np.asarray(lk[f][sl]) for f in F})
    m = K.drop_duplicates('exchange_time', keep='last').merge(R_.drop_duplicates('exchange_time', keep='last'), on='exchange_time', suffixes=('_lake', '_raw'))
    print(f'{w}: raw recs {sel.sum()} lake recs {sl.sum()} matched exchange times {len(m)}')
    for f in F[1:]:
        x, y = m[f + '_lake'].to_numpy(float), m[f + '_raw'].to_numpy(float); ok = (y != 0) & np.isfinite(x) & np.isfinite(y)
        q = x[ok] / y[ok]
        print(f'  {f:16s} lake/raw n {ok.sum():5d}  median {np.median(q) if len(q) else np.nan:.9g}  min {q.min() if len(q) else np.nan:.9g}  max {q.max() if len(q) else np.nan:.9g}')
    print(m.iloc[np.linspace(0, len(m) - 1, 5).astype(int)][['exchange_time', 'last_price_lake', 'last_price_raw', 'volume_lake', 'volume_raw', 'amount_lake', 'amount_raw']].to_string(index=False, float_format=lambda v: f'{v:.10g}'))
