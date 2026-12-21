#include "survey_extract/config.h"
#include "survey_extract/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *se_status_str(se_status_t st) {
    switch (st) {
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
    cfg->auto_grid = false;
    cfg->rotate = SE_ROTATE_AUTO;
    cfg->jobs = 1;
    cfg->overwrite = false;
    cfg->log_level = SE_LOG_INFO;
    cfg->json_logs = false;
    cfg->dry_run = false;
    cfg->batch = false;
    cfg->skip_blank = false;
}

static char *trim_ws(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') || (s[0] == '\'' && s[n - 1] == '\''))) {
        s[n - 1] = '\0';
        s++;
    }
    return s;
}

se_status_t se_config_load_file(const char *path, se_config_t *cfg) {
    if (!path || !cfg) return SE_ERR_INVALID_ARG;
    FILE *fp = se_fopen_utf8(path, "rb");
    if (!fp) return SE_ERR_IO;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        char *p = trim_ws(line);
        if (!*p || *p == '#') continue;
        char *sep = strpbrk(p, "=:");
        if (!sep) continue;
        *sep = '\0';
        char *k = trim_ws(p);
        char *v = trim_ws(sep + 1);
        if (strcmp(k, "lang") == 0) snprintf(cfg->lang, sizeof(cfg->lang), "%s", v);
        else if (strcmp(k, "template") == 0) snprintf(cfg->template_path, sizeof(cfg->template_path), "%s", v);
        else if (strcmp(k, "out") == 0) snprintf(cfg->out_path, sizeof(cfg->out_path), "%s", v);
        else if (strcmp(k, "dpi") == 0) cfg->dpi = atoi(v);
        else if (strcmp(k, "jobs") == 0) cfg->jobs = atoi(v);
        else if (strcmp(k, "review_threshold") == 0) cfg->review_threshold = atof(v);
        else if (strcmp(k, "deskew") == 0) cfg->deskew = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(k, "report") == 0) cfg->report = (strcmp(v, "none") == 0) ? SE_REPORT_NONE : SE_REPORT_HTML;
    }
    fclose(fp);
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
