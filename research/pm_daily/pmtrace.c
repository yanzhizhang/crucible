// pmtrace: run a command under ptrace with silent int3 probes in one shared library, log registers + memory per hit,
// continue. Modes 'e' / 'r' need an instruction pmtrace can emulate: a function entry (push r12..r15 / rbx / rbp,
// ucomisd xmm1,xmm1) or a call site (call rel32; the registers are the callee's arguments); the original byte is never
// restored. Mode 's' takes any instruction: the byte is restored, the thread single-steps it, the record holds the state
// AFTER it (a load's destination, a store's memory), the int3 goes back; another thread passing meanwhile is not seen.
// Return probes ('r') swap the return address for a trampoline: an int3 written into dead bytes of the library (e.g.
// alignment padding after a jmp); the function returns there, the return record is logged, rip = the real address.
//
//   pmtrace <out.bin> <lib substring> <trampoline off> <off:e|r|s:BLKA:BLKB>... -- <command...>
//   BLK = reg+off (reg: rdi rsi rdx rcx rbx rbp r12 r13 r14 r15 rsp rax r8 r9 r10 r11), 'xmm' (xmm4..xmm15 low lanes)
//   or '-': 24 qwords read from reg + off at the hit.
//
// Record (528 bytes, little endian): u32 id (probe index; | 0x100 = return), u32 tid, u64 ret (return address at
// entry; the real one on a return record), u64 rdi rsi rdx rcx rbx rbp r12 r13 r14 r15, u64 rsp, u64 rax,
// f64 xmm0..xmm3 (low lanes), u64 blkA[24], u64 blkB[24]. On a return record, BLK registers are the entry's values.
// env PMTRACE_SECS = stop after that many seconds. research/pm_daily/pmtrace_read.py turns it into parquet. Build: gcc -O2 -o pmtrace pmtrace.c
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#define NB 24
#define MAXP 32
#define MAXT 4096
#define DEPTH 256

typedef struct {
    uint32_t id, tid;
    uint64_t ret, gp[10], rsp, rax;
    double xmm[4];
    uint64_t a[NB], b[NB];
} rec_t;

enum { K_PUSH, K_UCOMI11, K_CALL, K_STEP };
typedef struct {
    uint64_t off, addr;
    int ret, step, kind, pushreg, ilen, ra, rb;
    uint8_t orig;
    int32_t rel;  // K_CALL: call rel32 displacement
    int64_t oa, ob;
    uint64_t hits, rets;
} probe_t;
typedef struct {
    uint64_t ret, rsp, regs[16];
    int p;
} frame_t;
typedef struct {
    pid_t tid;
    int seen, n;
    frame_t f[DEPTH];
} thr_t;

static probe_t P[MAXP];
static int np;
static thr_t *T;
static int memfd = -1;
static FILE *out;
static volatile sig_atomic_t stop_flag;  // 1 = requested, 2 = SIGTERM sent to PM
static uint64_t base, tramp_off, tramp;
static const char *LIB;
static const char *RN[16] = {"rdi", "rsi", "rdx", "rcx", "rbx", "rbp", "r12", "r13", "r14", "r15", "rsp", "rax", "r8", "r9", "r10", "r11"};
#define RXMM 100

static void die(const char *m) {
    fprintf(stderr, "pmtrace: %s (errno %d %s)\n", m, errno, strerror(errno));
    if (out) fflush(out);
    exit(2);
}
static void regs11(const struct user_regs_struct *r, uint64_t *g) {
    g[0] = r->rdi; g[1] = r->rsi; g[2] = r->rdx; g[3] = r->rcx; g[4] = r->rbx; g[5] = r->rbp;
    g[6] = r->r12; g[7] = r->r13; g[8] = r->r14; g[9] = r->r15; g[10] = r->rsp;
    g[11] = r->rax; g[12] = r->r8; g[13] = r->r9; g[14] = r->r10; g[15] = r->r11;
}
static int regidx(const char *s, size_t n) {
    for (int i = 0; i < 16; ++i)
        if (strlen(RN[i]) == n && !strncmp(RN[i], s, n)) return i;
    return -2;
}
static void parse_blk(const char *s, int *r, int64_t *o) {
    if (!strcmp(s, "-")) { *r = -1; *o = 0; return; }
    if (!strcmp(s, "xmm")) { *r = RXMM; *o = 0; return; }
    const char *p = strchr(s, '+');
    if (!p) { fprintf(stderr, "pmtrace: bad block %s\n", s); exit(2); }
    *r = regidx(s, (size_t)(p - s));
    if (*r < 0) { fprintf(stderr, "pmtrace: bad register in %s\n", s); exit(2); }
    *o = strtoll(p + 1, NULL, 0);
}
static thr_t *thr(pid_t tid) {
    unsigned h = (unsigned)tid % MAXT;
    for (unsigned k = 0; k < MAXT; ++k, h = (h + 1) % MAXT) {
        if (T[h].tid == tid) return &T[h];
        if (T[h].tid == 0) { T[h].tid = tid; return &T[h]; }
    }
    die("thread table full");
    return NULL;
}
static uint64_t rd64(uint64_t a) {
    uint64_t v;
    if (pread(memfd, &v, 8, (off_t)a) != 8) die("read tracee memory");
    return v;
}
static void wr64(uint64_t a, uint64_t v) {
    if (pwrite(memfd, &v, 8, (off_t)a) != 8) die("write tracee memory");
}
static void blk(const uint64_t *g, const struct user_fpregs_struct *fp, int r, int64_t o, uint64_t *dst) {
    memset(dst, 0, NB * 8);
    if (r < 0) return;
    if (r == RXMM) {
        for (int k = 0; k < 12; ++k) memcpy(&dst[k], &fp->xmm_space[4 * (4 + k)], 8);
        return;
    }
    if (pread(memfd, dst, NB * 8, (off_t)(g[r] + o)) != NB * 8) memset(dst, 0xff, NB * 8);  // unreadable -> all ones
}

