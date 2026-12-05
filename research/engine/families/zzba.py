"""zzba: 300 s averages, updated by snapshots and trades, of the snapshot price and of the day range (the snapshot's high / low widened by the trades)."""
from .base import PINNED, Family


class Zzba(Family):
    stem, status = "zzba", PINNED
    evidence = "state (1204 cuts vs PM replay dumps): zzba.p sum / wgt exact .997-1.000 from 09:31, zzba.r sum .99-.993 (1e-6 .997); column zzba open (lead: ratio p / r)"
    emas = {"zzba.p": ("both", 300, "snap_px"), "zzba.r": ("both", 300, "hl_mix")}
