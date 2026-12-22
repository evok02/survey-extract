#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint8_t otsu_threshold(const se_image_t *gray) {
    size_t hist[256] = {0};
    size_t total = (size_t)gray->width * (size_t)gray->height;
    for (int y = 0; y < gray->height; ++y) {
        const uint8_t *row = gray->data + y * gray->stride;
        for (int x = 0; x < gray->width; ++x) hist[row[x]]++;
    }
    double sum = 0.0;
    for (int i = 0; i < 256; ++i) sum += (double)i * (double)hist[i];
    double sum_b = 0.0, max_var = -1.0;
    size_t w_b = 0;
    uint8_t best = 128;
    for (int t = 0; t < 256; ++t) {
        w_b += hist[t];
        if (w_b == 0) continue;
        size_t w_f = total - w_b;
        if (w_f == 0) break;
        sum_b += (double)t * (double)hist[t];
        double m_b = sum_b / (double)w_b;
        double m_f = (sum - sum_b) / (double)w_f;
        double diff = m_b - m_f;
        double var_between = (double)w_b * (double)w_f * diff * diff;
        if (var_between > max_var) {
            max_var = var_between;
            best = (uint8_t)t;
        }
    }
    return best;
}

/* Hybrid Otsu + Sauvola adaptive binarization (0 = ink, 255 = paper) using integral images. */
se_status_t se_preprocess_binarize(const se_image_t *src, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    se_image_t gray_buf = {0};
    const se_image_t *gray_img = src;
    if (src->channels != 1) {
        se_status_t status = se_image_to_gray(src, &gray_buf);
        if (status != SE_OK) return status;
        gray_img = &gray_buf;
    }
    se_status_t status = se_image_alloc(dst, gray_img->width, gray_img->height, 1);
    if (status != SE_OK) { se_image_free(&gray_buf); return status; }

    int width = gray_img->width, height = gray_img->height;
    size_t integ_w = (size_t)(width + 1);
    uint32_t *integ = calloc(integ_w * (size_t)(height + 1), sizeof(uint32_t));
    uint64_t *integ2 = calloc(integ_w * (size_t)(height + 1), sizeof(uint64_t));
    if (!integ || !integ2) {
        free(integ); free(integ2); se_image_free(&gray_buf); se_image_free(dst);
        return SE_ERR_NOMEM;
    }
    for (int pos_y = 0; pos_y < height; ++pos_y) {
        uint32_t row_sum = 0;
        uint64_t row_sum_sq = 0;
        const uint8_t *row = gray_img->data + pos_y * gray_img->stride;
        uint32_t *i_prev = integ + (size_t)pos_y * integ_w;
        uint32_t *i_cur = integ + (size_t)(pos_y + 1) * integ_w;
        uint64_t *i2_prev = integ2 + (size_t)pos_y * integ_w;
        uint64_t *i2_cur = integ2 + (size_t)(pos_y + 1) * integ_w;
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            uint32_t val = row[pos_x];
            row_sum += val;
            row_sum_sq += (uint64_t)val * val;
            i_cur[pos_x + 1] = i_prev[pos_x + 1] + row_sum;
            i2_cur[pos_x + 1] = i2_prev[pos_x + 1] + row_sum_sq;
        }
    }

    uint8_t global_t = otsu_threshold(gray_img);
    int rad = 15;
    double sauvola_k = 0.2, r_dyn = 128.0;
    for (int pos_y = 0; pos_y < height; ++pos_y) {
        int min_y = pos_y - rad < 0 ? 0 : pos_y - rad;
        int max_y = pos_y + rad >= height ? height - 1 : pos_y + rad;
        const uint8_t *src_row = gray_img->data + pos_y * gray_img->stride;
        uint8_t *dst_row = dst->data + pos_y * dst->stride;
        const uint32_t *iy0 = integ + (size_t)min_y * integ_w;
        const uint32_t *iy1 = integ + (size_t)(max_y + 1) * integ_w;
        const uint64_t *i2y0 = integ2 + (size_t)min_y * integ_w;
        const uint64_t *i2y1 = integ2 + (size_t)(max_y + 1) * integ_w;
        int win_h = max_y - min_y + 1;
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            int min_x = pos_x - rad < 0 ? 0 : pos_x - rad;
            int max_x = pos_x + rad >= width ? width - 1 : pos_x + rad;
            double area = (double)((max_x - min_x + 1) * win_h);
            double sum1 = (double)(iy1[max_x + 1] - iy0[max_x + 1] - iy1[min_x] + iy0[min_x]);
            double sum2 = (double)(i2y1[max_x + 1] - i2y0[max_x + 1] - i2y1[min_x] + i2y0[min_x]);
            double mean = sum1 / area;
            double var = (sum2 / area) - mean * mean;
            double std_dev = var > 0.0 ? sqrt(var) : 0.0;
            double thr = std_dev < 4.0 ? (double)global_t
                                       : mean * (1.0 + sauvola_k * (std_dev / r_dyn - 1.0));
            if (thr > (double)global_t) thr = 0.5 * (thr + (double)global_t);
            dst_row[pos_x] = (double)src_row[pos_x] < thr ? 0 : 255;
        }
    }
    free(integ);
    free(integ2);
    se_image_free(&gray_buf);
    return SE_OK;
}

