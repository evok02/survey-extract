#include "survey_extract/layout.h"
#include <stdlib.h>
#include <string.h>

static uint8_t luma_at(const se_image_t *img, int x, int y) {
    const uint8_t *p = img->data + y * img->stride + x * img->channels;
    if (img->channels == 1) return p[0];
    return (uint8_t)((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
}

static bool corner_dark(const uint8_t *mask, int w, int h, int cx, int cy) {
    for (int dy = -1; dy <= 1; ++dy) {
        int y = cy + dy;
        if (y < 0 || y >= h) continue;
        for (int dx = -1; dx <= 1; ++dx) {
            int x = cx + dx;
            if (x >= 0 && x < w && mask[y * w + x])
                return true;
        }
    }
    return false;
}

/* Verifies all 4 rectangle edges (>=60% dark in a 3-px band) and >=3 dark corners. */
static bool has_box_borders(const uint8_t *mask, int w, int h, int x0, int y0, int x1, int y1) {
    int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    int top = 0, bot = 0, left = 0, right = 0;

    for (int x = x0; x <= x1; ++x) {
        if (mask[y0 * w + x] || (y0 + 1 < h && mask[(y0 + 1) * w + x]) ||
            (y0 + 2 < h && mask[(y0 + 2) * w + x])) top++;
        if (mask[y1 * w + x] || (y1 > 0 && mask[(y1 - 1) * w + x]) ||
            (y1 > 1 && mask[(y1 - 2) * w + x])) bot++;
    }

    for (int y = y0; y <= y1; ++y) {
        if (mask[y * w + x0] || (x0 + 1 < w && mask[y * w + (x0 + 1)]) ||
            (x0 + 2 < w && mask[y * w + (x0 + 2)])) left++;
        if (mask[y * w + x1] || (x1 > 0 && mask[y * w + (x1 - 1)]) ||
            (x1 > 1 && mask[y * w + (x1 - 2)])) right++;
    }

    int edges = (top * 100 >= bw * 60) + (bot * 100 >= bw * 60)
              + (left * 100 >= bh * 60) + (right * 100 >= bh * 60);

    if (edges < 4) return false;

    int corners = corner_dark(mask, w, h, x0 + 1, y0 + 1) + corner_dark(mask, w, h, x1 - 1, y0 + 1)
                + corner_dark(mask, w, h, x0 + 1, y1 - 1) + corner_dark(mask, w, h, x1 - 1, y1 - 1);
    return corners >= 3;
}

static se_status_t push_box(se_box_list_t *list, se_rect_t r) {
    se_rect_t *tmp = realloc(list->boxes, (list->count + 1) * sizeof(se_rect_t));
    if (!tmp) return SE_ERR_NOMEM;
    list->boxes = tmp;
    list->boxes[list->count++] = r;
    return SE_OK;
}

/* Traces 4-connected dark blobs via iterative DFS and keeps square, hollow, bordered checkboxes. */
se_status_t se_layout_detect_checkboxes(const se_image_t *img, se_box_list_t *out) {
    if (!img || !img->data || !out) return SE_ERR_INVALID_ARG;
    out->boxes = NULL;
    out->count = 0;
    int w = img->width, h = img->height;
    size_t npix = (size_t)w * (size_t)h;
    uint8_t *state = calloc(npix, 1); /* bit 0: dark mask, bit 1: visited */
    size_t stack_cap = 16384;
    int *stack = malloc(stack_cap * sizeof(int));

    if (!state || !stack) {
        free(state); free(stack);
        return SE_ERR_NOMEM;
    }

    if (img->channels == 1) {
        for (int y = 0; y < h; ++y) {
            const uint8_t *row = img->data + (size_t)y * (size_t)img->stride;
            uint8_t *srow = state + (size_t)y * (size_t)w;
            for (int x = 0; x < w; ++x) {
                if (row[x] < 175) srow[x] = 1;
            }
        }
    } else {
        for (int y = 0; y < h; ++y) {
            uint8_t *srow = state + (size_t)y * (size_t)w;
            for (int x = 0; x < w; ++x) {
                if (luma_at(img, x, y) < 175) srow[x] = 1;
            }
        }
    }

    int min_sz = w / 105;
    int max_sz = w / 35;
    if (min_sz < 10) min_sz = 10;
    if (max_sz < 50) max_sz = 50;

    static const int dx[4] = {1, -1, 0, 0};
    static const int dy[4] = {0, 0, 1, -1};

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t idx = (size_t)y * (size_t)w + (size_t)x;
            if ((state[idx] & 3) != 1) continue;
            size_t top = 0;
            stack[top++] = (int)idx;
            state[idx] |= 2;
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
                    if ((state[ni] & 3) == 1) {
                        state[ni] |= 2;
                        if (top == stack_cap) {
                            size_t ncap = stack_cap * 2;
                            int *nstk = realloc(stack, ncap * sizeof(int));
                            if (!nstk) {
                                free(state); free(stack);
                                se_box_list_free(out);
                                return SE_ERR_NOMEM;
                            }
                            stack = nstk;
                            stack_cap = ncap;
                        }
                        stack[top++] = (int)ni;
                    }
                }
            }
            int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
            if (bw >= min_sz && bw <= max_sz && bh >= min_sz && bh <= max_sz &&
                bw * 100 >= bh * 80 && bh * 100 >= bw * 80 &&
                cnt < bw * bh * 80 / 100 && has_box_borders(state, w, h, x0, y0, x1, y1)) {
                if (push_box(out, (se_rect_t){x0, y0, bw, bh}) != SE_OK) {
                    free(state); free(stack);
                    se_box_list_free(out);
                    return SE_ERR_NOMEM;
                }
            }
        }
    }

    free(state);
    free(stack);
    return SE_OK;
}

void se_box_list_free(se_box_list_t *list) {
    if (!list) return;
    free(list->boxes);
    list->boxes = NULL;
    list->count = 0;
}
