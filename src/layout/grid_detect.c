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
        se_rect_t row[64];
        size_t nr = 0;
        for (size_t c = 0; c < cnt && nr < 64; ++c) {
            if (nr == 0 || (sorted[i + c].x - row[nr - 1].x) >= min_opt_gap) {
                row[nr++] = sorted[i + c];
            }
        }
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
