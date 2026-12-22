#include "eval.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void se_eval_record_field(se_eval_counts_t *counts, bool correct, bool flagged) {
    if (!counts) return;
    counts->total_fields++;
    if (correct) counts->exact_matches++;
    if (!correct && flagged) counts->review_tp++;
    else if (correct && flagged) counts->review_fp++;
    else if (!correct && !flagged) counts->review_fn++;
    else counts->review_tn++;
}

double se_eval_accuracy(const se_eval_counts_t *counts) {
    return (counts && counts->total_fields > 0)
               ? (double)counts->exact_matches / (double)counts->total_fields : 0.0;
}

double se_eval_review_precision(const se_eval_counts_t *counts) {
    size_t denom = counts ? (counts->review_tp + counts->review_fp) : 0;
    return denom > 0 ? (double)counts->review_tp / (double)denom : 1.0;
}

double se_eval_review_recall(const se_eval_counts_t *counts) {
    size_t denom = counts ? (counts->review_tp + counts->review_fn) : 0;
    return denom > 0 ? (double)counts->review_tp / (double)denom : 1.0;
}

static size_t min3(size_t val_a, size_t val_b, size_t val_c) {
    size_t min_ab = val_a < val_b ? val_a : val_b;
    return min_ab < val_c ? min_ab : val_c;
}

double se_eval_cer(const char *ref, const char *hyp) {
    size_t ref_len = ref ? strlen(ref) : 0;
    size_t hyp_len = hyp ? strlen(hyp) : 0;
    if (ref_len == 0) return hyp_len == 0 ? 0.0 : 1.0;
    size_t *prev = malloc((hyp_len + 1) * sizeof(size_t));
    size_t *curr = malloc((hyp_len + 1) * sizeof(size_t));
    if (!prev || !curr) { free(prev); free(curr); return 1.0; }
    for (size_t j = 0; j <= hyp_len; ++j) prev[j] = j;
    for (size_t i = 1; i <= ref_len; ++i) {
        curr[0] = i;
        for (size_t j = 1; j <= hyp_len; ++j) {
            size_t cost = (ref[i - 1] == hyp[j - 1]) ? 0 : 1;
            curr[j] = min3(prev[j] + 1, curr[j - 1] + 1, prev[j - 1] + cost);
        }
        size_t *tmp = prev; prev = curr; curr = tmp;
    }
    double cer = (double)prev[hyp_len] / (double)ref_len;
    free(prev);
    free(curr);
    return cer;
}

static size_t split_words(const char *str, const char **starts, size_t *lens, size_t cap) {
    size_t count = 0;
    const char *cursor = str ? str : "";
    while (*cursor && count < cap) {
        while (*cursor && isspace((unsigned char)*cursor)) cursor++;
        if (!*cursor) break;
        const char *word_start = cursor;
        while (*cursor && !isspace((unsigned char)*cursor)) cursor++;
        starts[count] = word_start;
        lens[count] = (size_t)(cursor - word_start);
        count++;
    }
    return count;
}

double se_eval_wer(const char *ref, const char *hyp) {
    const char *ref_words[256], *hyp_words[256];
    size_t ref_lens[256], hyp_lens[256];
    size_t ref_count = split_words(ref, ref_words, ref_lens, 256);
    size_t hyp_count = split_words(hyp, hyp_words, hyp_lens, 256);
    if (ref_count == 0) return hyp_count == 0 ? 0.0 : 1.0;
    size_t *prev = malloc((hyp_count + 1) * sizeof(size_t));
    size_t *curr = malloc((hyp_count + 1) * sizeof(size_t));
    if (!prev || !curr) { free(prev); free(curr); return 1.0; }
    for (size_t j = 0; j <= hyp_count; ++j) prev[j] = j;
    for (size_t i = 1; i <= ref_count; ++i) {
        curr[0] = i;
        for (size_t j = 1; j <= hyp_count; ++j) {
            size_t cost = (ref_lens[i - 1] == hyp_lens[j - 1] &&
                           memcmp(ref_words[i - 1], hyp_words[j - 1], ref_lens[i - 1]) == 0) ? 0 : 1;
            curr[j] = min3(prev[j] + 1, curr[j - 1] + 1, prev[j - 1] + cost);
        }
        size_t *tmp = prev; prev = curr; curr = tmp;
    }
    double wer = (double)prev[hyp_count] / (double)ref_count;
    free(prev);
    free(curr);
    return wer;
}
