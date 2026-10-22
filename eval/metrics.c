#include "eval.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void se_eval_record_field(se_eval_counts_t *c, bool correct, bool flagged) {
    if (!c) return;
    c->total_fields++;
    if (correct) c->exact_matches++;
    if (!correct && flagged) c->review_tp++;
    else if (correct && flagged) c->review_fp++;
    else if (!correct && !flagged) c->review_fn++;
    else c->review_tn++;
}

double se_eval_accuracy(const se_eval_counts_t *c) {
    return (c && c->total_fields > 0) ? (double)c->exact_matches / (double)c->total_fields : 0.0;
}

double se_eval_review_precision(const se_eval_counts_t *c) {
    size_t denom = c ? (c->review_tp + c->review_fp) : 0;
    return denom > 0 ? (double)c->review_tp / (double)denom : 1.0;
}

double se_eval_review_recall(const se_eval_counts_t *c) {
    size_t denom = c ? (c->review_tp + c->review_fn) : 0;
    return denom > 0 ? (double)c->review_tp / (double)denom : 1.0;
}

static size_t min3(size_t a, size_t b, size_t c) {
    size_t m = a < b ? a : b;
    return m < c ? m : c;
}

double se_eval_cer(const char *ref, const char *hyp) {
    size_t n = ref ? strlen(ref) : 0;
    size_t m = hyp ? strlen(hyp) : 0;
    if (n == 0) return m == 0 ? 0.0 : 1.0;
    size_t *prev = malloc((m + 1) * sizeof(size_t));
    size_t *curr = malloc((m + 1) * sizeof(size_t));
    if (!prev || !curr) { free(prev); free(curr); return 1.0; }
    for (size_t j = 0; j <= m; ++j) prev[j] = j;
    for (size_t i = 1; i <= n; ++i) {
        curr[0] = i;
        for (size_t j = 1; j <= m; ++j) {
            size_t cost = (ref[i - 1] == hyp[j - 1]) ? 0 : 1;
            curr[j] = min3(prev[j] + 1, curr[j - 1] + 1, prev[j - 1] + cost);
        }
        size_t *tmp = prev; prev = curr; curr = tmp;
    }
    double cer = (double)prev[m] / (double)n;
    free(prev);
    free(curr);
    return cer;
}

static size_t split_words(const char *s, const char **starts, size_t *lens, size_t cap) {
    size_t count = 0;
    const char *p = s ? s : "";
    while (*p && count < cap) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        starts[count] = st;
        lens[count] = (size_t)(p - st);
        count++;
    }
    return count;
}

double se_eval_wer(const char *ref, const char *hyp) {
    const char *rw[256], *hw[256];
    size_t rl[256], hl[256];
    size_t n = split_words(ref, rw, rl, 256);
    size_t m = split_words(hyp, hw, hl, 256);
    if (n == 0) return m == 0 ? 0.0 : 1.0;
    size_t *prev = malloc((m + 1) * sizeof(size_t));
    size_t *curr = malloc((m + 1) * sizeof(size_t));
    if (!prev || !curr) { free(prev); free(curr); return 1.0; }
    for (size_t j = 0; j <= m; ++j) prev[j] = j;
    for (size_t i = 1; i <= n; ++i) {
        curr[0] = i;
        for (size_t j = 1; j <= m; ++j) {
            size_t cost = (rl[i - 1] == hl[j - 1] &&
                           memcmp(rw[i - 1], hw[j - 1], rl[i - 1]) == 0) ? 0 : 1;
            curr[j] = min3(prev[j] + 1, curr[j - 1] + 1, prev[j - 1] + cost);
        }
        size_t *tmp = prev; prev = curr; curr = tmp;
    }
    double wer = (double)prev[m] / (double)n;
    free(prev);
    free(curr);
    return wer;
}
