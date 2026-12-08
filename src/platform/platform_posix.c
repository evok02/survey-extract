#define _POSIX_C_SOURCE 200809L
#include "survey_extract/platform.h"
#include <errno.h>
#include <glob.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

se_status_t se_file_list_push(se_file_list_t *list, const char *path);
void se_file_list_sort(se_file_list_t *list);

void se_platform_init(void) {}

bool se_path_exists(const char *path) {
    struct stat st;
    return path && stat(path, &st) == 0;
}

bool se_path_is_dir(const char *path) {
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

se_status_t se_mkdir_p(const char *path) {
    char buf[512];
    size_t len;
    if (!path || !path[0] || (len = strlen(path)) >= sizeof(buf)) return SE_ERR_INVALID_ARG;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i < len; ++i) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) return SE_ERR_IO;
            buf[i] = '/';
        }
    }
    return (mkdir(buf, 0755) == 0 || errno == EEXIST) ? SE_OK : SE_ERR_IO;
}

FILE *se_fopen_utf8(const char *path, const char *mode) {
    return (path && mode) ? fopen(path, mode) : NULL;
}

double se_monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

se_status_t se_collect_inputs(const char *const *inputs, size_t n, se_file_list_t *out) {
    if (!out) return SE_ERR_INVALID_ARG;
    out->items = NULL;
    out->count = 0;
    for (size_t i = 0; i < n; ++i) {
        glob_t g;
        memset(&g, 0, sizeof(g));
        if (glob(inputs[i], 0, NULL, &g) == 0) {
            for (size_t j = 0; j < g.gl_pathc; ++j) {
                if (se_file_list_push(out, g.gl_pathv[j]) != SE_OK) {
                    globfree(&g);
                    se_file_list_free(out);
                    return SE_ERR_NOMEM;
                }
            }
            globfree(&g);
        } else if (se_path_exists(inputs[i]) && se_file_list_push(out, inputs[i]) != SE_OK) {
            se_file_list_free(out);
            return SE_ERR_NOMEM;
        }
    }
    se_file_list_sort(out);
    return SE_OK;
}

typedef struct {
    size_t next, count;
    pthread_mutex_t mu;
    se_work_fn fn;
    void *ctx;
} posix_pool_t;

static void *posix_worker(void *arg) {
    posix_pool_t *p = (posix_pool_t *)arg;
    for (;;) {
        pthread_mutex_lock(&p->mu);
        size_t idx = p->next < p->count ? p->next++ : p->count;
        pthread_mutex_unlock(&p->mu);
        if (idx >= p->count) break;
        p->fn(idx, p->ctx);
    }
    return NULL;
}

se_status_t se_parallel_for(size_t count, int jobs, se_work_fn fn, void *ctx) {
    if (!fn) return SE_ERR_INVALID_ARG;
    if (jobs <= 1 || count <= 1) {
        for (size_t i = 0; i < count; ++i) fn(i, ctx);
        return SE_OK;
    }
    size_t nw = (size_t)jobs < count ? (size_t)jobs : count;
    pthread_t *threads = malloc(nw * sizeof(pthread_t));
    if (!threads) return SE_ERR_NOMEM;
    posix_pool_t pool = {0, count, PTHREAD_MUTEX_INITIALIZER, fn, ctx};
    for (size_t i = 0; i < nw; ++i) pthread_create(&threads[i], NULL, posix_worker, &pool);
    for (size_t i = 0; i < nw; ++i) pthread_join(threads[i], NULL);
    pthread_mutex_destroy(&pool.mu);
    free(threads);
    return SE_OK;
}
