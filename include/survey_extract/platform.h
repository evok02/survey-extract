#ifndef SURVEY_EXTRACT_PLATFORM_H
#define SURVEY_EXTRACT_PLATFORM_H

#include "survey_extract/status.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    char **items;
    size_t count;
} se_file_list_t;

typedef void (*se_work_fn)(size_t index, void *ctx);

void se_platform_init(void);
bool se_path_exists(const char *path);
bool se_path_is_dir(const char *path);
se_status_t se_mkdir_p(const char *path);
se_status_t se_path_join(char *out, size_t out_sz, const char *part_a, const char *part_b);
void se_path_dirname(const char *path, char *out, size_t out_sz);
FILE *se_fopen_utf8(const char *path, const char *mode);
double se_monotonic_ms(void);
se_status_t se_collect_inputs(const char *const *inputs, size_t input_count, se_file_list_t *out);
void se_file_list_free(se_file_list_t *list);
se_status_t se_parallel_for(size_t count, int jobs, se_work_fn fn, void *ctx);

#endif
