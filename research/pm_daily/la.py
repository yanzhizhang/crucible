# layer-1 gate: exec replay alpha (our lake) vs 224 live alpha (QD production), joined on (sid, rint(src_epoch * 1e5))
import sys, glob
from pathlib import Path
import numpy as np, polars as pl
D = sys.argv[1]; R = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(f'/work/pmrun/dc/{D}')
lv = sorted(glob.glob(f'/work/crucible_data/from224/{D}/**/*alpha*.parquet', recursive=True))
rp = R / 'exec' / 'alpha.parquet'
if not lv or not rp.exists(): print(f'LA {D} missing live {len(lv)} replay {rp.exists()}'); sys.exit()
a, b = pl.read_parquet(rp), pl.read_parquet(lv[0])
if '-v' in sys.argv: print('LA schema replay', dict(a.schema), '| live', lv[0].split('from224/')[1], dict(b.schema))
tc = next(c for c in ('src_epoch', 'epoch', 'ts', 'time') if c in a.columns and c in b.columns)
vc = next(c for c in ('alpha', 'pred', 'value', 'signal') if c in a.columns and c in b.columns)
def prep(x): return x.select(pl.col('sid').cast(pl.Int64), (pl.col(tc).cast(pl.Float64) * 1e5).round().cast(pl.Int64).alias('k'), pl.col(tc).cast(pl.Float64).alias('t'), pl.col(vc).cast(pl.Float64).alias('v'))
a, b = prep(a), prep(b)
j = a.join(b, on=['sid', 'k'], how='inner', suffix='_l')
d = (j['v'] - j['v_l']).abs().to_numpy(); ok = np.isfinite(d)
ps = j.group_by('sid').agg(pl.corr('v', 'v_l', method='spearman').alias('r'))['r'].drop_nans().drop_nulls()
pm = j.group_by('k').agg(pl.len().alias('n'), pl.corr('v', 'v_l', method='spearman').alias('r')).filter(pl.col('n') >= 30)['r'].drop_nans().drop_nulls()
print(f'LA {D} rows replay {a.height} live {b.height} joined {j.height} (replay {j.height / a.height:.4f} live {j.height / b.height:.4f}) | exact {np.mean(d[ok] == 0):.4f} '
      f'|d| max {d[ok].max():.3g} p99 {np.quantile(d[ok], .99):.3g} p50 {np.quantile(d[ok], .5):.3g} | pearson {np.corrcoef(j["v"].to_numpy()[ok], j["v_l"].to_numpy()[ok])[0, 1]:.5f} '
      f'| spearman per stock-day p50 {ps.median():.4f} p05 {ps.quantile(.05):.4f} | per mark p50 {pm.median():.4f}')
if '-v' in sys.argv:
    x = j.with_columns(((pl.col('v') - pl.col('v_l')).abs()).alias('d')).filter(pl.col('d') > 0).sort('t')
    x = x.with_columns(pl.from_epoch((pl.col('t') * 1e6).cast(pl.Int64), 'us').dt.convert_time_zone('Asia/Shanghai').dt.time().alias('tod'))
    print(f'LA {D} first differing rows by time of day (of {x.height}):'); print(x.select('tod', 'sid', 'v', 'v_l', 'd').head(12))
    h = x.group_by(pl.col('tod').dt.hour()).agg(pl.len()).sort('tod'); print('LA differing rows per hour', dict(zip(h['tod'].to_list(), h['len'].to_list())))
