#include "eval.h"
#include <float.h>
#include <stdlib.h>

se_status_t se_eval_hungarian_max(const double *score_matrix, size_t rows, size_t cols,
                                  int *assign_out, double *total_out) {
    if (!score_matrix || !assign_out || rows == 0 || cols == 0 || rows > cols) {
        return SE_ERR_INVALID_ARG;
    }
    double *row_pot = calloc(rows + 1, sizeof(double));
    double *col_pot = calloc(cols + 1, sizeof(double));
    size_t *match_col = calloc(cols + 1, sizeof(size_t));
    size_t *way = calloc(cols + 1, sizeof(size_t));
    double *minv = malloc((cols + 1) * sizeof(double));
    bool *used = malloc((cols + 1) * sizeof(bool));
    if (!row_pot || !col_pot || !match_col || !way || !minv || !used) {
        free(row_pot); free(col_pot); free(match_col); free(way); free(minv); free(used);
        return SE_ERR_NOMEM;
    }

    for (size_t i = 1; i <= rows; ++i) {
        match_col[0] = i;
        size_t cur_col = 0;
        for (size_t j = 0; j <= cols; ++j) {
            minv[j] = DBL_MAX;
            used[j] = false;
        }
        do {
            used[cur_col] = true;
            size_t cur_row = match_col[cur_col], next_col = 0;
            double delta = DBL_MAX;
            for (size_t j = 1; j <= cols; ++j) {
                if (!used[j]) {
                    double cur = -score_matrix[(cur_row - 1) * cols + (j - 1)] - row_pot[cur_row] - col_pot[j];
                    if (cur < minv[j]) {
                        minv[j] = cur;
                        way[j] = cur_col;
                    }
                    if (minv[j] < delta) {
                        delta = minv[j];
                        next_col = j;
                    }
                }
            }
            for (size_t j = 0; j <= cols; ++j) {
                if (used[j]) {
                    row_pot[match_col[j]] += delta;
                    col_pot[j] -= delta;
                } else {
                    minv[j] -= delta;
                }
            }
            cur_col = next_col;
        } while (match_col[cur_col] != 0);
        do {
            size_t next_col = way[cur_col];
            match_col[cur_col] = match_col[next_col];
            cur_col = next_col;
        } while (cur_col != 0);
    }

    double sum = 0.0;
    for (size_t i = 0; i < rows; ++i) assign_out[i] = -1;
    for (size_t j = 1; j <= cols; ++j) {
        if (match_col[j] > 0) {
            assign_out[match_col[j] - 1] = (int)(j - 1);
            sum += score_matrix[(match_col[j] - 1) * cols + (j - 1)];
        }
    }
    if (total_out) *total_out = sum;

    free(row_pot); free(col_pot); free(match_col); free(way); free(minv); free(used);
    return SE_OK;
}
