#include "survey_extract/config.h"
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