static int try_insert(pid_t pid) {
    char fn[64], line[512];
    snprintf(fn, sizeof fn, "/proc/%d/maps", pid);
    FILE *f = fopen(fn, "r");
    if (!f) return 0;
    uint64_t lo = 0, offs = 0;
    int found = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned long s, e, o;
        char perm[8];
        if (strstr(line, LIB) && sscanf(line, "%lx-%lx %7s %lx", &s, &e, perm, &o) == 4 && perm[2] == 'x') {
            lo = s; offs = o; found = 1;
            break;
        }
    }
    fclose(f);
    if (!found) return 0;
    base = lo - offs;
    snprintf(fn, sizeof fn, "/proc/%d/mem", pid);
    memfd = open(fn, O_RDWR);
    if (memfd < 0) die("open /proc/pid/mem");
    for (int i = 0; i < np; ++i) {
        probe_t *p = &P[i];
        uint8_t b[8];
        p->addr = base + p->off;
        if (pread(memfd, b, 8, (off_t)p->addr) != 8) die("read probe bytes");
        p->orig = b[0];
        if (p->step) p->kind = K_STEP;
        else if (b[0] == 0x41 && b[1] >= 0x54 && b[1] <= 0x57) { p->kind = K_PUSH; p->pushreg = 6 + (b[1] - 0x54); p->ilen = 2; }
        else if (b[0] == 0x53) { p->kind = K_PUSH; p->pushreg = 4; p->ilen = 1; }
        else if (b[0] == 0x55) { p->kind = K_PUSH; p->pushreg = 5; p->ilen = 1; }
        else if (b[0] == 0x66 && b[1] == 0x0f && b[2] == 0x2e && b[3] == 0xc9) { p->kind = K_UCOMI11; p->ilen = 4; }
        else if (b[0] == 0xe8) { p->kind = K_CALL; p->ilen = 5; memcpy(&p->rel, b + 1, 4); }  // a call site (mode 'e' only)
        else {
            fprintf(stderr, "pmtrace: probe %#lx: cannot emulate %02x %02x %02x %02x\n", (unsigned long)p->off, b[0], b[1], b[2], b[3]);
            exit(2);
        }
        if (p->kind == K_CALL && p->ret) { fprintf(stderr, "pmtrace: probe %#lx is a call site: mode e only\n", (unsigned long)p->off); exit(2); }
        uint8_t cc = 0xcc;
        if (pwrite(memfd, &cc, 1, (off_t)p->addr) != 1) die("write probe");
    }
    tramp = base + tramp_off;
    uint8_t t0;
    if (pread(memfd, &t0, 1, (off_t)tramp) != 1) die("read trampoline");
    uint8_t cc = 0xcc;
    if (pwrite(memfd, &cc, 1, (off_t)tramp) != 1) die("write trampoline");
    fprintf(stderr, "pmtrace: %s at %#lx, %d probes, trampoline %#lx (was %02x)\n", LIB, (unsigned long)base, np,
            (unsigned long)tramp_off, t0);
    return 1;
}

static void on_term(int s) { (void)s; if (!stop_flag) stop_flag = 1; }

