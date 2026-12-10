// LD_PRELOAD shim: records every single-row LightGBM prediction PM's runtime makes (the model's input row and its output),
// so PM's own 209-column input matrix can be compared with the engine's column by column. It wraps LightGBM's PUBLIC C API
// entry points only (no PM or LightGBM code is read or changed) and forwards each call unchanged to the real function.
//
//   gcc -O2 -shared -fPIC -o lgbm_capture.so lgbm_capture.c -ldl -lpthread
//   LGBM_CAPTURE_OUT=/work/pmrun/<D>/capture.bin LD_PRELOAD=/work/.../lgbm_capture.so <PM's usual command>
//
// capture.bin: records of  u64 tag | u64 handle | i32 data_type | i32 ncol | f64 out | ncol values (f64; float32 rows are
// widened) ; tag = 1 fast path (handle = the FastConfig), 2 plain single-row path (handle = the Booster), 3 one row of a
// batch PredictForMat call (handle = the Booster; every row of the matrix is recorded, in row order). A prediction whose
// input row is byte-identical to the previous record's (the 3 fits of one row) is written short: tag + 10 (11 / 12 / 13),
// handle, f64 out, no row (a storage saving only: the reader expands it back into its own entry). Each batch call is preceded
// by a marker record: tag 4 | u64 handle | i32 nrow | i32 ncol | f64 calling thread id; a call's marker and rows are written
// under one lock (from bcf751a on they were not: PM's ~20 threads interleaved them; grade.py --by-content reads such files). Only the first output value is kept (one number per row for a regression model).
// Flushed every 4096 records and at exit; a process killed hard can lose the last block.
// Signatures: PM's libregression imports ...SingleRowFastInit, which exists only from LightGBM 3.1; start_iteration is in every
// predict call since 3.0, so the start_iteration forms below are the ones that library was built against.
// LGBM_CAPTURE_CALLERS=1 (off by default): each distinct call chain into a hooked function (8 frames from the hook's caller
// up) is printed ONCE to stderr as "lgbm_capture caller <fn>: <module>+0x<offset> <- ..." (dladdr; module = file name only).
// For locating PM's row-emission branch: the first frame is the predict call site, the next ones its callers.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#define C_API_DTYPE_FLOAT32 0
#define C_API_DTYPE_FLOAT64 1
#define MAX_CFG 64

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static FILE* out_f = NULL;
static struct {
    void* cfg;
    int dtype;
    int64_t ncol;
} cfgs[MAX_CFG];
static int n_cfg = 0;
static double* prev = NULL;  // the previous record's row (f64), for the short form
static int64_t prev_n = 0;
static uint64_t n_rec = 0;

static FILE* out_file(void) {
    if (!out_f) {
        const char* p = getenv("LGBM_CAPTURE_OUT");
        out_f = fopen(p ? p : "lgbm_capture.bin", "wb");
        static int warned = 0;
        if (!out_f && !warned) {
            warned = 1;
            fprintf(stderr, "lgbm_capture: cannot open %s for writing: nothing is recorded\n", p ? p : "lgbm_capture.bin");
        }
    }
    return out_f;
}

// put_locked: the caller holds mu (a batch call writes its marker and all its rows under ONE lock, so threads cannot
// interleave inside a call).
static void put_locked(uint64_t tag, void* h, int dtype, int64_t ncol, const void* data, double out) {
    if (ncol <= 0 || ncol > 100000) return;
    FILE* f = out_file();
    if (f) {
        uint64_t hh = (uint64_t)(uintptr_t)h;
        double* row = (double*)malloc((size_t)ncol * 8);
        if (!row) return;
        for (int64_t i = 0; i < ncol; ++i)
            row[i] = dtype == C_API_DTYPE_FLOAT32 ? (double)((const float*)data)[i] : ((const double*)data)[i];
        if (prev && prev_n == ncol && memcmp(prev, row, (size_t)ncol * 8) == 0) {
            uint64_t t2 = tag + 10;
            fwrite(&t2, 8, 1, f);
            fwrite(&hh, 8, 1, f);
            fwrite(&out, 8, 1, f);
            free(row);
        } else {
            int32_t dt = dtype, nc = (int32_t)ncol;
            fwrite(&tag, 8, 1, f);
            fwrite(&hh, 8, 1, f);
            fwrite(&dt, 4, 1, f);
            fwrite(&nc, 4, 1, f);
            fwrite(&out, 8, 1, f);
            fwrite(row, 8, (size_t)ncol, f);
            free(prev);
            prev = row;
            prev_n = ncol;
        }
        if ((++n_rec & 4095) == 0) fflush(f);
    }
}

