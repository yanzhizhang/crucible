"""Bit-exact libstdc++ (g++ 15) replicas: seed_seq, mt19937_64, uniform_int/real distributions, shuffle, sample."""
import math
import struct

import numpy as np

M32 = 0xFFFFFFFF
M64 = 0xFFFFFFFFFFFFFFFF


class seed_seq:
    # stores each seed truncated to uint_least32_t like the C++ constructor
    def __init__(self, seeds=()):
        self.v = [int(x) & M32 for x in seeds]

    def size(self):
        return len(self.v)

    # libstdc++ seed_seq::generate into n uint32 values
    def generate(self, n):
        if n <= 0:
            return []
        b = [0x8B8B8B8B] * n
        s = len(self.v)
        t = 11 if n >= 623 else 7 if n >= 68 else 5 if n >= 39 else 3 if n >= 7 else (n - 1) // 2
        p = (n - t) // 2
        q = p + t
        m = max(s + 1, n)
        for k in range(m):
            kn, kp, kq = k % n, (k + p) % n, (k + q) % n
            a = b[kn] ^ b[kp] ^ b[(k + n - 1) % n]
            r1 = (1664525 * (a ^ (a >> 27))) & M32
            r2 = (r1 + (s if k == 0 else kn + self.v[k - 1] if k <= s else kn)) & M32
            b[kp] = (b[kp] + r1) & M32
            b[kq] = (b[kq] + r2) & M32
            b[kn] = r2
        for k in range(m, m + n):
            kn, kp, kq = k % n, (k + p) % n, (k + q) % n
            a = (b[kn] + b[kp] + b[(k + n - 1) % n]) & M32
            r3 = (1566083941 * (a ^ (a >> 27))) & M32
            r4 = (r3 - kn) & M32
            b[kp] ^= r3
            b[kq] ^= r4
            b[kn] = r4
        return b


class mt19937_64:
    n, m = 312, 156
    a = np.uint64(0xB5026F5AA96619E9)
    upper = np.uint64(0xFFFFFFFF80000000)
    lower = np.uint64(0x7FFFFFFF)
    min, max = 0, M64

    # seed is an int (default 5489) or a seed_seq
    def __init__(self, seed=5489):
        self.seed(seed)

    def seed(self, sd=5489):
        x = [0] * self.n
        if isinstance(sd, seed_seq):
            arr = sd.generate(self.n * 2)
            for i in range(self.n):
                x[i] = arr[2 * i] | (arr[2 * i + 1] << 32)
            if (x[0] & 0xFFFFFFFF80000000) == 0 and not any(x[1:]):
                x[0] = 1 << 63
        else:
            x[0] = int(sd) & M64
            for i in range(1, self.n):
                y = x[i - 1]
                x[i] = (6364136223846793005 * (y ^ (y >> 62)) + i) & M64
        self.x = np.array(x, dtype=np.uint64)
        self.out = []
        self.p = 0

    # twist the whole state, then temper all 312 outputs at once
    def _refill(self):
        x, n, m, up, lo, a = self.x, self.n, self.m, self.upper, self.lower, self.a
        one, zero = np.uint64(1), np.uint64(0)
        y = (x[: n - m] & up) | (x[1 : n - m + 1] & lo)
        x[: n - m] = x[m:] ^ (y >> one) ^ np.where(y & one, a, zero)
        y = (x[n - m : n - 1] & up) | (x[n - m + 1 :] & lo)
        x[n - m : n - 1] = x[: m - 1] ^ (y >> one) ^ np.where(y & one, a, zero)
        y = (x[n - 1] & up) | (x[0] & lo)
        x[n - 1] = x[m - 1] ^ (y >> one) ^ (a if int(y) & 1 else zero)
        z = x.copy()
        z ^= (z >> np.uint64(29)) & np.uint64(0x5555555555555555)
        z ^= (z << np.uint64(17)) & np.uint64(0x71D67FFFEDA60000)
        z ^= (z << np.uint64(37)) & np.uint64(0xFFF7EEE000000000)
        z ^= z >> np.uint64(43)
        self.out = z.tolist()
        self.p = 0

    def __call__(self):
        if self.p >= len(self.out):
            self._refill()
        v = self.out[self.p]
        self.p += 1
        return v

    def discard(self, k):
        for _ in range(k):
            self()


# libstdc++ Lemire nearly-divisionless downscale with a 128-bit product (64-bit engine)
def _nd64(g, rng):
    prod = g() * rng
    low = prod & M64
    if low < rng:
        thr = (-rng & M64) % rng
        while low < thr:
            prod = g() * rng
            low = prod & M64
    return prod >> 64


