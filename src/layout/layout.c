#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include <stdlib.h>
#include <string.h>

static uint8_t luma_at(const se_image_t *img, int x, int y) {
    const uint8_t *p = img->data + y * img->stride + x * img->channels;
    if (img->channels == 1) return p[0];
    return (uint8_t)((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
}

static bool has_box_borders(const uint8_t *mask, int w, int h, int x0, int y0, int x1, int y1) {
    int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    int top = 0, bot = 0, left = 0, right = 0;
    for (int x = x0; x <= x1; ++x) {
        if (mask[y0 * w + x] || (y0 + 1 < h && mask[(y0 + 1) * w + x])) top++;
        if (mask[y1 * w + x] || (y1 > 0 && mask[(y1 - 1) * w + x])) bot++;
    }
    for (int y = y0; y <= y1; ++y) {
        if (mask[y * w + x0] || (x0 + 1 < w && mask[y * w + (x0 + 1)])) left++;
        if (mask[y * w + x1] || (x1 > 0 && mask[y * w + (x1 - 1)])) right++;
    }
    int good = (top * 100 >= bw * 55) + (bot * 100 >= bw * 55)
             + (left * 100 >= bh * 55) + (right * 100 >= bh * 55);
    return good >= 3;
}

static se_status_t push_box(se_box_list_t *list, se_rect_t r) {
    se_rect_t *tmp = realloc(list->boxes, (list->count + 1) * sizeof(se_rect_t));
    if (!tmp) return SE_ERR_NOMEM;
    list->boxes = tmp;
    list->boxes[list->count++] = r;
    return SE_OK;
}

se_status_t se_layout_detect_checkboxes(const se_image_t *img, se_box_list_t *out) {
    if (!img || !img->data || !out) return SE_ERR_INVALID_ARG;
    out->boxes = NULL;
    out->count = 0;
    int w = img->width, h = img->height;
    size_t npix = (size_t)w * (size_t)h;
    uint8_t *mask = calloc(npix, 1);
    uint8_t *vis = calloc(npix, 1);
    int *stack = malloc(npix * sizeof(int));
    if (!mask || !vis || !stack) {
        free(mask); free(vis); free(stack);
        return SE_ERR_NOMEM;
    }

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (luma_at(img, x, y) < 175) mask[(size_t)y * (size_t)w + (size_t)x] = 1;
        }
    }

    int min_sz = w / 105;
    int max_sz = w / 34;
    if (min_sz < 10) min_sz = 10;
    if (max_sz < 48) max_sz = 48;

    static const int dx[4] = {1, -1, 0, 0};
    static const int dy[4] = {0, 0, 1, -1};

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t idx = (size_t)y * (size_t)w + (size_t)x;
            if (!mask[idx] || vis[idx]) continue;
            int top = 0;
            stack[top++] = (int)idx;
            vis[idx] = 1;
            int x0 = x, x1 = x, y0 = y, y1 = y, cnt = 0;
            while (top > 0) {
                int cur = stack[--top];
                int cx = cur % w, cy = cur / w;
                cnt++;
                if (cx < x0) x0 = cx;
                if (cx > x1) x1 = cx;
                if (cy < y0) y0 = cy;
                if (cy > y1) y1 = cy;
                for (int d = 0; d < 4; ++d) {
                    int nx = cx + dx[d], ny = cy + dy[d];
                    if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                    size_t ni = (size_t)ny * (size_t)w + (size_t)nx;
                    if (mask[ni] && !vis[ni]) {
                        vis[ni] = 1;
                        stack[top++] = (int)ni;
                    }
                }
            }
            int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
            if (bw >= min_sz && bw <= max_sz && bh >= min_sz && bh <= max_sz &&
                bw * 100 >= bh * 72 && bh * 100 >= bw * 72 &&
                cnt < bw * bh * 85 / 100 && has_box_borders(mask, w, h, x0, y0, x1, y1)) {
                if (push_box(out, (se_rect_t){x0, y0, bw, bh}) != SE_OK) {
                    free(mask); free(vis); free(stack);
                    se_box_list_free(out);
                    return SE_ERR_NOMEM;
                }
            }
        }
    }

    free(mask);
    free(vis);
    free(stack);
    return SE_OK;
}

