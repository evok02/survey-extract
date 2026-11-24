#ifndef SURVEY_EXTRACT_CLI_H
#define SURVEY_EXTRACT_CLI_H

#include "survey_extract/config.h"
#include "survey_extract/status.h"
#include <stddef.h>

typedef enum {
    SE_CMD_NONE = 0,
    SE_CMD_HELP = 1,
    SE_CMD_RUN = 2,
    SE_CMD_INSPECT = 3,
    SE_CMD_VALIDATE = 4,
    SE_CMD_TEMPLATE_DETECT = 5
} se_cmd_kind_t;

typedef struct {
    se_cmd_kind_t cmd;
    se_config_t cfg;
    const char *inputs[128];
    size_t input_count;
} se_cli_args_t;

se_status_t se_cli_parse(int argc, char **argv, se_cli_args_t *out);
se_exit_code_t se_cli_execute(const se_cli_args_t *args);

#endif