se_status_t se_preprocess_rotate_90(const se_image_t *src, int deg, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    int rot = ((deg % 360) + 360) % 360;
    if (rot != 0 && rot != 90 && rot != 180 && rot != 270) return SE_ERR_INVALID_ARG;
    int dst_w = (rot == 90 || rot == 270) ? src->height : src->width;
    int dst_h = (rot == 90 || rot == 270) ? src->width : src->height;
    se_status_t status = se_image_alloc(dst, dst_w, dst_h, src->channels);
    if (status != SE_OK) return status;
    if (rot == 0) {
        memcpy(dst->data, src->data, (size_t)src->stride * (size_t)src->height);
        return SE_OK;
    }
    for (int pos_y = 0; pos_y < src->height; ++pos_y) {
        for (int pos_x = 0; pos_x < src->width; ++pos_x) {
            int dst_x = pos_x, dst_y = pos_y;
            if (rot == 90) { dst_x = src->height - 1 - pos_y; dst_y = pos_x; }
            else if (rot == 180) { dst_x = src->width - 1 - pos_x; dst_y = src->height - 1 - pos_y; }
            else if (rot == 270) { dst_x = pos_y; dst_y = src->width - 1 - pos_x; }
            memcpy(dst->data + dst_y * dst->stride + dst_x * dst->channels,
                   src->data + pos_y * src->stride + pos_x * src->channels, (size_t)src->channels);
        }
    }
    return SE_OK;
}

static double score_projection_angle(const se_image_t *bin, double deg, int step) {
    double rad = deg * 3.14159265358979323846 / 180.0;
    double cos_a = cos(rad), sin_a = sin(rad);
    double center_x = 0.5 * bin->width, center_y = 0.5 * bin->height;
    int height = bin->height;
    double *proj = calloc((size_t)height, sizeof(double));
    if (!proj) return 0.0;
    for (int pos_y = 0; pos_y < bin->height; pos_y += step) {
        const uint8_t *row = bin->data + pos_y * bin->stride;
        for (int pos_x = 0; pos_x < bin->width; pos_x += step) {
            if (row[pos_x] < 128) {
                int y_rot = (int)floor(-(pos_x - center_x) * sin_a + (pos_y - center_y) * cos_a + center_y + 0.5);
                if (y_rot >= 0 && y_rot < height) proj[y_rot] += 1.0;
            }
        }
    }
    double energy = 0.0;
    for (int pos_y = 0; pos_y < height; ++pos_y) energy += proj[pos_y] * proj[pos_y];
    free(proj);
    return energy;
}

/* Bilinearly rotates src by -deg around its center, padding borders with white (255). */
static se_status_t rotate_bilinear(const se_image_t *src, double deg, se_image_t *dst) {
    se_status_t status = se_image_alloc(dst, src->width, src->height, src->channels);
    if (status != SE_OK) return status;
    memset(dst->data, 255, (size_t)dst->stride * (size_t)dst->height);
    double rad = -deg * 3.14159265358979323846 / 180.0;
    double cos_a = cos(rad), sin_a = sin(rad);
    double center_x = 0.5 * src->width, center_y = 0.5 * src->height;
    for (int pos_y = 0; pos_y < dst->height; ++pos_y) {
        for (int pos_x = 0; pos_x < dst->width; ++pos_x) {
            double src_x = (pos_x - center_x) * cos_a - (pos_y - center_y) * sin_a + center_x;
            double src_y = (pos_x - center_x) * sin_a + (pos_y - center_y) * cos_a + center_y;
            if (src_x < 0.0 || src_y < 0.0) continue;
            int ix0 = (int)src_x, iy0 = (int)src_y;
            if (ix0 + 1 >= src->width || iy0 + 1 >= src->height) continue;
            double frac_x = src_x - ix0, frac_y = src_y - iy0;
            uint8_t *dst_px = dst->data + pos_y * dst->stride + pos_x * dst->channels;
            for (int ch = 0; ch < src->channels; ++ch) {
                double p00 = src->data[iy0 * src->stride + ix0 * src->channels + ch];
                double p10 = src->data[iy0 * src->stride + (ix0 + 1) * src->channels + ch];
                double p01 = src->data[(iy0 + 1) * src->stride + ix0 * src->channels + ch];
                double p11 = src->data[(iy0 + 1) * src->stride + (ix0 + 1) * src->channels + ch];
                double val = (p00 * (1.0 - frac_x) + p10 * frac_x) * (1.0 - frac_y)
                           + (p01 * (1.0 - frac_x) + p11 * frac_x) * frac_y;
                dst_px[ch] = (uint8_t)(val < 0.0 ? 0 : (val > 255.0 ? 255 : val + 0.5));
            }
        }
    }
    return SE_OK;
}

/* Estimates scan tilt (-5..+5 deg) via horizontal projection variance and un-rotates src. */
se_status_t se_preprocess_deskew(const se_image_t *src, se_image_t *dst, double *angle_deg) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    se_image_t bin = {0};
    se_status_t status = se_preprocess_binarize(src, &bin);
    if (status != SE_OK) return status;

    int step = src->width > 1200 ? 3 : 1;
    double best_angle = 0.0, best_score = score_projection_angle(&bin, 0.0, step);
    for (double angle = -5.0; angle <= 5.01; angle += 0.5) {
        double score = score_projection_angle(&bin, angle, step);
        if (score > best_score) { best_score = score; best_angle = angle; }
    }
    double lo_angle = best_angle - 0.6, hi_angle = best_angle + 0.6;
    for (double angle = lo_angle; angle <= hi_angle + 0.01; angle += 0.1) {
        double score = score_projection_angle(&bin, angle, step);
        if (score > best_score) { best_score = score; best_angle = angle; }
    }
    se_image_free(&bin);
    if (fabs(best_angle) < 0.15) best_angle = 0.0;
    if (angle_deg) *angle_deg = best_angle;
    if (best_angle == 0.0) return se_preprocess_rotate_90(src, 0, dst);
    return rotate_bilinear(src, best_angle, dst);
}
