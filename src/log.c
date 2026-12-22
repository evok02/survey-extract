#include "survey_extract/log.h"
#include <stdarg.h>
#include <stdio.h>

static se_log_level_t g_min_level = SE_LOG_INFO;
static bool g_json_mode = false;

static const char *level_name(se_log_level_t lvl) {
    switch (lvl) {
    case SE_LOG_DEBUG: return "debug";
    case SE_LOG_INFO: return "info";
    case SE_LOG_WARN: return "warn";
    case SE_LOG_ERROR: return "error";
    default: return "info";
    }
}

void se_log_configure(se_log_level_t min_level, bool json_mode) {
    g_min_level = min_level;
    g_json_mode = json_mode;
}

void se_log_emit(se_log_level_t level, const char *stage, const char *fmt, ...) {
    if (level < g_min_level || !fmt) return;
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    if (g_json_mode) {
        fprintf(stderr, "{\"level\":\"%s\",\"stage\":\"%s\",\"msg\":\"",
                level_name(level), stage ? stage : "core");
        for (const char *cursor = msg; *cursor; ++cursor) {
            if (*cursor == '"' || *cursor == '\\') fputc('\\', stderr);
            if (*cursor == '\n' || *cursor == '\r') fputc(' ', stderr);
            else fputc(*cursor, stderr);
        }
        fputs("\"}\n", stderr);
    } else {
        fprintf(stderr, "[%s] %s: %s\n", level_name(level), stage ? stage : "core", msg);
    }
}
