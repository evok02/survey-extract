#include "survey_extract/pipeline.h"
#include <math.h>
#include <string.h>

static uint8_t sample_luma(const se_image_t *img, int x, int y) {
    const uint8_t *p = img->data + y * img->stride + x * img->channels;
    if (img->channels == 1) return p[0];
    return (uint8_t)((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
}

static bool detect_strikethrough(const se_image_t *img, se_rect_t box) {
    int ext = box.w / 6;
    if (ext < 4) ext = 4;
    int x_start = box.x - ext;
    int x_end = box.x + box.w + ext;
    int y_lo = box.y + box.h / 4;
    int y_hi = box.y + (box.h * 3) / 4;
    double cx = box.x + 0.5 * box.w;
    static const double k_slopes[7] = {-0.26, -0.17, -0.09, 0.0, 0.09, 0.17, 0.26};

    for (int si = 0; si < 7; ++si) {
        double m = k_slopes[si];
        for (int yc = y_lo; yc <= y_hi; ++yc) {
            int hits_in = 0, tot_in = 0;
            int hits_out = 0, tot_out = 0;
            for (int x = x_start; x < x_end; ++x) {
                int y = yc + (int)floor((x - cx) * m + 0.5);
                if (x < 0 || x >= img->width || y < 0 || y >= img->height) continue;
                bool dark = sample_luma(img, x, y) < 180;
                if (x >= box.x + 2 && x < box.x + box.w - 2) {
                    tot_in++;
                    if (dark) hits_in++;
                } else if (x < box.x - 1 || x >= box.x + box.w + 1) {
                    tot_out++;
                    if (dark) hits_out++;
                }
            }
            if (tot_in > 0 && tot_out > 0 &&
                (double)hits_in / (double)tot_in >= 0.72 &&
                (double)hits_out / (double)tot_out >= 0.50) {
                return true;
            }
        }
    }
    return false;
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
    out->struck_through = out->marked && detect_strikethrough(img, box);
    out->confidence = out->marked ? (0.5 + 0.5 * strength) : (1.0 - ratio);
    if (out->struck_through) out->confidence *= 0.35;
    if (out->confidence > 1.0) out->confidence = 1.0;
    if (out->confidence < 0.0) out->confidence = 0.0;
    return SE_OK;
}
