#include "survey_extract/config.h"
#include "survey_extract/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *se_status_str(se_status_t status) {
    switch (status) {
    case SE_OK: return "ok";
    case SE_ERR_INVALID_ARG: return "invalid argument";
    case SE_ERR_IO: return "i/o error";
    case SE_ERR_NOMEM: return "out of memory";
    case SE_ERR_PARSE: return "parse error";
    case SE_ERR_UNSUPPORTED: return "unsupported";
    case SE_ERR_NOT_IMPLEMENTED: return "not implemented";
    case SE_ERR_INTERNAL: return "internal error";
    default: return "unknown error";
    }
}

void se_config_init_defaults(se_config_t *cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    strncpy(cfg->lang, "deu+eng", sizeof(cfg->lang) - 1);
    cfg->formats = SE_FMT_CSV;
    cfg->dpi = 300;
    cfg->detect_pages = 0;
    cfg->review_threshold = 0.85;
    cfg->report = SE_REPORT_HTML;
    cfg->deskew = true;
    cfg->use_register = true;
    cfg->rotate = SE_ROTATE_AUTO;
    cfg->jobs = 1;
    cfg->overwrite = false;
    cfg->log_level = SE_LOG_INFO;
    cfg->json_logs = false;
}

static char *trim_ws(char *str) {
    while (*str && isspace((unsigned char)*str)) str++;
    size_t len = strlen(str);
    while (len > 0 && isspace((unsigned char)str[len - 1])) str[--len] = '\0';
    if (len >= 2 && ((str[0] == '"' && str[len - 1] == '"') || (str[0] == '\'' && str[len - 1] == '\''))) {
        str[len - 1] = '\0';
        str++;
    }
    return str;
}

se_status_t se_config_load_file(const char *path, se_config_t *cfg) {
    if (!path || !cfg) return SE_ERR_INVALID_ARG;
    FILE *file = se_fopen_utf8(path, "rb");
    if (!file) return SE_ERR_IO;
    char line[512];
    while (fgets(line, sizeof(line), file)) {
        char *trimmed = trim_ws(line);
        if (!*trimmed || *trimmed == '#') continue;
        char *sep = strpbrk(trimmed, "=:");
        if (!sep) continue;
        *sep = '\0';
        char *key = trim_ws(trimmed);
        char *val = trim_ws(sep + 1);
        if (strcmp(key, "lang") == 0) 
            snprintf(cfg->lang, sizeof(cfg->lang), "%s", val);
        else if (strcmp(key, "template") == 0)
            snprintf(cfg->template_path, sizeof(cfg->template_path), "%s", val);
        else if (strcmp(key, "out") == 0)
            snprintf(cfg->out_path, sizeof(cfg->out_path), "%s", val);
        else if (strcmp(key, "dpi") == 0)
            cfg->dpi = atoi(val);
        else if (strcmp(key, "jobs") == 0)
            cfg->jobs = atoi(val);
        else if (strcmp(key, "review_threshold") == 0)
            cfg->review_threshold = atof(val);
        else if (strcmp(key, "deskew") == 0)
            cfg->deskew = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (strcmp(key, "report") == 0)
            cfg->report = (strcmp(val, "none") == 0) ? SE_REPORT_NONE : SE_REPORT_HTML;
    }
    fclose(file);
    return se_config_validate(cfg);
}

se_status_t se_config_validate(const se_config_t *cfg) {
    if (!cfg) {
        return SE_ERR_INVALID_ARG;
    }
    if (cfg->dpi < 72 || cfg->dpi > 1200) {
        return SE_ERR_INVALID_ARG;
    }
    if (cfg->review_threshold < 0.0 || cfg->review_threshold > 1.0) {
        return SE_ERR_INVALID_ARG;
    }
    if (cfg->jobs < 1 || cfg->jobs > 128) {
        return SE_ERR_INVALID_ARG;
    }
    if (cfg->formats == 0) {
        return SE_ERR_INVALID_ARG;
    }
    return SE_OK;
}
