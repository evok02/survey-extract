#include "survey_extract/cli.h"
#include "survey_extract/platform.h"
#include <stdio.h>

int main(int argc, char **argv) {
    se_cli_args_t args;
    se_platform_init();
    if (se_cli_parse(argc, argv, &args) != SE_OK) {
        fprintf(stderr, "error: invalid arguments (use --help)\n");
        return (int)SE_EXIT_FATAL;
    }
    return (int)se_cli_execute(&args);
}
