#include "survey_extract/pipeline.h"
#include <math.h>
#include <string.h>

static uint8_t sample_luma(const se_image_t *img, int pos_x, int pos_y) {
    const uint8_t *pixel = img->data + pos_y * img->stride + pos_x * img->channels;
    if (img->channels == 1) return pixel[0];
    return (uint8_t)((77 * pixel[0] + 150 * pixel[1] + 29 * pixel[2]) >> 8);
}

/* Sweeps 7 shallow angles across the middle of box to detect lines crossing past both sides. */
static bool detect_strikethrough(const se_image_t *img, se_rect_t box) {
    int ext = box.w / 5;
    if (ext < 6) ext = 6;
    int x_start = box.x - ext;
    int x_end = box.x + box.w + ext;
    int y_lo = box.y + box.h / 4;
    int y_hi = box.y + (box.h * 3) / 4;
    double center_x = box.x + 0.5 * box.w;
    static const double k_slopes[7] = {-0.26, -0.17, -0.09, 0.0, 0.09, 0.17, 0.26};

    for (int slope_idx = 0; slope_idx < 7; ++slope_idx) {
        double slope = k_slopes[slope_idx];
        for (int y_center = y_lo; y_center <= y_hi; ++y_center) {
            int hits_in = 0, tot_in = 0;
            int hits_out = 0, tot_out = 0;
            for (int pos_x = x_start; pos_x < x_end; ++pos_x) {
                int pos_y = y_center + (int)floor((pos_x - center_x) * slope + 0.5);
                if (pos_x < 0 || pos_x >= img->width || pos_y < 0 || pos_y >= img->height) continue;
                bool dark = sample_luma(img, pos_x, pos_y) < 180;
                if (pos_x >= box.x + 2 && pos_x < box.x + box.w - 2) {
                    tot_in++;
                    if (dark) hits_in++;
                } else if (pos_x < box.x - 1 || pos_x >= box.x + box.w + 1) {
                    tot_out++;
                    if (dark) hits_out++;
                }
            }
            if (tot_in > 0 && tot_out >= 6 &&
                (double)hits_in / (double)tot_in >= 0.72 &&
                (double)hits_out / (double)tot_out >= 0.60) {
                return true;
            }
        }
    }
    return false;
}

/* Estimates blank-paper brightness (90th percentile luma) from a subsampled page histogram. */
uint8_t se_omr_estimate_page_bg(const se_image_t *img) {
    if (!img || !img->data) return 245;
    size_t hist[256] = {0}, total = 0;
    int step_y = img->height > 400 ? 4 : 1, step_x = img->width > 400 ? 4 : 1;
    for (int pos_y = 0; pos_y < img->height; pos_y += step_y) {
        for (int pos_x = 0; pos_x < img->width; pos_x += step_x) {
            hist[sample_luma(img, pos_x, pos_y)]++;
            total++;
        }
    }
    size_t target = (total * 90) / 100, acc = 0;
    for (int i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc >= target) return (uint8_t)i;
    }
    return 245;
}

/* Scores a checkbox interior (inset 20% from borders) against bg_luma for fill, strike, and confidence. */
se_status_t se_omr_score_box_adaptive(const se_image_t *img, se_rect_t box,
                                      uint8_t bg_luma, se_omr_score_t *out) {
    if (!img || !img->data || !out || box.w <= 0 || box.h <= 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    int min_dim = box.w < box.h ? box.w : box.h;
    int inset = min_dim / 5;
    if (inset < 2) inset = 2;
    if (inset * 2 >= min_dim) inset = min_dim / 4;

    int min_x = box.x + inset, min_y = box.y + inset;
    int max_x = box.x + box.w - inset, max_y = box.y + box.h - inset;
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x > img->width) max_x = img->width;
    if (max_y > img->height) max_y = img->height;
    if (max_x <= min_x || max_y <= min_y) return SE_ERR_INVALID_ARG;

    int thr = (int)bg_luma - 45;
    if (thr < 140) thr = 140;
    if (thr > 215) thr = 215;

    size_t dark = 0, total = 0;
    double ink_sum = 0.0;
    for (int pos_y = min_y; pos_y < max_y; ++pos_y) {
        for (int pos_x = min_x; pos_x < max_x; ++pos_x) {
            uint8_t lum = sample_luma(img, pos_x, pos_y);
            total++;
            if ((int)lum < thr) {
                dark++;
                double delta = (double)(bg_luma > lum ? bg_luma - lum : 0)
                               / (double)(bg_luma > 0 ? bg_luma : 1);
                ink_sum += delta;
            }
        }
    }
    double ratio = total > 0 ? (double)dark / (double)total : 0.0;
    double strength = dark > 0 ? ink_sum / (double)dark : 0.0;
    out->fill_ratio = ratio;
    out->marked = ratio >= 0.14;
    out->struck_through = out->marked && box.w >= 18 && box.h >= 18 && detect_strikethrough(img, box);
    out->confidence = out->marked ? (0.5 + 0.5 * strength) : (1.0 - ratio);
    if (out->struck_through) out->confidence *= 0.35;
    if (out->confidence > 1.0) out->confidence = 1.0;
    if (out->confidence < 0.0) out->confidence = 0.0;
    return SE_OK;
}

se_status_t se_omr_score_box(const se_image_t *img, se_rect_t box, se_omr_score_t *out) {
    return se_omr_score_box_adaptive(img, box, 245, out);
}
