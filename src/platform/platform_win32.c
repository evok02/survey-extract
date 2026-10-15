#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include "survey_extract/platform.h"
#include <windows.h>

se_status_t se_file_list_push(se_file_list_t *list, const char *path);
void se_file_list_sort(se_file_list_t *list);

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
        WIN32_FIND_DATAW fd;
        HANDLE h;
        if (!to_wide(inputs[i], wp, 512) || (h = FindFirstFileW(wp, &fd)) == INVALID_HANDLE_VALUE) continue;
        do {
            char utf8[512];
            if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, utf8, 512, NULL, NULL) > 1) {
                if (se_file_list_push(out, utf8) != SE_OK) {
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
#endif