# full 64-bit range: raw draw + a, wrapped into the signed or unsigned result type
def _uniform_full(g, a):
    r = (a + g()) & M64
    return r - (1 << 64) if a < 0 and r >= (1 << 63) else r


# uniform_int_distribution<long|int|size_t>{a,b}(g) for a 64-bit engine (uctype is uint64 for all three)
def uniform_int(g, a, b):
    urange = (b - a) & M64
    if urange == M64:
        return _uniform_full(g, a)
    return a + _nd64(g, urange + 1)


# generate_canonical<double, 53>: one 64-bit draw / 2^64, clamped below 1
def generate_canonical(g):
    r = float(g()) / 18446744073709551616.0
    return r if r < 1.0 else math.nextafter(1.0, 0.0)


# uniform_real_distribution<double>{a,b}: canonical * (b - a) + a, two roundings, no fma
def uniform_real(g, a=0.0, b=1.0):
    return generate_canonical(g) * (float(b) - float(a)) + float(a)


def _two_ints(g, b0, b1):
    x = uniform_int(g, 0, b0 * b1 - 1)
    return x // b1, x % b1


# std::shuffle in place (libstdc++: two swaps per draw when n*n fits in the engine range)
def shuffle(g, v):
    n = len(v)
    if n == 0:
        return v
    if M64 // n >= n:
        i = 1
        if n % 2 == 0:
            j = uniform_int(g, 0, 1)
            v[i], v[j] = v[j], v[i]
            i += 1
        while i != n:
            sr = i + 1
            p0, p1 = _two_ints(g, sr, sr + 1)
            v[i], v[p0] = v[p0], v[i]
            i += 1
            v[i], v[p1] = v[p1], v[i]
            i += 1
        return v
    for i in range(1, n):
        j = uniform_int(g, 0, i)
        v[i], v[j] = v[j], v[i]
    return v


# std::sample over a forward range (selection sampling, keeps input order)
def sample(g, pop, k):
    pop = list(pop)
    out = []
    un = len(pop)
    if un == 0:
        return out
    k = min(k, un)
    f = 0
    if M64 // un >= un:
        while k != 0 and un >= 2:
            p0, p1 = _two_ints(g, un, un - 1)
            un -= 1
            if p0 < k:
                out.append(pop[f])
                k -= 1
            f += 1
            if k == 0:
                break
            un -= 1
            if p1 < k:
                out.append(pop[f])
                k -= 1
            f += 1
    while k != 0:
        un -= 1
        if uniform_int(g, 0, un) < k:
            out.append(pop[f])
            k -= 1
        f += 1
    return out


def _dbits(d):
    return struct.unpack("<Q", struct.pack("<d", d))[0]


# reference values from g++ 15.2 (libstdc++, -std=c++20 -O2) in WSL
def selftest():
    sq = seed_seq([20261204])
    assert sq.generate(2) == [2121411335, 1592343652]
    assert sq.generate(7) == [516881911, 811777249, 1891558732, 513922498, 96810149, 3807763829, 160538451]
    g = mt19937_64(sq)
    v = [g() for _ in range(1000)]
    assert v[:4] == [9814674881468586157, 3936571581844577379, 12588024860907216687, 7831765844805760119]
    assert v[999] == 14857558869196765797
    g = mt19937_64()
    assert g() == 14514284786278117030
    g.discard(9998)
    assert g() == 9981545732273789042  # C++ standard's 10000th-value check
    e = lambda k: mt19937_64(seed_seq([20261204, k]))
    assert [e(b)() for b in range(4)] == [2977054941160960439, 18293290383709275986, 4104581469364806499, 8114238152282649804]
    g = e(1)
    assert [uniform_int(g, 0, 99) for _ in range(4)] == [99, 92, 68, 89]
    g = e(9)
    assert [uniform_int(g, 0, 3 * 2**62 - 1) for _ in range(2)] == [13633571400741871474, 11908786281050410929]
    g = e(15)
    assert [uniform_int(g, -2**31, 2**31 - 1) for _ in range(4)] == [-1149114376, -1180065126, 959066712, 838440778]
    g = e(20)
    assert [_dbits(generate_canonical(g)) for _ in range(2)] == [0x3FEDD3776D47AE2B, 0x3FEABE22BB64A255]
    g = e(22)
    assert [_dbits(uniform_real(g, -3.5, 7.25)) for _ in range(2)] == [0x3FFB6218122C0AB8, 0x401845DF066F1780]
    assert shuffle(e(36), list(range(11))) == [4, 9, 2, 1, 3, 0, 6, 7, 8, 10, 5]
    assert sample(e(39), range(1000), 10) == [135, 163, 345, 375, 465, 484, 743, 874, 878, 935]
    return True


if __name__ == "__main__":
    print("selftest ok" if selftest() else "selftest failed")
