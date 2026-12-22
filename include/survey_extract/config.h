#ifndef SURVEY_EXTRACT_CONFIG_H
#define SURVEY_EXTRACT_CONFIG_H

#include "survey_extract/status.h"
#include <stdbool.h>

enum { 
    SE_FMT_CSV = 1 << 0,
    SE_FMT_JSON = 1 << 1,
    SE_FMT_XLSX = 1 << 2 
};

typedef enum { 
    SE_REPORT_NONE = 0,
    SE_REPORT_HTML = 1 
} se_report_kind_t;

typedef enum {
    SE_ROTATE_AUTO = -1,
    SE_ROTATE_0 = 0,
    SE_ROTATE_90 = 90,
    SE_ROTATE_180 = 180,
    SE_ROTATE_270 = 270
} se_rotate_mode_t;

typedef enum {
    SE_LOG_DEBUG = 0,
    SE_LOG_INFO = 1,
    SE_LOG_WARN = 2,
    SE_LOG_ERROR = 3
} se_log_level_t;

typedef struct {
    char template_path[260], out_path[260], review_dir[260], config_path[260];
    char lang[32];
    unsigned int formats;
    int dpi, jobs, detect_pages;
    double review_threshold;
    se_report_kind_t report;
    se_rotate_mode_t rotate;
    se_log_level_t log_level;
    bool deskew, use_register, overwrite, json_logs;
} se_config_t;

void se_config_init_defaults(se_config_t *cfg);
se_status_t se_config_load_file(const char *path, se_config_t *cfg);
se_status_t se_config_validate(const se_config_t *cfg);

#endif
