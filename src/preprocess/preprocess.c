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
    double *integ = calloc(iw * (size_t)(h + 1), sizeof(double));
    double *integ2 = calloc(iw * (size_t)(h + 1), sizeof(double));
    if (!integ || !integ2) {
        free(integ); free(integ2); se_image_free(&gray); se_image_free(dst);
        return SE_ERR_NOMEM;
    }
    for (int y = 0; y < h; ++y) {
        double rs = 0.0, rs2 = 0.0;
        const uint8_t *row = g->data + y * g->stride;
        for (int x = 0; x < w; ++x) {
            double v = (double)row[x];
            rs += v;
            rs2 += v * v;
            integ[(size_t)(y + 1) * iw + (size_t)(x + 1)] = integ[(size_t)y * iw + (size_t)(x + 1)] + rs;
            integ2[(size_t)(y + 1) * iw + (size_t)(x + 1)] = integ2[(size_t)y * iw + (size_t)(x + 1)] + rs2;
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
        for (int x = 0; x < w; ++x) {
            int x0 = x - rad < 0 ? 0 : x - rad;
            int x1 = x + rad >= w ? w - 1 : x + rad;
            double area = (double)((x1 - x0 + 1) * (y1 - y0 + 1));
            double s1 = integ[(size_t)(y1 + 1) * iw + (size_t)(x1 + 1)]
                      - integ[(size_t)y0 * iw + (size_t)(x1 + 1)]
                      - integ[(size_t)(y1 + 1) * iw + (size_t)x0]
                      + integ[(size_t)y0 * iw + (size_t)x0];
            double s2 = integ2[(size_t)(y1 + 1) * iw + (size_t)(x1 + 1)]
                      - integ2[(size_t)y0 * iw + (size_t)(x1 + 1)]
                      - integ2[(size_t)(y1 + 1) * iw + (size_t)x0]
                      + integ2[(size_t)y0 * iw + (size_t)x0];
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

se_status_t se_preprocess_deskew(const se_image_t *src, se_image_t *dst, double *angle_deg) {
    (void)src; (void)dst; (void)angle_deg;
    return SE_ERR_NOT_IMPLEMENTED;
}
