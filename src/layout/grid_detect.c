#include "survey_extract/layout.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_y(const void *a, const void *b) { return ((const se_rect_t *)a)->y - ((const se_rect_t *)b)->y; }
static int cmp_x(const void *a, const void *b) { return ((const se_rect_t *)a)->x - ((const se_rect_t *)b)->x; }
static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static int median_of(int *vals, size_t n) {
    qsort(vals, n, sizeof(int), cmp_int);
    return vals[n / 2];
}

typedef struct {
    se_rect_t items[8];
    int count;
    int y_med;
} raw_row_t;

static bool estimate_col_xs(const raw_row_t *rows, int r0, int r1, int ncols,
                            int *col_x, int *med_w, int *med_h) {
    int xs[5][32], ws[160], hs[160];
    size_t nc = 0, nwh = 0;
    for (int r = r0; r < r1; ++r) {
        if (rows[r].count != ncols) continue;
        for (int c = 0; c < ncols; ++c) {
            xs[c][nc] = rows[r].items[c].x;
            if (nwh < 160) { ws[nwh] = rows[r].items[c].w; hs[nwh] = rows[r].items[c].h; nwh++; }
        }
        nc++;
    }
    if (nc == 0 || nwh == 0) return false;
    for (int c = 0; c < ncols; ++c) col_x[c] = median_of(xs[c], nc);
    *med_w = median_of(ws, nwh);
    *med_h = median_of(hs, nwh);
    return true;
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
    int min_grid_box = img_w / 72;
    size_t nl = 0;
    for (size_t i = 0; i < boxes->count; ++i) {
        se_rect_t b = boxes->boxes[i];
        int cx = b.x + b.w / 2;
        if (b.w >= min_grid_box && b.h >= min_grid_box && cx * 100 < img_w * 48) left[nl++] = b;
    }
    if (nl < 40) { free(left); return SE_ERR_PARSE; }
    qsort(left, nl, sizeof(se_rect_t), cmp_y);

    int y_tol = img_h / 160;
    if (y_tol < 8) y_tol = 8;
    raw_row_t rows[36];
    int nrow = 0;
    size_t i = 0;
    while (i < nl && nrow < 36) {
        size_t j = i + 1;
        int y_ref = left[i].y;
        while (j < nl && (left[j].y - y_ref) <= y_tol) j++;
        size_t cnt = j - i;
        if (cnt >= 2 && cnt <= 6) {
            qsort(left + i, cnt, sizeof(se_rect_t), cmp_x);
            rows[nrow].count = (int)cnt;
            int ys[8];
            for (size_t c = 0; c < cnt; ++c) {
                rows[nrow].items[c] = left[i + c];
                ys[c] = left[i + c].y;
            }
            rows[nrow].y_med = median_of(ys, cnt);
            nrow++;
        }
        i = j;
    }
    free(left);
    if (nrow != 29) return SE_ERR_PARSE;

    int col4[5] = {0}, col5[5] = {0}, w4 = 22, h4 = 22, w5 = 22, h5 = 22;
    if (!estimate_col_xs(rows, 0, 18, 4, col4, &w4, &h4) ||
        !estimate_col_xs(rows, 18, 29, 5, col5, &w5, &h5)) {
        return SE_ERR_PARSE;
    }
    int x_tol = img_w / 45;
    for (int r = 0; r < 29; ++r) {
        int nc = r < 18 ? 4 : 5;
        const int *cx = r < 18 ? col4 : col5;
        int mw = r < 18 ? w4 : w5, mh = r < 18 ? h4 : h5;
        out->cols_per_row[r] = nc;
        for (int c = 0; c < nc; ++c) {
            se_rect_t chosen = {cx[c], rows[r].y_med, mw, mh};
            int best_dx = x_tol + 1;
            for (int k = 0; k < rows[r].count; ++k) {
                int adx = abs(rows[r].items[k].x - cx[c]);
                if (adx < best_dx) { best_dx = adx; chosen = rows[r].items[k]; }
            }
            out->cells[r][c] = chosen;
        }
    }
    out->valid = true;
    return SE_OK;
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

static void emit_generic_q(FILE *fp, int *qnum, const se_rect_t *arr, size_t n) {
    if (n == 0) return;
    fprintf(fp, "      - id: Q%d\n        type: single_choice\n        options:\n", (*qnum)++);
    for (size_t c = 0; c < n; ++c) {
        fprintf(fp, "          - {value: \"opt_%zu\", region: [%d, %d, %d, %d], kind: checkbox}\n",
                c + 1, arr[c].x, arr[c].y, arr[c].w, arr[c].h);
    }
}

se_status_t se_layout_write_generic_yaml(const char *path, const se_box_list_t *boxes,
                                         int img_w, int img_h) {
    if (!path || !boxes || boxes->count == 0 || img_w <= 0 || img_h <= 0) return SE_ERR_INVALID_ARG;
    int hist[128] = {0}, modal_w = 0, best_h = 0;
    for (size_t i = 0; i < boxes->count; ++i) {
        se_rect_t b = boxes->boxes[i];
        if (abs(b.w - b.h) <= 2 && b.w >= 14 && b.w < 126) {
            hist[b.w]++;
            int votes = hist[b.w - 1] + hist[b.w] + hist[b.w + 1];
            if (votes > best_h) { best_h = votes; modal_w = b.w; }
        }
    }
    se_rect_t *sorted = malloc(boxes->count * sizeof(se_rect_t));
    if (!sorted) return SE_ERR_NOMEM;
    size_t n = 0;
    for (size_t i = 0; i < boxes->count; ++i) {
        se_rect_t b = boxes->boxes[i];
        if (modal_w == 0 || (abs(b.w - modal_w) <= 2 && abs(b.h - modal_w) <= 2)) {
            sorted[n++] = b;
        }
    }
    if (n == 0) { memcpy(sorted, boxes->boxes, boxes->count * sizeof(se_rect_t)); n = boxes->count; }
    qsort(sorted, n, sizeof(se_rect_t), cmp_y);

    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) { free(sorted); return SE_ERR_IO; }
    fprintf(fp, "survey_id: auto_detected_v1\nlanguages: [deu, eng]\npages:\n  - index: 0\n"
                "    size: [%d, %d]\n    questions:\n", img_w, img_h);
    int y_tol = img_h / 120;
    if (y_tol < 8) y_tol = 8;
    int min_opt_gap = modal_w > 0 ? modal_w + modal_w / 3 : 20;
    int qnum = 1;
    for (size_t i = 0; i < n;) {
        size_t j = i + 1;
        while (j < n && sorted[j].y - sorted[i].y <= y_tol) j++;
        size_t cnt = j - i;
        qsort(sorted + i, cnt, sizeof(se_rect_t), cmp_x);
        /* Deduplicate boxes sitting unrealistically close (adjacent letter glyphs) */
        se_rect_t row[64];
        size_t nr = 0;
        for (size_t c = 0; c < cnt && nr < 64; ++c) {
            if (nr == 0 || (sorted[i + c].x - row[nr - 1].x) >= min_opt_gap) {
                row[nr++] = sorted[i + c];
            }
        }
        /* Split two-column rows wherever a horizontal gutter exceeds 1.6x median gap */
        int gaps[64];
        size_t ng = 0;
        for (size_t c = 1; c < nr; ++c) gaps[ng++] = row[c].x - row[c - 1].x;
        int gutter = img_w;
        if (ng >= 3) {
            int gsorted[64];
            memcpy(gsorted, gaps, ng * sizeof(int));
            int med = median_of(gsorted, ng);
            gutter = med * 16 / 10;
            if (gutter < img_w / 7) gutter = img_w / 7;
        }
        size_t start = 0;
        for (size_t c = 1; c < nr; ++c) {
            if (row[c].x - row[c - 1].x > gutter) {
                emit_generic_q(fp, &qnum, row + start, c - start);
                start = c;
            }
        }
        emit_generic_q(fp, &qnum, row + start, nr - start);
        i = j;
    }
    fclose(fp);
    free(sorted);
    return SE_OK;
}
