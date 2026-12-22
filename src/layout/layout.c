#include "survey_extract/layout.h"
#include <stdlib.h>
#include <string.h>

static uint8_t luma_at(const se_image_t *img, int pos_x, int pos_y) {
    const uint8_t *pixel = img->data + pos_y * img->stride + pos_x * img->channels;
    if (img->channels == 1) return pixel[0];
    return (uint8_t)((77 * pixel[0] + 150 * pixel[1] + 29 * pixel[2]) >> 8);
}

static bool corner_dark(const uint8_t *mask, int width, int height, int center_x, int center_y) {
    for (int offset_y = -1; offset_y <= 1; ++offset_y) {
        int pos_y = center_y + offset_y;
        if (pos_y < 0 || pos_y >= height) continue;
        for (int offset_x = -1; offset_x <= 1; ++offset_x) {
            int pos_x = center_x + offset_x;
            if (pos_x >= 0 && pos_x < width && mask[pos_y * width + pos_x])
                return true;
        }
    }
    return false;
}

/* Verifies all 4 rectangle edges (>=60% dark in a 3-px band) and >=3 dark corners. */
static bool has_box_borders(const uint8_t *mask, int width, int height,
                            int min_x, int min_y, int max_x, int max_y) {
    int box_w = max_x - min_x + 1, box_h = max_y - min_y + 1;
    int top = 0, bot = 0, left = 0, right = 0;

    for (int pos_x = min_x; pos_x <= max_x; ++pos_x) {
        if (mask[min_y * width + pos_x] || (min_y + 1 < height && mask[(min_y + 1) * width + pos_x]) ||
            (min_y + 2 < height && mask[(min_y + 2) * width + pos_x])) top++;
        if (mask[max_y * width + pos_x] || (max_y > 0 && mask[(max_y - 1) * width + pos_x]) ||
            (max_y > 1 && mask[(max_y - 2) * width + pos_x])) bot++;
    }

    for (int pos_y = min_y; pos_y <= max_y; ++pos_y) {
        if (mask[pos_y * width + min_x] || (min_x + 1 < width && mask[pos_y * width + (min_x + 1)]) ||
            (min_x + 2 < width && mask[pos_y * width + (min_x + 2)])) left++;
        if (mask[pos_y * width + max_x] || (max_x > 0 && mask[pos_y * width + (max_x - 1)]) ||
            (max_x > 1 && mask[pos_y * width + (max_x - 2)])) right++;
    }

    int edges = (top * 100 >= box_w * 60) + (bot * 100 >= box_w * 60)
              + (left * 100 >= box_h * 60) + (right * 100 >= box_h * 60);

    if (edges < 4) return false;

    int corners = corner_dark(mask, width, height, min_x + 1, min_y + 1)
                + corner_dark(mask, width, height, max_x - 1, min_y + 1)
                + corner_dark(mask, width, height, min_x + 1, max_y - 1)
                + corner_dark(mask, width, height, max_x - 1, max_y - 1);
    return corners >= 3;
}

static se_status_t push_box(se_box_list_t *list, se_rect_t rect) {
    se_rect_t *tmp = realloc(list->boxes, (list->count + 1) * sizeof(se_rect_t));
    if (!tmp) return SE_ERR_NOMEM;
    list->boxes = tmp;
    list->boxes[list->count++] = rect;
    return SE_OK;
}

/* Traces 4-connected dark blobs via iterative DFS and keeps square, hollow, bordered checkboxes. */
se_status_t se_layout_detect_checkboxes(const se_image_t *img, se_box_list_t *out) {
    if (!img || !img->data || !out) return SE_ERR_INVALID_ARG;
    out->boxes = NULL;
    out->count = 0;
    int width = img->width, height = img->height;
    size_t num_pixels = (size_t)width * (size_t)height;
    uint8_t *state = calloc(num_pixels, 1); /* bit 0: dark mask, bit 1: visited */
    size_t stack_cap = 16384;
    int *stack = malloc(stack_cap * sizeof(int));

    if (!state || !stack) {
        free(state); free(stack);
        return SE_ERR_NOMEM;
    }

    if (img->channels == 1) {
        for (int pos_y = 0; pos_y < height; ++pos_y) {
            const uint8_t *row = img->data + (size_t)pos_y * (size_t)img->stride;
            uint8_t *state_row = state + (size_t)pos_y * (size_t)width;
            for (int pos_x = 0; pos_x < width; ++pos_x) {
                if (row[pos_x] < 175) state_row[pos_x] = 1;
            }
        }
    } else {
        for (int pos_y = 0; pos_y < height; ++pos_y) {
            uint8_t *state_row = state + (size_t)pos_y * (size_t)width;
            for (int pos_x = 0; pos_x < width; ++pos_x) {
                if (luma_at(img, pos_x, pos_y) < 175) state_row[pos_x] = 1;
            }
        }
    }

    int min_sz = width / 105;
    int max_sz = width / 35;
    if (min_sz < 10) min_sz = 10;
    if (max_sz < 50) max_sz = 50;

    static const int step_x[4] = {1, -1, 0, 0};
    static const int step_y[4] = {0, 0, 1, -1};

    for (int pos_y = 0; pos_y < height; ++pos_y) {
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            size_t idx = (size_t)pos_y * (size_t)width + (size_t)pos_x;
            if ((state[idx] & 3) != 1) continue;
            size_t top = 0;
            stack[top++] = (int)idx;
            state[idx] |= 2;
            int min_x = pos_x, max_x = pos_x, min_y = pos_y, max_y = pos_y, cnt = 0;
            while (top > 0) {
                int cur = stack[--top];
                int cur_x = cur % width, cur_y = cur / width;
                cnt++;
                if (cur_x < min_x) min_x = cur_x;
                if (cur_x > max_x) max_x = cur_x;
                if (cur_y < min_y) min_y = cur_y;
                if (cur_y > max_y) max_y = cur_y;
                for (int dir = 0; dir < 4; ++dir) {
                    int next_x = cur_x + step_x[dir], next_y = cur_y + step_y[dir];
                    if (next_x < 0 || next_x >= width || next_y < 0 || next_y >= height) continue;
                    size_t next_idx = (size_t)next_y * (size_t)width + (size_t)next_x;
                    if ((state[next_idx] & 3) == 1) {
                        state[next_idx] |= 2;
                        if (top == stack_cap) {
                            size_t new_cap = stack_cap * 2;
                            int *new_stack = realloc(stack, new_cap * sizeof(int));
                            if (!new_stack) {
                                free(state); free(stack);
                                se_box_list_free(out);
                                return SE_ERR_NOMEM;
                            }
                            stack = new_stack;
                            stack_cap = new_cap;
                        }
                        stack[top++] = (int)next_idx;
                    }
                }
            }
            int box_w = max_x - min_x + 1, box_h = max_y - min_y + 1;
            if (box_w >= min_sz && box_w <= max_sz && box_h >= min_sz && box_h <= max_sz &&
                box_w * 100 >= box_h * 80 && box_h * 100 >= box_w * 80 &&
                cnt < box_w * box_h * 80 / 100 &&
                has_box_borders(state, width, height, min_x, min_y, max_x, max_y)) {
                if (push_box(out, (se_rect_t){min_x, min_y, box_w, box_h}) != SE_OK) {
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
