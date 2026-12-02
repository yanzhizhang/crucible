# hstats table time axis and seek (shared by ZZWA, ZZAL, ZZDW, ZZHI, ZZTS, ZZFQ, ZZQO, ZZUC, ...) -- read 2026-12-03

LABEL -> TIME (0x16ddd0): each I label string is parsed with sscanf("%4d%2d%2d %2d:%2d:%2d.%6d") (exactly 7 fields, else throw),
tm fields adjusted (paddd K 1811d0: year - 1900, month - 1), t = (double) timegm(tm) + usec / 1e6 (K 176488) - 28800.0 (K 176b10).
So a label's wall-clock time (China, UTC+8) becomes a true epoch second (UTC).
SEEK 0x136170(table, t): row times vector [tab+0x80..0x88] (epoch doubles, ascending), cursor DWORD [tab+0x78], mode BYTE [tab+0x98].
Mode 0 (forward): while cursor + 1 < n and t >= times[cursor + 1]: cursor += 1 -- i.e. row = the LAST label with time <= t
(cursor never moves back); BYTE [tab+0x99] = (times[cursor] > t) (t before the first label). Mode != 0: separate branch (0x1361f0,
setbe / setle; not needed so far).
CALLERS (16 sites) pass an EPOCH time: record-driven seeks pass rec+0x18 (local receive epoch; e.g. 0xd504d, 0x118653 movsd xmm0,
[rbp+0x18]); output-driven seeks pass slot 7's time argument (r14 / r15 / xmm2 at 0xe45dd, 0x1093cf, 0x12261a, 0x1366a3, ...).
Engine rule: table row = last label with epoch(label) <= t, t = the record's local epoch (or the output time), labels read as China
wall time. (The per-call-site time choice of each family: read the movsd / movq feeding xmm0 before its call 0x136170.)
