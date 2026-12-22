#ifndef SURVEY_EXTRACT_STATUS_H
#define SURVEY_EXTRACT_STATUS_H

typedef enum {
    SE_OK                   = 0,
    SE_ERR_INVALID_ARG      = 1,
    SE_ERR_IO               = 2,
    SE_ERR_NOMEM            = 3,
    SE_ERR_PARSE            = 4,
    SE_ERR_UNSUPPORTED      = 5,
    SE_ERR_NOT_IMPLEMENTED  = 6,
    SE_ERR_INTERNAL         = 7
} se_status_t;

typedef enum {
    SE_EXIT_OK              = 0,
    SE_EXIT_PARTIAL         = 1,    // One of the batches has failed.
    SE_EXIT_FATAL           = 2,    // Invalid input raised a fatal error.
    SE_EXIT_ALL_FAILED      = 3     
} se_exit_code_t;

const char *se_status_str(se_status_t status);

#endif
