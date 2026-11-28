# ZZHI (cte::TermZZHI): engine spec decoded from the runtime (in progress)

Sources: relay transcripts of 2026-11-29 (slot 7 0xe68f0, 81f50 book walk, 85bb0 stats). Open: the 81f50 callback (what x / w
each level contributes, which side feeds S1 / S2 / S3), the ctor bindings of the ZZVC fields and of [0x1b0 / 0x1b8 / 0x1c0].

## Config
Terms zzhi, zzhi2: lvlId (int; <= 0 = all levels), ptdata = hstats ZZVC samplerS (previous day, 236 bins, V = ab, cd, ef,
a, c, e, b, d, f). Stateless across records: everything is computed in slot 7.

## Slot 7
Seek ZZVC to t (last row with label <= t); read 8 fields f158 .. f190. Walk the first lvlId levels of each side of the
full-depth price book (81f50; its flag means "is ask"). Three stat objects S1 / S2 / S3 = int vectors (x, w), each giving a
weighted mean Σxw / Σw and a weighted median (the middle of the cumulative weight; the average of the two middle values when
Σw is even; int32 arithmetic). A = mean3, B = mean1, C = mean2, D = median3, E = median1, F = median2.

## Outputs, clipped to [-10, 10], 0 when the divisor is 0
a = A / f158, b = B / f160, c = C / f168, d = D / f180, e = E / f188, f = F / f190,
g = (A - f158) / [0x1b0], h = (B - f160) / [0x1b8], i = (C - f168) / [0x1c0],
j = (D - f180) / [0x1b0], k = (E - f188) / [0x1b8], l = (F - f190) / [0x1c0].
