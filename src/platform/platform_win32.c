#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>
#include <windows.h>

se_status_t se_file_list_push(se_file_list_t *list, const char *path);
void se_file_list_sort(se_file_list_t *list);

void se_platform_init(void) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}

static int to_wide(const char *utf8, wchar_t *out, int cap) {
    return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap);
}

bool se_path_exists(const char *path) {
    wchar_t w[512];
    return path && to_wide(path, w, 512) && GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES;
}

bool se_path_is_dir(const char *path) {
    wchar_t w[512];
    DWORD a;
    if (!path || !to_wide(path, w, 512)) return false;
    a = GetFileAttributesW(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

se_status_t se_mkdir_p(const char *path) {
    wchar_t w[512];
    if (!path || !to_wide(path, w, 512)) return SE_ERR_INVALID_ARG;
    for (wchar_t *p = w + 1; *p; ++p) {
        if (*p == L'\\' || *p == L'/') {
            wchar_t saved = *p;
            *p = L'\0';
            CreateDirectoryW(w, NULL);
            *p = saved;
        }
    }
    return (CreateDirectoryW(w, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) ? SE_OK : SE_ERR_IO;
}

FILE *se_fopen_utf8(const char *path, const char *mode) {
    wchar_t wp[512], wm[16];
    if (!path || !mode || !to_wide(path, wp, 512) || !to_wide(mode, wm, 16)) return NULL;
    return _wfopen(wp, wm);
}

double se_monotonic_ms(void) {
    LARGE_INTEGER freq, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
}

se_status_t se_collect_inputs(const char *const *inputs, size_t n, se_file_list_t *out) {
    if (!out) return SE_ERR_INVALID_ARG;
    out->items = NULL;
    out->count = 0;
    for (size_t i = 0; i < n; ++i) {
        wchar_t wp[512];
        char dir[512], full[512];
        WIN32_FIND_DATAW fd;
        HANDLE h;
        se_path_dirname(inputs[i], dir, sizeof(dir));
        if (!to_wide(inputs[i], wp, 512) || (h = FindFirstFileW(wp, &fd)) == INVALID_HANDLE_VALUE) continue;
        do {
            char utf8[512];
            if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, utf8, 512, NULL, NULL) > 1) {
                if (strcmp(utf8, ".") == 0 || strcmp(utf8, "..") == 0) continue;
                const char *entry = utf8;
                if (dir[0] && se_path_join(full, sizeof(full), dir, utf8) == SE_OK) entry = full;
                if (se_file_list_push(out, entry) != SE_OK) {
                    FindClose(h);
                    se_file_list_free(out);
                    return SE_ERR_NOMEM;
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    se_file_list_sort(out);
    return SE_OK;
}

typedef struct {
    size_t next, count;
    CRITICAL_SECTION cs;
    se_work_fn fn;
    void *ctx;
} win_pool_t;

static DWORD WINAPI win_worker(LPVOID arg) {
    win_pool_t *p = (win_pool_t *)arg;
    for (;;) {
        EnterCriticalSection(&p->cs);
        size_t idx = p->next < p->count ? p->next++ : p->count;
        LeaveCriticalSection(&p->cs);
        if (idx >= p->count) break;
        p->fn(idx, p->ctx);
    }
    return 0;
}

se_status_t se_parallel_for(size_t count, int jobs, se_work_fn fn, void *ctx) {
    if (!fn) return SE_ERR_INVALID_ARG;
    if (jobs <= 1 || count <= 1) {
        for (size_t i = 0; i < count; ++i) fn(i, ctx);
        return SE_OK;
    }
    DWORD nw = (size_t)jobs < count ? (DWORD)jobs : (DWORD)count;
    HANDLE *threads = malloc((size_t)nw * sizeof(HANDLE));
    if (!threads) return SE_ERR_NOMEM;
    win_pool_t pool;
    pool.next = 0; pool.count = count; pool.fn = fn; pool.ctx = ctx;
    InitializeCriticalSection(&pool.cs);
    for (DWORD i = 0; i < nw; ++i) threads[i] = CreateThread(NULL, 0, win_worker, &pool, 0, NULL);
    WaitForMultipleObjects(nw, threads, TRUE, INFINITE);
    for (DWORD i = 0; i < nw; ++i) CloseHandle(threads[i]);
    DeleteCriticalSection(&pool.cs);
    free(threads);
    return SE_OK;
}
#endif
