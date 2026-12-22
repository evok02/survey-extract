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
    se_image_t gray = {0};
    const se_image_t *g = src;
    if (src->channels != 1) {
        se_status_t st = se_image_to_gray(src, &gray);
        if (st != SE_OK) return st;
        g = &gray;
    }
    se_status_t st = se_image_alloc(dst, g->width, g->height, 1);
    if (st != SE_OK) { se_image_free(&gray); return st; }

    int w = g->width, h = g->height;
    size_t iw = (size_t)(w + 1);
    uint32_t *integ = calloc(iw * (size_t)(h + 1), sizeof(uint32_t));
    uint64_t *integ2 = calloc(iw * (size_t)(h + 1), sizeof(uint64_t));
    if (!integ || !integ2) {
        free(integ); free(integ2); se_image_free(&gray); se_image_free(dst);
        return SE_ERR_NOMEM;
    }
    for (int y = 0; y < h; ++y) {
        uint32_t rs = 0;
        uint64_t rs2 = 0;
        const uint8_t *row = g->data + y * g->stride;
        uint32_t *i_prev = integ + (size_t)y * iw;
        uint32_t *i_cur = integ + (size_t)(y + 1) * iw;
        uint64_t *i2_prev = integ2 + (size_t)y * iw;
        uint64_t *i2_cur = integ2 + (size_t)(y + 1) * iw;
        for (int x = 0; x < w; ++x) {
            uint32_t v = row[x];
            rs += v;
            rs2 += (uint64_t)v * v;
            i_cur[x + 1] = i_prev[x + 1] + rs;
            i2_cur[x + 1] = i2_prev[x + 1] + rs2;
        }
    }

    uint8_t global_t = otsu_threshold(g);
    int rad = 15;
    double k = 0.2, r_dyn = 128.0;
    for (int y = 0; y < h; ++y) {
        int y0 = y - rad < 0 ? 0 : y - rad;
        int y1 = y + rad >= h ? h - 1 : y + rad;
        const uint8_t *srow = g->data + y * g->stride;
        uint8_t *drow = dst->data + y * dst->stride;
        const uint32_t *iy0 = integ + (size_t)y0 * iw;
        const uint32_t *iy1 = integ + (size_t)(y1 + 1) * iw;
        const uint64_t *i2y0 = integ2 + (size_t)y0 * iw;
        const uint64_t *i2y1 = integ2 + (size_t)(y1 + 1) * iw;
        int yh = y1 - y0 + 1;
        for (int x = 0; x < w; ++x) {
            int x0 = x - rad < 0 ? 0 : x - rad;
            int x1 = x + rad >= w ? w - 1 : x + rad;
            double area = (double)((x1 - x0 + 1) * yh);
            double s1 = (double)(iy1[x1 + 1] - iy0[x1 + 1] - iy1[x0] + iy0[x0]);
            double s2 = (double)(i2y1[x1 + 1] - i2y0[x1 + 1] - i2y1[x0] + i2y0[x0]);
            double mean = s1 / area;
            double var = (s2 / area) - mean * mean;
            double sd = var > 0.0 ? sqrt(var) : 0.0;
            double thr = sd < 4.0 ? (double)global_t : mean * (1.0 + k * (sd / r_dyn - 1.0));
            if (thr > (double)global_t) thr = 0.5 * (thr + (double)global_t);
            drow[x] = (double)srow[x] < thr ? 0 : 255;
        }
    }
    free(integ);
    free(integ2);
    se_image_free(&gray);
    return SE_OK;
}

se_status_t se_preprocess_rotate_90(const se_image_t *src, int deg, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    int rot = ((deg % 360) + 360) % 360;
    if (rot != 0 && rot != 90 && rot != 180 && rot != 270) return SE_ERR_INVALID_ARG;
    int dw = (rot == 90 || rot == 270) ? src->height : src->width;
    int dh = (rot == 90 || rot == 270) ? src->width : src->height;
    se_status_t st = se_image_alloc(dst, dw, dh, src->channels);
    if (st != SE_OK) return st;
    if (rot == 0) {
        memcpy(dst->data, src->data, (size_t)src->stride * (size_t)src->height);
        return SE_OK;
    }
    for (int y = 0; y < src->height; ++y) {
        for (int x = 0; x < src->width; ++x) {
            int nx = x, ny = y;
            if (rot == 90) { nx = src->height - 1 - y; ny = x; }
            else if (rot == 180) { nx = src->width - 1 - x; ny = src->height - 1 - y; }
            else if (rot == 270) { nx = y; ny = src->width - 1 - x; }
            memcpy(dst->data + ny * dst->stride + nx * dst->channels,
                   src->data + y * src->stride + x * src->channels, (size_t)src->channels);
        }
    }
    return SE_OK;
}

