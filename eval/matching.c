#include "eval.h"
#include <float.h>
#include <stdlib.h>

se_status_t se_eval_hungarian_max(const double *score_matrix, size_t rows, size_t cols,
                                  int *assign_out, double *total_out) {
    if (!score_matrix || !assign_out || rows == 0 || cols == 0 || rows > cols) {
        return SE_ERR_INVALID_ARG;
    }
    size_t n = rows, m = cols;
    double *u = calloc(n + 1, sizeof(double));
    double *v = calloc(m + 1, sizeof(double));
    size_t *p = calloc(m + 1, sizeof(size_t));
    size_t *way = calloc(m + 1, sizeof(size_t));
    double *minv = malloc((m + 1) * sizeof(double));
    bool *used = malloc((m + 1) * sizeof(bool));
    if (!u || !v || !p || !way || !minv || !used) {
        free(u); free(v); free(p); free(way); free(minv); free(used);
        return SE_ERR_NOMEM;
    }

    for (size_t i = 1; i <= n; ++i) {
        p[0] = i;
        size_t j0 = 0;
        for (size_t j = 0; j <= m; ++j) {
            minv[j] = DBL_MAX;
            used[j] = false;
        }
        do {
            used[j0] = true;
            size_t i0 = p[j0], j1 = 0;
            double delta = DBL_MAX;
            for (size_t j = 1; j <= m; ++j) {
                if (!used[j]) {
                    double cur = -score_matrix[(i0 - 1) * m + (j - 1)] - u[i0] - v[j];
                    if (cur < minv[j]) {
                        minv[j] = cur;
                        way[j] = j0;
                    }
                    if (minv[j] < delta) {
                        delta = minv[j];
                        j1 = j;
                    }
                }
            }
            for (size_t j = 0; j <= m; ++j) {
                if (used[j]) {
                    u[p[j]] += delta;
                    v[j] -= delta;
                } else {
                    minv[j] -= delta;
                }
            }
            j0 = j1;
        } while (p[j0] != 0);
        do {
            size_t j1 = way[j0];
            p[j0] = p[j1];
            j0 = j1;
        } while (j0 != 0);
    }

    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) assign_out[i] = -1;
    for (size_t j = 1; j <= m; ++j) {
        if (p[j] > 0) {
            assign_out[p[j] - 1] = (int)(j - 1);
            sum += score_matrix[(p[j] - 1) * m + (j - 1)];
        }
    }
    if (total_out) *total_out = sum;

    free(u); free(v); free(p); free(way); free(minv); free(used);
    return SE_OK;
}
