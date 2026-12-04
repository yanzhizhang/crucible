# ZZFE (cte::TermZZFE)

Status: complete. Grade (zzfe0): zzfe exact .99991 / .99988, zzfe2 .99983 / .99974 (1202 / 1203), pearson .999999.
Source: slot 5 0xdad90, slot 7 0xdbb60. Terms zzfe, zzfe2 (one output each; window lengths differ).

## Slot 5 (snapshot; session windows)
P = mid of the best levels (valid side alone if the other is missing; K-guarded). The stock's first snapshot pushes r = 0
(previous P starts at P): 1203 sid 333, PM's -t is 1/sqrt 2 and 2/sqrt 3 on the first two rows after the open = rings {0, x}
and {0, x, x}. Then, with [0x138] = previous P:
r = P / [0x138] - 1 (snapshot return); if r is finite and |r| < DBL_MAX: push r into a ring of length N = DWORD [0x100]
(buffer [0x108], cursor [0x120], fill [0x124]) keeping running sum r = [0x128] and sum r^2 = [0x130] (old value
subtracted). [0x138] = P.

## Slot 7 (one output)
Zero before the open. n = fill.
mean = sum r / n; var = (sum r^2 - n * mean^2) / (n - 1) (requires n > 1, else NaN); sd = sqrt(var) (libm sqrt for
negatives).
out = -(mean / sd) (sign flipped with the 17aa30 sign mask); if mean / sd is NaN or |.| > DBL_MAX: out = -0.0 (K 17aa30).
Reading: negative t-statistic of the last N snapshot mid returns (a short-horizon reversal signal).

## Open
1. cfg key behind N for zzfe / zzfe2.
