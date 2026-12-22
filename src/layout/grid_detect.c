#include "survey_extract/layout.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_y(const void *lhs, const void *rhs) {
    return ((const se_rect_t *)lhs)->y - ((const se_rect_t *)rhs)->y; 
}
static int cmp_x(const void *lhs, const void *rhs) {
    return ((const se_rect_t *)lhs)->x - ((const se_rect_t *)rhs)->x; 
}
static int cmp_int(const void *lhs, const void *rhs) {
    return *(const int *)lhs - *(const int *)rhs; 
}

static int median_of(int *vals, size_t count) {
    qsort(vals, count, sizeof(int), cmp_int);
    return vals[count / 2];
}

static void emit_generic_q(FILE *file, int *qnum, const se_rect_t *boxes, size_t count) {
    if (count == 0) return;
    if (count == 1) {
        fprintf(file, "      - id: Q%d\n        type: multi_choice\n        options:\n", (*qnum)++);
        fprintf(file, "          - {value: \"1\", region: [%d, %d, %d, %d], kind: checkbox}\n",
                boxes[0].x, boxes[0].y, boxes[0].w, boxes[0].h);
        return;
    }
    fprintf(file, "      - id: Q%d\n        type: single_choice\n        options:\n", (*qnum)++);
    for (size_t col = 0; col < count; ++col) {
        fprintf(file, "          - {value: \"opt_%zu\", region: [%d, %d, %d, %d], kind: checkbox}\n",
                col + 1, boxes[col].x, boxes[col].y, boxes[col].w, boxes[col].h);
    }
}

static se_status_t emit_page_questions(FILE *file, size_t page_idx, const se_box_list_t *boxes,
                                       int img_w, int img_h, int *qnum) {
    fprintf(file, "  - index: %zu\n    size: [%d, %d]\n    questions:\n", page_idx, img_w, img_h);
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
        size_t row_count = 0;
        for (size_t col = 0; col < cnt && row_count < 64; ++col) {
            if (row_count == 0 || (sorted[i + col].x - row[row_count - 1].x) >= min_opt_gap) {
                row[row_count++] = sorted[i + col];
            }
        }
        int gaps[64];
        size_t gap_count = 0;
        for (size_t col = 1; col < row_count; ++col) gaps[gap_count++] = row[col].x - row[col - 1].x;
        int gutter = img_w;
        if (gap_count >= 3) {
            int gsorted[64];
            memcpy(gsorted, gaps, gap_count * sizeof(int));
            int med = median_of(gsorted, gap_count);
            gutter = med * 16 / 10;
            if (gutter < img_w / 7) gutter = img_w / 7;
        }
        size_t start = 0;
        for (size_t col = 1; col < row_count; ++col) {
            if (row[col].x - row[col - 1].x > gutter) {
                emit_generic_q(file, qnum, row + start, col - start);
                start = col;
            }
        }
        emit_generic_q(file, qnum, row + start, row_count - start);
        i = j;
    }
    free(sorted);
    return SE_OK;
}

se_status_t se_layout_write_generic_yaml_pages(const char *path, const se_box_list_t *pages,
                                               const int *widths, const int *heights,
                                               size_t page_count) {
    if (!path || !pages || !widths || !heights || page_count == 0) return SE_ERR_INVALID_ARG;
    FILE *file = se_fopen_utf8(path, "wb");
    if (!file) return SE_ERR_IO;
    fprintf(file, "survey_id: auto_detected_v1\nlanguages: [deu, eng]\npages:\n");
    int qnum = 1;
    se_status_t status = SE_OK;
    for (size_t page_idx = 0; page_idx < page_count; ++page_idx) {
        if (widths[page_idx] <= 0 || heights[page_idx] <= 0) { status = SE_ERR_INVALID_ARG; break; }
        status = emit_page_questions(file, page_idx, &pages[page_idx],
                                     widths[page_idx], heights[page_idx], &qnum);
        if (status != SE_OK) break;
    }
    fclose(file);
    return status;
}

se_status_t se_layout_write_generic_yaml(const char *path, const se_box_list_t *boxes,
                                         int img_w, int img_h) {
    if (!boxes || boxes->count == 0) return SE_ERR_INVALID_ARG;
    return se_layout_write_generic_yaml_pages(path, boxes, &img_w, &img_h, 1);
}
