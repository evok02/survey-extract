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

static int median_of(int *vals, size_t n) {
    qsort(vals, n, sizeof(int), cmp_int);
    return vals[n / 2];
}

static void emit_generic_q(FILE *fp, int *qnum, const se_rect_t *arr, size_t n) {
    if (n == 0) return;
    if (n == 1) {
        fprintf(fp, "      - id: Q%d\n        type: multi_choice\n        options:\n", (*qnum)++);
        fprintf(fp, "          - {value: \"1\", region: [%d, %d, %d, %d], kind: checkbox}\n",
                arr[0].x, arr[0].y, arr[0].w, arr[0].h);
        return;
    }
    fprintf(fp, "      - id: Q%d\n        type: single_choice\n        options:\n", (*qnum)++);
    for (size_t c = 0; c < n; ++c) {
        fprintf(fp, "          - {value: \"opt_%zu\", region: [%d, %d, %d, %d], kind: checkbox}\n",
                c + 1, arr[c].x, arr[c].y, arr[c].w, arr[c].h);
    }
}

static se_status_t emit_page_questions(FILE *fp, size_t page_idx, const se_box_list_t *boxes,
                                       int img_w, int img_h, int *qnum) {
    fprintf(fp, "  - index: %zu\n    size: [%d, %d]\n    questions:\n", page_idx, img_w, img_h);
    if (!boxes || boxes->count == 0) return SE_OK;

    se_rect_t *sorted = malloc(boxes->count * sizeof(se_rect_t));
    if (!sorted) return SE_ERR_NOMEM;
    memcpy(sorted, boxes->boxes, boxes->count * sizeof(se_rect_t));
    qsort(sorted, boxes->count, sizeof(se_rect_t), cmp_y);

    int y_tol = img_h / 120;
    if (y_tol < 8) y_tol = 8;

    for (size_t i = 0; i < boxes->count;) {
        size_t j = i + 1;
        while (j < boxes->count && sorted[j].y - sorted[i].y <= y_tol) j++;
        size_t cnt = j - i;
        qsort(sorted + i, cnt, sizeof(se_rect_t), cmp_x);

        int row_w = sorted[i].w;
        int min_opt_gap = row_w > 0 ? row_w + row_w / 3 : 16;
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
                emit_generic_q(fp, qnum, row + start, c - start);
                start = c;
            }
        }
        emit_generic_q(fp, qnum, row + start, nr - start);
        i = j;
    }
    free(sorted);
    return SE_OK;
}

se_status_t se_layout_write_generic_yaml_pages(const char *path, const se_box_list_t *pages,
                                               const int *widths, const int *heights,
                                               size_t page_count) {
    if (!path || !pages || !widths || !heights || page_count == 0) return SE_ERR_INVALID_ARG;
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return SE_ERR_IO;
    fprintf(fp, "survey_id: auto_detected_v1\nlanguages: [deu, eng]\npages:\n");
    int qnum = 1;
    se_status_t st = SE_OK;
    for (size_t p = 0; p < page_count; ++p) {
        if (widths[p] <= 0 || heights[p] <= 0) { st = SE_ERR_INVALID_ARG; break; }
        st = emit_page_questions(fp, p, &pages[p], widths[p], heights[p], &qnum);
        if (st != SE_OK) break;
    }
    fclose(fp);
    return st;
}

se_status_t se_layout_write_generic_yaml(const char *path, const se_box_list_t *boxes,
                                         int img_w, int img_h) {
    if (!boxes || boxes->count == 0) return SE_ERR_INVALID_ARG;
    return se_layout_write_generic_yaml_pages(path, boxes, &img_w, &img_h, 1);
}
