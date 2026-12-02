// LD_PRELOAD shim: records every single-row LightGBM prediction PM's runtime makes (the model's input row and its output),
// so PM's own 209-column input matrix can be compared with the engine's column by column. It wraps LightGBM's PUBLIC C API
// entry points only (no PM or LightGBM code is read or changed) and forwards each call unchanged to the real function.
//
//   gcc -O2 -shared -fPIC -o lgbm_capture.so lgbm_capture.c -ldl -lpthread
//   LGBM_CAPTURE_OUT=/work/pmrun/<D>/capture.bin LD_PRELOAD=/work/.../lgbm_capture.so <PM's usual command>
//
// capture.bin: records of  u64 tag | u64 handle | i32 data_type | i32 ncol | f64 out | ncol values (f64; float32 rows are
// widened) ; tag = 1 fast path (handle = the FastConfig), 2 plain single-row path (handle = the Booster). A prediction whose
// input row is byte-identical to the previous record's (the 3 fits of one row) is written short: tag + 10 (11 / 12),
// handle, f64 out, no row. Only the first output value is kept (one number per row for a regression model).
// Flushed every 4096 records and at exit; a process killed hard can lose the last block.
// BEFORE USE check the LightGBM version and imports (nm -D --undefined-only on PM's libregression.so | grep LGBM_):
// the FastInit signature below (with start_iteration) is LightGBM >= 3.2; older versions differ.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    }
    return out_f;
}

static void put(uint64_t tag, void* h, int dtype, int64_t ncol, const void* data, double out) {
    if (ncol <= 0 || ncol > 100000) return;
    pthread_mutex_lock(&mu);
    FILE* f = out_file();
    if (f) {
        uint64_t hh = (uint64_t)(uintptr_t)h;
        double* row = (double*)malloc((size_t)ncol * 8);
        if (!row) {
            pthread_mutex_unlock(&mu);
            return;
        }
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
    pthread_mutex_unlock(&mu);
}

// int LGBM_BoosterPredictForMatSingleRowFastInit(BoosterHandle, int predict_type, int start_iteration, int num_iteration,
//                                                int data_type, int64_t ncol, const char* parameter, FastConfigHandle* out)
typedef int (*fast_init_t)(void*, int, int, int, int, int64_t, const char*, void**);
int LGBM_BoosterPredictForMatSingleRowFastInit(void* h, int ptype, int start, int niter, int dtype, int64_t ncol,
                                               const char* param, void** out_cfg) {
    static fast_init_t real = NULL;
    if (!real) real = (fast_init_t)dlsym(RTLD_NEXT, "LGBM_BoosterPredictForMatSingleRowFastInit");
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
    if (!real) real = (fast_t)dlsym(RTLD_NEXT, "LGBM_BoosterPredictForMatSingleRowFast");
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
    if (!real) real = (single_t)dlsym(RTLD_NEXT, "LGBM_BoosterPredictForMatSingleRow");
    int r = real(h, data, dtype, ncol, row_major, ptype, start, niter, param, out_len, out_result);
    if (r == 0) put(2, h, dtype, ncol, data, out_result ? out_result[0] : 0.0);
    return r;
}

__attribute__((destructor)) static void done(void) {
    pthread_mutex_lock(&mu);
    if (out_f) fclose(out_f);
    out_f = NULL;
    pthread_mutex_unlock(&mu);
}