void se_box_list_free(se_box_list_t *list) {
    if (!list) return;
    free(list->boxes);
    list->boxes = NULL;
    list->count = 0;
}

se_page_layout_t se_layout_classify_page(const se_box_list_t *boxes, int img_w, int img_h) {
    (void)img_h;
    if (!boxes || boxes->count < 20 || img_w <= 0) return SE_LAYOUT_UNKNOWN;
    int min_tbl = img_w / 72;
    size_t left = 0, right = 0;
    for (size_t i = 0; i < boxes->count; ++i) {
        se_rect_t b = boxes->boxes[i];
        if (b.w < min_tbl || b.h < min_tbl) continue;
        int cx = b.x + b.w / 2;
        if (cx * 100 < img_w * 48) left++;
        else right++;
    }
    if (left >= 60 && left > right * 2) return SE_LAYOUT_A_GRID;
    if (right >= 20 && right >= left) return SE_LAYOUT_B_FRONT;
    return SE_LAYOUT_UNKNOWN;
}

static int cmp_int_asc(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

se_status_t se_layout_snap_grid(const se_likert_grid_t *base, const se_box_list_t *page_boxes,
                                se_likert_grid_t *snapped) {
    if (!base || !base->valid || !snapped) return SE_ERR_INVALID_ARG;
    *snapped = *base;
    if (!page_boxes || page_boxes->count == 0) return SE_OK;

    int dxs[127], dys[127];
    size_t nd = 0;
    int search = base->ref_width / 40;
    if (search < 24) search = 24;

    for (int r = 0; r < 29; ++r) {
        for (int c = 0; c < base->cols_per_row[r]; ++c) {
            se_rect_t b = base->cells[r][c];
            int best_dist = search * search + 1;
            int best_dx = 0, best_dy = 0;
            for (size_t i = 0; i < page_boxes->count; ++i) {
                int ox = page_boxes->boxes[i].x - b.x;
                int oy = page_boxes->boxes[i].y - b.y;
                if (ox < -search || ox > search || oy < -search || oy > search) continue;
                int d2 = ox * ox + oy * oy;
                if (d2 < best_dist) { best_dist = d2; best_dx = ox; best_dy = oy; }
            }
            if (best_dist <= search * search && nd < 127) {
                dxs[nd] = best_dx;
                dys[nd] = best_dy;
                nd++;
            }
        }
    }

    int med_dx = 0, med_dy = 0;
    if (nd > 0) {
        qsort(dxs, nd, sizeof(int), cmp_int_asc);
        qsort(dys, nd, sizeof(int), cmp_int_asc);
        med_dx = dxs[nd / 2];
        med_dy = dys[nd / 2];
    }

    int snap_tol = base->ref_width / 220;
    if (snap_tol < 6) snap_tol = 6;
    for (int r = 0; r < 29; ++r) {
        for (int c = 0; c < base->cols_per_row[r]; ++c) {
            se_rect_t b = base->cells[r][c];
            b.x += med_dx;
            b.y += med_dy;
            int best_d2 = snap_tol * snap_tol + 1;
            se_rect_t chosen = b;
            for (size_t i = 0; i < page_boxes->count; ++i) {
                int ox = page_boxes->boxes[i].x - b.x;
                int oy = page_boxes->boxes[i].y - b.y;
                int d2 = ox * ox + oy * oy;
                if (d2 < best_d2 && page_boxes->boxes[i].w >= b.w * 75 / 100 &&
                    page_boxes->boxes[i].w <= b.w * 125 / 100) {
                    best_d2 = d2;
                    chosen = page_boxes->boxes[i];
                }
            }
            snapped->cells[r][c] = chosen;
        }
    }
    return SE_OK;
}

bool se_layout_is_blank_likert_page(const se_image_t *img, const se_likert_grid_t *grid) {
    if (!img || !img->data || !grid || !grid->valid) return true;
    int marked_rows = 0;
    for (int r = 0; r < 29; ++r) {
        bool row_has_mark = false;
        for (int c = 0; c < grid->cols_per_row[r]; ++c) {
            se_omr_score_t sc;
            if (se_omr_score_box(img, grid->cells[r][c], &sc) == SE_OK && sc.fill_ratio >= 0.11) {
                row_has_mark = true;
                break;
            }
        }
        if (row_has_mark) marked_rows++;
    }
    return marked_rows < 3;
}
