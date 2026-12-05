#ifndef SURVEY_EXTRACT_LOG_H
#define SURVEY_EXTRACT_LOG_H

#include "survey_extract/config.h"
#include <stdbool.h>

void se_log_configure(se_log_level_t min_level, bool json_mode);
void se_log_emit(se_log_level_t level, const char *stage, const char *fmt, ...);

#endif
