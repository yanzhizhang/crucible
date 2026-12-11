# hstats table time axis and seek (shared by ZZWA, ZZAL, ZZDW, ZZHI, ZZTS, ZZFQ, ZZQO, ZZUC, ...) -- read 2026-12-03

LABEL -> TIME (0x16ddd0): each I label string is parsed with sscanf("%4d%2d%2d %2d:%2d:%2d.%6d") (exactly 7 fields, else throw),
tm fields adjusted (paddd K 1811d0: year - 1900, month - 1), t = (double) timegm(tm) + usec / 1e6 (K 176488) - 28800.0 (K 176b10).
So a label's wall-clock time (China, UTC+8) becomes a true epoch second (UTC).
SEEK 0x136170(table, t): row times vector [tab+0x80..0x88] (epoch doubles, ascending), cursor DWORD [tab+0x78], mode BYTE [tab+0x98].
Mode 0 (forward): while cursor + 1 < n and t >= times[cursor + 1]: cursor += 1 -- i.e. row = the LAST label with time <= t
(cursor never moves back); BYTE [tab+0x99] = (times[cursor] > t) (t before the first label). Mode != 0: separate branch (0x1361f0,
setbe / setle; not read).
CALLERS (16 sites) pass an EPOCH time: record-driven seeks pass rec+0x18 (local receive epoch; e.g. 0xd504d, 0x118653 movsd xmm0,
[rbp+0x18]); output-driven seeks pass slot 7's time argument (r14 / r15 / xmm2 at 0xe45dd, 0x1093cf, 0x12261a, 0x1366a3, ...).
Engine rule (research/engine/cpp/daytab.hpp `row_at`, settled by grade): t = the record's local time of day (or the output time),
labels read as China wall time. A START-labelled table (first label 09:30: ZZAL, ZZTS, ZZWA, ZZXC, ZZMS) takes the last label <= t,
as mode 0 above. An END-labelled table (first label after 09:30: ZZQI, ZZVC, ZZHL, ZZGW, ZZUG, ZZAC) takes the first label >= t;
which asm path gives that (the mode != 0 branch, or the caller) is not read.
(The per-call-site time choice of each family: read the movsd / movq feeding xmm0 before its call 0x136170.)

## Label strings and the date prefix (97, 2026-12-03)
(1) The .nc I labels are plain "HH:MM:SS" byte strings, no date (raw: b'09:30:00' .. b'14:55:00' (48 rows), b'09:31:00' .. (236),
    b'09:30:00' .. b'15:00:00' (241), b'15:00:00' (1)). ZZAC samplerR rec_epoch is a float epoch (dated D-1, e.g. 1796002500.0).
(2) The samplerS loader (0x153c80..0x153e33, twin at 0x154190..0x154263) BUILDS the parsed string: prefix + label + ".000000"
    (K 174a56 = ".000000", 7 chars, 0x153dce..0x153ddd) and passes it to the datetime parser 0x16ddd0 (timegm - 8 h). The prefix comes
    from an object at [rbp-0x330] read through 0x7ecd0 with a global context (0x261f40, 0x153d08..0x153d51), NOT from the file:
    by the format it is "YYYYMMDD " -- most likely the run date (cfg 'date', which the runbook sets to the replay day). The getter
    itself was not read. With prefix = replay day D, row times are epochs on day D and the forward seek returns the time-of-day row;
    no date rebase exists in 0x136170.
(3) A separate "HH:MM:SS" -> seconds-of-day parser exists (0x89fbe: substr / stoi, H*3600 + M*60 + S), with no direct callers;
    sod.py's HH:MM:SS parse is consistent with the files. Engine equivalence: compare tod(label) with the tod of the seek time
    (local, rec+0x18) on day D.
DATE-STRING ORIGIN (partial, 2026-12-03): ZZSO's ctor (0x116850) takes the date string as its 5th argument (r8 -> [rsp+0x10], later
passed as rdx to the ZZAC loader 0x7f400 and concatenated with " 09:35:00"). Its only caller is the registered factory invoker 0x117230,
which forwards its own 4th argument (rcx -> [rcx] / r8) unchanged; the invoker is reached through the term registry (indirect call),
so the value is supplied by the framework's create-term call (same signature for every term type). Not traced further: whether it
is cfg 'date' or the system date. The engine is unaffected as long as it equals the replay day (all matching is by time of day).
