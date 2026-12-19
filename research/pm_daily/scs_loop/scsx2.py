"""Backs: docs/specs/SCS_SOURCE.md. SCSX: is SCS's book (23 /data/share/scs/book/<D>/{SH,SZ}_HS300_snap.gz) literally our XTP->TDF export
(23 /data/share/datayes_2_tdf/xtp/<WindCode>/0/<D>.zip)? Row by row per symbol: (a) row count, (b) OurEpoch vs floor(LocalTime to ms),
(c) level sizes vs TDF vol x 10000, (d) last / cum vol / cum amount / prices. usage: scsx2.py <D> <dir with book/ and tdf_xtp/>"""
import sys, io, zipfile, datetime as dt, numpy as np, polars as pl
D, B = sys.argv[1], sys.argv[2]
TDF = ["LocalTime", "WindCode", "Code", "ActionDay", "Time", "Match", "z1", "z2", "NumTrades", "IOPV", "z3", "z4", "Volume", "Turnover", "High", "Low", "Open", "PreClose"] + \
      [f"AskPrice{i}" for i in range(1, 11)] + [f"AskVol{i}" for i in range(1, 11)] + [f"BidPrice{i}" for i in range(1, 11)] + [f"BidVol{i}" for i in range(1, 11)] + \
      ["WAvgAsk", "WAvgBid", "TotalAskVol", "TotalBidVol", "HighLimited", "LowLimited", "Vendor"]
book = {}
for ex in ("SH", "SZ"):
    book[ex] = pl.read_csv(f"{B}/book/{D}/{ex}_HS300_snap.gz", infer_schema_length=0)
    print(ex, "SCS book rows", book[ex].height, "cols", book[ex].width)
CST = dt.timezone(dt.timedelta(hours=8))
def lt_ms(s):  # 20261207-09:01:00.161598811 -> epoch ms floor
    d, t = s.split("-"); hms, _, frac = t.partition("."); frac = (frac + "000")[:3]
    x = dt.datetime.strptime(d + hms, "%Y%m%d%H:%M:%S").replace(tzinfo=CST)
    return int(x.timestamp()) * 1000 + int(frac)
for w in ("000001.SZ", "000002.SZ", "000333.SZ", "600000.SH", "600519.SH", "601318.SH"):
    code, ex = w.split("."); sid = int(code)
    raw = zipfile.ZipFile(f"{B}/tdf_xtp/{w}/0/{D}.zip"); raw = raw.read(raw.namelist()[0]).decode()
    t = pl.read_csv(io.StringIO(raw), has_header=True, new_columns=TDF, infer_schema_length=0)
    s = book[ex].filter(pl.col("Sid").cast(pl.Int64) == sid)
    print(f"== {w}: SCS rows {s.height}, TDF sub0 rows {t.height}  (a) {'EQUAL' if s.height == t.height else 'DIFF'}")
    n = min(s.height, t.height)
    our = (s["OurEpoch"].cast(pl.Float64) * 1000).round().cast(pl.Int64).to_numpy()[:n]
    ltm = np.array([lt_ms(x) for x in t["LocalTime"].to_list()[:n]])
    checks = {"b OurEpoch_ms==floor(LocalTime)": our == ltm}
    f = lambda df, c: df[c].cast(pl.Float64).to_numpy()[:n]
    for side, sc, tc in (("Ask", "AskSize", "AskVol"), ("Bid", "BidSize", "BidVol")):
        ok = np.ones(n, bool)
        for i in range(1, 11): ok &= np.isclose(f(s, f"{sc}{i}"), np.round(f(t, f"{tc}{i}") * 10000), rtol=0, atol=0.5)
        checks[f"c {sc}k==round({tc}k*1e4)"] = ok
        okp = np.ones(n, bool)
        for i in range(1, 11): okp &= np.isclose(f(s, f"{side}Price{i}"), f(t, f"{side}Price{i}"), rtol=0, atol=5e-5)
        checks[f"d {side}Price"] = okp
    for sc, tc in (("LastPrice", "Match"), ("CumVol", "Volume"), ("CumTo", "Turnover"), ("CumNumTrade", "NumTrades"), ("OpenPrice", "Open"), ("HighPrice", "High"), ("LowPrice", "Low"), ("PrevClose", "PreClose")):
        checks[f"d {sc}=={tc}"] = np.isclose(f(s, sc), f(t, tc), rtol=0, atol=5e-5)
    for k, v in checks.items():
        bad = np.nonzero(~v)[0]
        print(f"  {k}: {v.mean():.4f}" + (f"  first bad row {bad[0]}" if len(bad) else ""))
        if len(bad) and k.startswith(("b", "d LastPrice", "d CumVol", "c AskSize")):
            i = bad[0]; cs = [c for c in ("OurEpoch", "SrcEpoch", "CumVol", "CumTo", "LastPrice", "AskSize1", "AskPrice1") if c in s.columns]
            print("    SCS", {c: s[c][i] for c in cs}); print("    TDF", {c: t[c][i] for c in ("LocalTime", "Time", "Volume", "Turnover", "Match", "AskVol1", "AskPrice1")})