static void put(uint64_t tag, void* h, int dtype, int64_t ncol, const void* data, double out) {
    pthread_mutex_lock(&mu);
    put_locked(tag, h, dtype, ncol, data, out);
    pthread_mutex_unlock(&mu);
}

#define MAX_CHAINS 64
#define CHAIN_N 8
static void note_callers(const char* fn) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("LGBM_CAPTURE_CALLERS");
        on = e && *e == '1';
    }
    if (!on) return;
    void* fr[CHAIN_N + 2];
    const int n = backtrace(fr, CHAIN_N + 2);  // fr[0] = here, fr[1] = the hook, fr[2] = the predict call site
    uint64_t key = 1469598103934665603ull;      // FNV-1a over the frame addresses
    for (int i = 2; i < n; ++i) key = (key ^ (uint64_t)(uintptr_t)fr[i]) * 1099511628211ull;
    static uint64_t seen[MAX_CHAINS];
    static int n_seen = 0;
    pthread_mutex_lock(&mu);
    for (int i = 0; i < n_seen; ++i)
        if (seen[i] == key) {
            pthread_mutex_unlock(&mu);
            return;
        }
    if (n_seen < MAX_CHAINS) seen[n_seen++] = key;
    else {
        pthread_mutex_unlock(&mu);
        return;
    }
    fprintf(stderr, "lgbm_capture caller %s:", fn);
    for (int i = 2; i < n; ++i) {
        Dl_info di;
        if (dladdr(fr[i], &di) && di.dli_fname) {
            const char* b = strrchr(di.dli_fname, '/');
            fprintf(stderr, "%s %s+0x%lx", i > 2 ? " <-" : "", b ? b + 1 : di.dli_fname,
                    (unsigned long)((uintptr_t)fr[i] - (uintptr_t)di.dli_fbase));
        } else fprintf(stderr, "%s ?%p", i > 2 ? " <-" : "", fr[i]);
    }
    fprintf(stderr, "\n");
    pthread_mutex_unlock(&mu);
}

// The real LightGBM function. PM loads libCtePolicyBTE -> libregression -> lib_lightgbm with a LOCAL dlopen, so
// dlsym(RTLD_NEXT) (global scope only) returns NULL there; fall back to the already-loaded lib_lightgbm itself (RTLD_NOLOAD,
// then by name through LD_LIBRARY_PATH; LGBM_CAPTURE_LIB overrides the name). Unresolvable = a clear abort, never a jump to 0.
static void* real_sym(const char* name) {
    void* p = dlsym(RTLD_NEXT, name);
    if (p) return p;
    const char* lib = getenv("LGBM_CAPTURE_LIB");
    if (!lib) lib = "lib_lightgbm.so";
    void* h = dlopen(lib, RTLD_NOW | RTLD_NOLOAD);
    if (!h) h = dlopen(lib, RTLD_NOW);
    if (h) p = dlsym(h, name);
    if (!p) {
        fprintf(stderr, "lgbm_capture: cannot resolve %s in %s (%s)\n", name, lib, dlerror());
        abort();
    }
    return p;
}

// int LGBM_BoosterPredictForMatSingleRowFastInit(BoosterHandle, int predict_type, int start_iteration, int num_iteration,
//                                                int data_type, int64_t ncol, const char* parameter, FastConfigHandle* out)
typedef int (*fast_init_t)(void*, int, int, int, int, int64_t, const char*, void**);
int LGBM_BoosterPredictForMatSingleRowFastInit(void* h, int ptype, int start, int niter, int dtype, int64_t ncol,
                                               const char* param, void** out_cfg) {
    static fast_init_t real = NULL;
    if (!real) real = (fast_init_t)real_sym("LGBM_BoosterPredictForMatSingleRowFastInit");
    int r = real(h, ptype, start, niter, dtype, ncol, param, out_cfg);
    pthread_mutex_lock(&mu);
    if (r == 0 && out_cfg && n_cfg < MAX_CFG) {
        cfgs[n_cfg].cfg = *out_cfg;
        cfgs[n_cfg].dtype = dtype;
        cfgs[n_cfg].ncol = ncol;
        ++n_cfg;
    }
    pthread_mutex_unlock(&mu);
    return r;
}

