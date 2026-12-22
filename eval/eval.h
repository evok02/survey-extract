#ifndef SURVEY_EXTRACT_EVAL_H
#define SURVEY_EXTRACT_EVAL_H

#include "survey_extract/status.h"
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    size_t exact_matches;
    size_t total_fields;
    size_t review_tp;
    size_t review_fp;
    size_t review_fn;
    size_t review_tn;
} se_eval_counts_t;

void se_eval_record_field(se_eval_counts_t *counts, bool correct, bool flagged);
double se_eval_accuracy(const se_eval_counts_t *counts);
double se_eval_review_precision(const se_eval_counts_t *counts);
double se_eval_review_recall(const se_eval_counts_t *counts);
double se_eval_cer(const char *ref, const char *hyp);
double se_eval_wer(const char *ref, const char *hyp);

/* Maximizes sum of score_matrix[r * cols + assign_out[r]] (rows <= cols). */
se_status_t se_eval_hungarian_max(const double *score_matrix, size_t rows, size_t cols,
                                  int *assign_out, double *total_out);

#endif