int main(int argc, char **argv) {
    int dd = 0;
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--")) { dd = i; break; }
    if (argc < 6 || !dd || dd < 4) {
        fprintf(stderr, "usage: pmtrace <out.bin> <lib> <tramp off> <off:e|r|s:BLKA:BLKB>... -- cmd...\n");
        return 2;
    }
    out = fopen(argv[1], "wb");
    if (!out) die("open output");
    setvbuf(out, NULL, _IOFBF, 1 << 24);
    LIB = argv[2];
    tramp_off = strtoull(argv[3], NULL, 0);
    for (int i = 4; i < dd; ++i) {
        if (np == MAXP) die("too many probes");
        char m[8], ba[64], bb[64];
        unsigned long off;
        if (sscanf(argv[i], "%lx:%7[^:]:%63[^:]:%63s", &off, m, ba, bb) != 4) { fprintf(stderr, "pmtrace: bad probe %s\n", argv[i]); return 2; }
        P[np].off = off;
        P[np].ret = m[0] == 'r';
        P[np].step = m[0] == 's';
        parse_blk(ba, &P[np].ra, &P[np].oa);
        parse_blk(bb, &P[np].rb, &P[np].ob);
        ++np;
    }
    T = calloc(MAXT, sizeof(thr_t));
    if (!T) die("calloc");
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;  // no SA_RESTART: waitpid returns EINTR
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGALRM, &sa, NULL);
    if (getenv("PMTRACE_SECS")) alarm((unsigned)atoi(getenv("PMTRACE_SECS")));  // stop after this many seconds

    pid_t child = fork();
    if (child < 0) die("fork");
    if (child == 0) {
        ptrace(PTRACE_TRACEME, 0, 0, 0);
        raise(SIGSTOP);
        execvp(argv[dd + 1], argv + dd + 1);
        _exit(127);
    }
    int st;
    if (waitpid(child, &st, 0) != child) die("first wait");
    if (ptrace(PTRACE_SETOPTIONS, child, 0, PTRACE_O_TRACECLONE | PTRACE_O_TRACEEXEC | PTRACE_O_EXITKILL) < 0) die("setoptions");
    thr(child)->seen = 1;
    ptrace(PTRACE_CONT, child, 0, 0);

    int inserted = 0, rc = 0;
    time_t stop_at = 0;
    uint64_t nrec = 0, other_traps = 0;
    for (;;) {
        if (stop_flag == 1) {  // SIGTERM / SIGINT / alarm: ask PM to exit (stdio buffers flush), give it 10 s, then leave (EXITKILL)
            fprintf(stderr, "pmtrace: stop requested, SIGTERM to %d\n", child);
            kill(child, SIGTERM);
            stop_flag = 2;
            stop_at = time(NULL) + 10;
            rc = 143;
        }
        if (stop_flag == 2 && time(NULL) > stop_at) { fprintf(stderr, "pmtrace: PM still alive 10 s after SIGTERM\n"); break; }
        pid_t w = waitpid(-1, &st, __WALL | (inserted && stop_flag != 2 ? 0 : WNOHANG));
        if (w == 0) {
            if (stop_flag == 2) { usleep(1000); continue; }
            if (try_insert(child)) inserted = 1;
            else usleep(300);
            continue;
        }
        if (w < 0) {
            if (errno == EINTR) continue;
            if (errno == ECHILD) break;
            die("waitpid");
        }
        if (WIFEXITED(st) || WIFSIGNALED(st)) {
            if (w == child) rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
            continue;
        }
        if (!WIFSTOPPED(st)) continue;
        int sig = WSTOPSIG(st), ev = st >> 16;
        thr_t *t = thr(w);
        if (ev) { ptrace(PTRACE_CONT, w, 0, 0); continue; }
        if (sig == SIGSTOP && !t->seen) { t->seen = 1; ptrace(PTRACE_CONT, w, 0, 0); continue; }
        t->seen = 1;
        if (sig != SIGTRAP || !inserted) { ptrace(PTRACE_CONT, w, 0, sig); continue; }
        struct user_regs_struct r;
        if (ptrace(PTRACE_GETREGS, w, 0, &r) < 0) die("getregs");
        uint64_t pc = r.rip - 1;
        int pi = -1;
        for (int i = 0; i < np; ++i)
            if (P[i].addr == pc) { pi = i; break; }
        if (pi < 0 && pc != tramp) { ++other_traps; ptrace(PTRACE_CONT, w, 0, sig); continue; }
        struct user_fpregs_struct fp;
        if (ptrace(PTRACE_GETFPREGS, w, 0, &fp) < 0) die("getfpregs");
        rec_t q;
        memset(&q, 0, sizeof q);
        q.tid = (uint32_t)w;
        uint64_t g[16];
        regs11(&r, g);
        for (int k = 0; k < 4; ++k) memcpy(&q.xmm[k], &fp.xmm_space[4 * k], 8);
        q.rax = r.rax;
        if (pi >= 0) {
            probe_t *p = &P[pi];
            q.id = (uint32_t)pi;
            q.ret = rd64(r.rsp);
            memcpy(q.gp, g, 80);
            q.rsp = r.rsp;
            if (p->kind == K_STEP) {  // restore, single-step this thread, record the state after the instruction, re-arm
                int pend = 0, st2;
                if (pwrite(memfd, &p->orig, 1, (off_t)p->addr) != 1) die("restore probe byte");
                r.rip = p->addr;
                if (ptrace(PTRACE_SETREGS, w, 0, &r) < 0) die("setregs (step)");
                for (;;) {
                    if (ptrace(PTRACE_SINGLESTEP, w, 0, 0) < 0) die("singlestep");
                    if (waitpid(w, &st2, __WALL) != w) die("wait (step)");
                    if (!WIFSTOPPED(st2)) { rc = 128; break; }
                    if (WSTOPSIG(st2) == SIGTRAP && (st2 >> 16) == 0) break;
                    if (WSTOPSIG(st2) != SIGTRAP) pend = WSTOPSIG(st2);  // delivered at the next continue
                }
                uint8_t cc = 0xcc;
                if (pwrite(memfd, &cc, 1, (off_t)p->addr) != 1) die("re-arm probe");
                if (!WIFSTOPPED(st2)) continue;
                if (ptrace(PTRACE_GETREGS, w, 0, &r) < 0) die("getregs (step)");
                if (ptrace(PTRACE_GETFPREGS, w, 0, &fp) < 0) die("getfpregs (step)");
                regs11(&r, g);
                q.ret = r.rip - base;  // step records: ret = library offset of the next rip (a call's target)
                memcpy(q.gp, g, 80);
                q.rsp = r.rsp;
                q.rax = r.rax;
                for (int k = 0; k < 4; ++k) memcpy(&q.xmm[k], &fp.xmm_space[4 * k], 8);
                blk(g, &fp, p->ra, p->oa, q.a);
                blk(g, &fp, p->rb, p->ob, q.b);
                ++p->hits;
                fwrite(&q, sizeof q, 1, out);
                ++nrec;
                ptrace(PTRACE_CONT, w, 0, pend);
                continue;
            }
            blk(g, &fp, p->ra, p->oa, q.a);
            blk(g, &fp, p->rb, p->ob, q.b);
            if (p->ret) {
                if (t->n == DEPTH) die("return stack full");
                frame_t *f = &t->f[t->n++];
                f->ret = q.ret; f->rsp = r.rsp; f->p = pi;
                memcpy(f->regs, g, sizeof g);
                wr64(r.rsp, tramp);
            }
            if (p->kind == K_PUSH) {
                uint64_t v = g[p->pushreg];
                r.rsp -= 8;
                wr64(r.rsp, v);
            } else if (p->kind == K_CALL) {  // call rel32: push the next instruction's address, jump to the callee
                r.rsp -= 8;
                wr64(r.rsp, p->addr + 5);
                r.rip = p->addr + 5 + (int64_t)p->rel;
                ++p->hits;
                goto done;
            } else {  // ucomisd xmm1, xmm1: ZF PF CF = 1 if NaN, else ZF = 1; OF SF AF = 0
                double x = q.xmm[1];
                r.eflags &= ~((1UL << 0) | (1UL << 2) | (1UL << 4) | (1UL << 6) | (1UL << 7) | (1UL << 11));
                r.eflags |= (x != x) ? ((1UL << 0) | (1UL << 2) | (1UL << 6)) : (1UL << 6);
            }
            r.rip = p->addr + (uint64_t)p->ilen;
            ++p->hits;
        } else {  // trampoline: a return
            if (t->n == 0) die("return with an empty stack");
            frame_t *f = &t->f[--t->n];
            if (r.rsp != f->rsp + 8) {
                fprintf(stderr, "pmtrace: tid %d return rsp %#llx, entry rsp %#lx\n", w, r.rsp, (unsigned long)f->rsp);
                die("unbalanced return");
            }
            probe_t *p = &P[f->p];
            q.id = (uint32_t)f->p | 0x100;
            q.ret = f->ret;
            memcpy(q.gp, f->regs, 80);
            q.rsp = f->rsp;
            blk(f->regs, &fp, p->ra, p->oa, q.a);
            blk(f->regs, &fp, p->rb, p->ob, q.b);
            r.rip = f->ret;
            ++p->rets;
        }
    done:
        if (ptrace(PTRACE_SETREGS, w, 0, &r) < 0) die("setregs");
        fwrite(&q, sizeof q, 1, out);
        ++nrec;
        ptrace(PTRACE_CONT, w, 0, 0);
    }
    fflush(out);
    fclose(out);
    fprintf(stderr, "pmtrace: records %llu, foreign traps %llu, rc %d\n", (unsigned long long)nrec, (unsigned long long)other_traps, rc);
    for (int i = 0; i < np; ++i)
        fprintf(stderr, "pmtrace: probe %d %#lx hits %llu returns %llu\n", i, (unsigned long)P[i].off,
                (unsigned long long)P[i].hits, (unsigned long long)P[i].rets);
    return rc;
}