static double score_projection_angle(const se_image_t *bin, double deg, int step) {
    double rad = deg * 3.14159265358979323846 / 180.0;
    double c = cos(rad), s = sin(rad);
    double cx = 0.5 * bin->width, cy = 0.5 * bin->height;
    int h = bin->height;
    double *proj = calloc((size_t)h, sizeof(double));
    if (!proj) return 0.0;
    for (int y = 0; y < bin->height; y += step) {
        const uint8_t *row = bin->data + y * bin->stride;
        for (int x = 0; x < bin->width; x += step) {
            if (row[x] < 128) {
                int yr = (int)floor(-(x - cx) * s + (y - cy) * c + cy + 0.5);
                if (yr >= 0 && yr < h) proj[yr] += 1.0;
            }
        }
    }
    double energy = 0.0;
    for (int y = 0; y < h; ++y) energy += proj[y] * proj[y];
    free(proj);
    return energy;
}

/* Bilinearly rotates src by -deg around its center, padding borders with white (255). */
static se_status_t rotate_bilinear(const se_image_t *src, double deg, se_image_t *dst) {
    se_status_t st = se_image_alloc(dst, src->width, src->height, src->channels);
    if (st != SE_OK) return st;
    memset(dst->data, 255, (size_t)dst->stride * (size_t)dst->height);
    double rad = -deg * 3.14159265358979323846 / 180.0;
    double c = cos(rad), s = sin(rad);
    double cx = 0.5 * src->width, cy = 0.5 * src->height;
    for (int y = 0; y < dst->height; ++y) {
        for (int x = 0; x < dst->width; ++x) {
            double sx = (x - cx) * c - (y - cy) * s + cx;
            double sy = (x - cx) * s + (y - cy) * c + cy;
            if (sx < 0.0 || sy < 0.0) continue;
            int x0 = (int)sx, y0 = (int)sy;
            if (x0 + 1 >= src->width || y0 + 1 >= src->height) continue;
            double fx = sx - x0, fy = sy - y0;
            uint8_t *dp = dst->data + y * dst->stride + x * dst->channels;
            for (int ch = 0; ch < src->channels; ++ch) {
                double p00 = src->data[y0 * src->stride + x0 * src->channels + ch];
                double p10 = src->data[y0 * src->stride + (x0 + 1) * src->channels + ch];
                double p01 = src->data[(y0 + 1) * src->stride + x0 * src->channels + ch];
                double p11 = src->data[(y0 + 1) * src->stride + (x0 + 1) * src->channels + ch];
                double v = (p00 * (1.0 - fx) + p10 * fx) * (1.0 - fy)
                         + (p01 * (1.0 - fx) + p11 * fx) * fy;
                dp[ch] = (uint8_t)(v < 0.0 ? 0 : (v > 255.0 ? 255 : v + 0.5));
            }
        }
    }
    return SE_OK;
}

/* Estimates scan tilt (-5..+5 deg) via horizontal projection variance and un-rotates src. */
se_status_t se_preprocess_deskew(const se_image_t *src, se_image_t *dst, double *angle_deg) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    se_image_t bin = {0};
    se_status_t st = se_preprocess_binarize(src, &bin);
    if (st != SE_OK) return st;

    int step = src->width > 1200 ? 3 : 1;
    double best_a = 0.0, best_score = score_projection_angle(&bin, 0.0, step);
    for (double a = -5.0; a <= 5.01; a += 0.5) {
        double sc = score_projection_angle(&bin, a, step);
        if (sc > best_score) { best_score = sc; best_a = a; }
    }
    double lo = best_a - 0.6, hi = best_a + 0.6;
    for (double a = lo; a <= hi + 0.01; a += 0.1) {
        double sc = score_projection_angle(&bin, a, step);
        if (sc > best_score) { best_score = sc; best_a = a; }
    }
    se_image_free(&bin);
    if (fabs(best_a) < 0.15) best_a = 0.0;
    if (angle_deg) *angle_deg = best_a;
    if (best_a == 0.0) return se_preprocess_rotate_90(src, 0, dst);
    return rotate_bilinear(src, best_a, dst);
}
