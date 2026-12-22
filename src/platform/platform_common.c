#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>

static int cmp_str_ptr(const void *lhs, const void *rhs) {
    return strcmp(*(const char *const *)lhs, *(const char *const *)rhs);
}

se_status_t se_path_join(char *out, size_t out_sz, const char *part_a, const char *part_b) {
    size_t len_a, len_b;
    int sep;
    if (!out || !part_a || !part_b || out_sz == 0) return SE_ERR_INVALID_ARG;
    len_a = strlen(part_a);
    len_b = strlen(part_b);
    sep = (len_a > 0 && part_a[len_a - 1] != '/' && part_a[len_a - 1] != '\\') ? 1 : 0;
    if (len_a + (size_t)sep + len_b + 1 > out_sz) return SE_ERR_INVALID_ARG;
    memcpy(out, part_a, len_a);
#ifdef _WIN32
    if (sep) out[len_a] = '\\';
#else
    if (sep) out[len_a] = '/';
#endif
    memcpy(out + len_a + sep, part_b, len_b + 1);
    return SE_OK;
}

void se_path_dirname(const char *path, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!path) return;
    const char *last = NULL;
    for (const char *cursor = path; *cursor; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') last = cursor;
    }
    if (!last) return;
    size_t len = (size_t)(last - path);
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out, path, len);
    out[len] = '\0';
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
