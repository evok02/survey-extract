#include "survey_extract/pipeline.h"
#include <string.h>

static uint8_t sample_luma(const se_image_t *img, int x, int y) {
    const uint8_t *p = img->data + y * img->stride + x * img->channels;
    if (img->channels == 1) return p[0];
    return (uint8_t)((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
}

se_status_t se_omr_score_box(const se_image_t *img, se_rect_t box, se_omr_score_t *out) {
    if (!img || !img->data || !out || box.w <= 0 || box.h <= 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    int min_dim = box.w < box.h ? box.w : box.h;
    int inset = min_dim / 5;
    if (inset < 2) inset = 2;
    if (inset * 2 >= min_dim) inset = min_dim / 4;

    int x0 = box.x + inset;
    int y0 = box.y + inset;
    int x1 = box.x + box.w - inset;
    int y1 = box.y + box.h - inset;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > img->width) x1 = img->width;
    if (y1 > img->height) y1 = img->height;
    if (x1 <= x0 || y1 <= y0) return SE_ERR_INVALID_ARG;

    size_t dark = 0, total = 0;
    double ink_sum = 0.0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            uint8_t lum = sample_luma(img, x, y);
            total++;
            if (lum < 200) {
                dark++;
                ink_sum += (double)(255 - lum) / 255.0;
            }
        }
    }
    double ratio = total > 0 ? (double)dark / (double)total : 0.0;
    double strength = dark > 0 ? ink_sum / (double)dark : 0.0;
    out->fill_ratio = ratio;
    out->marked = ratio >= 0.14;
    out->struck_through = false;
    out->confidence = out->marked ? (0.5 + 0.5 * strength) : (1.0 - ratio);
    if (out->confidence > 1.0) out->confidence = 1.0;
    if (out->confidence < 0.0) out->confidence = 0.0;
    return SE_OK;
}
