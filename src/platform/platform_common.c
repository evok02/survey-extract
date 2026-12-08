#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>

static int cmp_str_ptr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

se_status_t se_path_join(char *out, size_t out_sz, const char *a, const char *b) {
    size_t la, lb;
    int sep;
    if (!out || !a || !b || out_sz == 0) return SE_ERR_INVALID_ARG;
    la = strlen(a);
    lb = strlen(b);
    sep = (la > 0 && a[la - 1] != '/' && a[la - 1] != '\\') ? 1 : 0;
    if (la + (size_t)sep + lb + 1 > out_sz) return SE_ERR_INVALID_ARG;
    memcpy(out, a, la);
#ifdef _WIN32
    if (sep) out[la] = '\\';
#else
    if (sep) out[la] = '/';
#endif
    memcpy(out + la + sep, b, lb + 1);
    return SE_OK;
}

void se_path_dirname(const char *path, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!path) return;
    const char *last = NULL;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') last = p;
    }
    if (!last) return;
    size_t n = (size_t)(last - path);
    if (n >= out_sz) n = out_sz - 1;
    memcpy(out, path, n);
    out[n] = '\0';
}

se_status_t se_file_list_push(se_file_list_t *list, const char *path) {
    size_t len = strlen(path);
    char **tmp = realloc(list->items, (list->count + 1) * sizeof(char *));
    if (!tmp) return SE_ERR_NOMEM;
    list->items = tmp;
    list->items[list->count] = malloc(len + 1);
    if (!list->items[list->count]) return SE_ERR_NOMEM;
    memcpy(list->items[list->count], path, len + 1);
    list->count++;
    return SE_OK;
}

void se_file_list_sort(se_file_list_t *list) {
    if (list && list->count > 1) {
        qsort(list->items, list->count, sizeof(char *), cmp_str_ptr);
    }
}

void se_file_list_free(se_file_list_t *list) {
    if (!list) return;
    for (size_t i = 0; i < list->count; ++i) free(list->items[i]);
    free(list->items);
    list->items = NULL;
    list->count = 0;
}