// int LGBM_BoosterPredictForMatSingleRowFast(FastConfigHandle, const void* data, int64_t* out_len, double* out_result)
typedef int (*fast_t)(void*, const void*, int64_t*, double*);
int LGBM_BoosterPredictForMatSingleRowFast(void* cfg, const void* data, int64_t* out_len, double* out_result) {
    static fast_t real = NULL;
    if (!real) real = (fast_t)real_sym("LGBM_BoosterPredictForMatSingleRowFast");
    note_callers("SingleRowFast");
    int r = real(cfg, data, out_len, out_result);
    int dtype = -1;
    int64_t ncol = 0;
    pthread_mutex_lock(&mu);
    for (int i = 0; i < n_cfg; ++i)
        if (cfgs[i].cfg == cfg) {
            dtype = cfgs[i].dtype;
            ncol = cfgs[i].ncol;
        }
    pthread_mutex_unlock(&mu);
    if (r == 0 && dtype >= 0) put(1, cfg, dtype, ncol, data, out_result ? out_result[0] : 0.0);
    return r;
}

// int LGBM_BoosterPredictForMatSingleRow(BoosterHandle, const void* data, int data_type, int ncol, int is_row_major,
//                                        int predict_type, int start_iteration, int num_iteration, const char* parameter,
//                                        int64_t* out_len, double* out_result)
typedef int (*single_t)(void*, const void*, int, int, int, int, int, int, const char*, int64_t*, double*);
int LGBM_BoosterPredictForMatSingleRow(void* h, const void* data, int dtype, int ncol, int row_major, int ptype, int start,
                                       int niter, const char* param, int64_t* out_len, double* out_result) {
    static single_t real = NULL;
    if (!real) real = (single_t)real_sym("LGBM_BoosterPredictForMatSingleRow");
    note_callers("SingleRow");
    int r = real(h, data, dtype, ncol, row_major, ptype, start, niter, param, out_len, out_result);
    if (r == 0) put(2, h, dtype, ncol, data, out_result ? out_result[0] : 0.0);
    return r;
}

// int LGBM_BoosterPredictForMat(BoosterHandle, const void* data, int data_type, int32_t nrow, int32_t ncol, int is_row_major,
//                               int predict_type, int start_iteration, int num_iteration, const char* parameter,
//                               int64_t* out_len, double* out_result)
typedef int (*mat_t)(void*, const void*, int, int32_t, int32_t, int, int, int, int, const char*, int64_t*, double*);
int LGBM_BoosterPredictForMat(void* h, const void* data, int dtype, int32_t nrow, int32_t ncol, int row_major, int ptype,
                              int start, int niter, const char* param, int64_t* out_len, double* out_result) {
    static mat_t real = NULL;
    if (!real) real = (mat_t)real_sym("LGBM_BoosterPredictForMat");
    note_callers("ForMat");
    int r = real(h, data, dtype, nrow, ncol, row_major, ptype, start, niter, param, out_len, out_result);
    if (r != 0 || nrow <= 0 || ncol <= 0 || !out_result) return r;
    const int64_t per = (out_len && *out_len >= nrow && *out_len % nrow == 0) ? *out_len / nrow : 1;  // outputs per row
    const size_t w = dtype == C_API_DTYPE_FLOAT32 ? 4 : 8;
    char* row = (char*)malloc((size_t)ncol * w);
    if (!row) return r;
    pthread_mutex_lock(&mu);  // marker + rows of this call under one lock (PM predicts from many threads)
    FILE* f = out_file();
    if (f) {  // the call marker; its f64 field carries the calling thread's id
        uint64_t tag = 4, hh = (uint64_t)(uintptr_t)h;
        int32_t nr = nrow, nc = ncol;
        double tid = (double)syscall(SYS_gettid);
        fwrite(&tag, 8, 1, f);
        fwrite(&hh, 8, 1, f);
        fwrite(&nr, 4, 1, f);
        fwrite(&nc, 4, 1, f);
        fwrite(&tid, 8, 1, f);
    }
    for (int32_t i = 0; i < nrow; ++i) {
        if (row_major) {
            memcpy(row, (const char*)data + (size_t)i * (size_t)ncol * w, (size_t)ncol * w);
        } else {  // column-major: element (i, j) at j * nrow + i
            for (int32_t j = 0; j < ncol; ++j)
                memcpy(row + (size_t)j * w, (const char*)data + ((size_t)j * (size_t)nrow + (size_t)i) * w, w);
        }
        put_locked(3, h, dtype, ncol, row, out_result[(size_t)i * (size_t)per]);
    }
    pthread_mutex_unlock(&mu);
    free(row);
    return r;
}

__attribute__((destructor)) static void done(void) {
    pthread_mutex_lock(&mu);
    if (out_f) fclose(out_f);
    out_f = NULL;
    pthread_mutex_unlock(&mu);
}
