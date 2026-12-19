"""Backs: RUN_S.md Check gate (RS B). Per day: SEND count, and dt = SEND.cmd_ts - last SIG.handle_ts of the same symbol,
bucketed (alpha-triggered vs md-only decisions). stdin: '<day>\t<line>' of trk SIG / SEND lines, time-ordered per day."""
import re, sys, collections as C
KV = re.compile(r"(\w+)=('[^']*'|\S+)"); B = [1e6, 5e6, 20e6, 50e6, 200e6, 1e9, 1e19]
last = {}; cnt = C.defaultdict(C.Counter); nsig = C.Counter(); keys = {}; cur = None
for ln in sys.stdin:
    d, s = ln.split("\t", 1); m = re.search(r"\btrk (SIG|SEND) (.*)$", s)
    if not m: continue
    if d != cur: last = {}; cur = d
    kv = dict(KV.findall(m.group(2))); keys.setdefault(m.group(1), list(kv))
    sym = re.sub(r"\D", "", kv.get("symbol", "").strip("'"))[:6]; sym = int(sym) if sym else -1
    if m.group(1) == "SIG":
        nsig[d] += 1; t = kv.get("handle_ts") or kv.get("recv_ts"); last[sym] = int(t) if t else None
    else:
        t = kv.get("cmd_ts"); lt = last.get(sym)
        if not t or lt is None: cnt[d]["nosig"] += 1; continue
        dt = int(t) - lt; cnt[d]["neg" if dt < 0 else next(f"<{b/1e6:g}ms" for b in B if dt < b)] += 1
print("keys", keys)
for d in sorted(cnt):
    c = cnt[d]; n = sum(c.values()); print(d, "SIG", nsig[d], "SEND", n, {k: f"{v} ({v/n:.0%})" for k, v in sorted(c.items(), key=lambda x: (len(x[0]), x[0]))})
