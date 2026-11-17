#include "survey_extract/layout.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_y(const void *a, const void *b) {
    return ((const se_rect_t *)a)->y - ((const se_rect_t *)b)->y;
}

static int cmp_x(const void *a, const void *b) {
    return ((const se_rect_t *)a)->x - ((const se_rect_t *)b)->x;
}

static int cmp_int(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

se_status_t se_layout_extract_likert_grid(const se_box_list_t *boxes, int img_w, int img_h,
                                          se_likert_grid_t *out) {
    if (!boxes || !out || img_w <= 0 || img_h <= 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    out->ref_width = img_w;
    out->ref_height = img_h;
    if (boxes->count < 29) return SE_ERR_PARSE;

    se_rect_t *left = malloc(boxes->count * sizeof(se_rect_t));
    if (!left) return SE_ERR_NOMEM;
    size_t nl = 0;
    for (size_t i = 0; i < boxes->count; ++i) {
        int cx = boxes->boxes[i].x + boxes->boxes[i].w / 2;
        if (cx * 100 < img_w * 48) left[nl++] = boxes->boxes[i];
    }
    if (nl < 29) { free(left); return SE_ERR_PARSE; }
    qsort(left, nl, sizeof(se_rect_t), cmp_y);

    int y_tol = img_h / 160;
    if (y_tol < 8) y_tol = 8;

    int row_idx = 0;
    size_t i = 0;
    while (i < nl && row_idx < 29) {
        size_t j = i + 1;
        int y_ref = left[i].y;
        while (j < nl && (left[j].y - y_ref) <= y_tol) j++;
        size_t cnt = j - i;
        if (cnt == 4 || cnt == 5) {
            qsort(left + i, cnt, sizeof(se_rect_t), cmp_x);
            out->cols_per_row[row_idx] = (int)cnt;
            for (size_t c = 0; c < cnt; ++c) out->cells[row_idx][c] = left[i + c];
            row_idx++;
        }
        i = j;
    }
    free(left);
    if (row_idx != 29) return SE_ERR_PARSE;
    for (int r = 0; r < 18; ++r) if (out->cols_per_row[r] != 4) return SE_ERR_PARSE;
    for (int r = 18; r < 29; ++r) if (out->cols_per_row[r] != 5) return SE_ERR_PARSE;
    out->valid = true;
    return SE_OK;
}

static int median_of(int *vals, size_t n) {
    qsort(vals, n, sizeof(int), cmp_int);
    return vals[n / 2];
}

se_status_t se_layout_consensus_grid(const se_likert_grid_t *grids, size_t n,
                                     se_likert_grid_t *out) {
    if (!grids || !out || n == 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    int *buf = malloc(n * sizeof(int));
    if (!buf) return SE_ERR_NOMEM;

    size_t valid_cnt = 0;
    for (size_t i = 0; i < n; ++i) {
        if (grids[i].valid) {
            if (valid_cnt == 0) {
                out->ref_width = grids[i].ref_width;
                out->ref_height = grids[i].ref_height;
            }
            valid_cnt++;
        }
    }
    if (valid_cnt == 0) { free(buf); return SE_ERR_PARSE; }

    for (int r = 0; r < 29; ++r) {
        int ncols = r < 18 ? 4 : 5;
        out->cols_per_row[r] = ncols;
        for (int c = 0; c < ncols; ++c) {
            for (int f = 0; f < 4; ++f) {
                size_t k = 0;
                for (size_t i = 0; i < n; ++i) {
                    if (!grids[i].valid) continue;
                    se_rect_t b = grids[i].cells[r][c];
                    buf[k++] = (f == 0) ? b.x : (f == 1) ? b.y : (f == 2) ? b.w : b.h;
                }
                int m = median_of(buf, k);
                if (f == 0) out->cells[r][c].x = m;
                else if (f == 1) out->cells[r][c].y = m;
                else if (f == 2) out->cells[r][c].w = m;
                else out->cells[r][c].h = m;
            }
        }
    }
    free(buf);
    out->valid = true;
    return SE_OK;
}

se_status_t se_layout_write_grid_yaml(const char *path, const se_likert_grid_t *grid) {
    if (!path || !grid || !grid->valid) return SE_ERR_INVALID_ARG;
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return SE_ERR_IO;
    fprintf(fp, "survey_id: likert_auto_v1\nlanguages: [eng, deu]\npages:\n  - index: 0\n"
                "    size: [%d, %d]\n    questions:\n", grid->ref_width, grid->ref_height);
    for (int r = 0; r < 29; ++r) {
        char qid[24];
        if (r < 18) snprintf(qid, sizeof(qid), "B10_%d", 18 - r);
        else if (r < 26) snprintf(qid, sizeof(qid), "B9_%d", 8 - (r - 18));
        else snprintf(qid, sizeof(qid), "B8_%d", 3 - (r - 26));
        fprintf(fp, "      - id: %s\n        type: single_choice\n        options:\n", qid);
        int ncols = grid->cols_per_row[r];
        for (int c = 0; c < ncols; ++c) {
            se_rect_t b = grid->cells[r][c];
            fprintf(fp, "          - {value: \"%d\", region: [%d, %d, %d, %d], kind: checkbox}\n",
                    ncols - c, b.x, b.y, b.w, b.h);
        }
    }
    fclose(fp);
    return SE_OK;
}
