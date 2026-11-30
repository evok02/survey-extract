#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool solve_8x8(double A[8][9], double x[8]) {
    for (int col = 0; col < 8; ++col) {
        int piv = col;
        double best = fabs(A[col][col]);
        for (int r = col + 1; r < 8; ++r) {
            if (fabs(A[r][col]) > best) { best = fabs(A[r][col]); piv = r; }
        }
        if (best < 1e-12) return false;
        if (piv != col) {
            for (int c = col; c < 9; ++c) {
                double t = A[col][c]; A[col][c] = A[piv][c]; A[piv][c] = t;
            }
        }
        double div = A[col][col];
        for (int c = col; c < 9; ++c) A[col][c] /= div;
        for (int r = 0; r < 8; ++r) {
            if (r == col) continue;
            double f = A[r][col];
            for (int c = col; c < 9; ++c) A[r][c] -= f * A[col][c];
        }
    }
    for (int i = 0; i < 8; ++i) x[i] = A[i][8];
    return true;
}

static bool compute_homography(const double sx[4], const double sy[4],
                               const double dx[4], const double dy[4], double H[9]) {
    double A[8][9];
    memset(A, 0, sizeof(A));
    for (int i = 0; i < 4; ++i) {
        double u = sx[i], v = sy[i], X = dx[i], Y = dy[i];
        A[2 * i][0] = u; A[2 * i][1] = v; A[2 * i][2] = 1.0;
        A[2 * i][6] = -u * X; A[2 * i][7] = -v * X; A[2 * i][8] = X;
        A[2 * i + 1][3] = u; A[2 * i + 1][4] = v; A[2 * i + 1][5] = 1.0;
        A[2 * i + 1][6] = -u * Y; A[2 * i + 1][7] = -v * Y; A[2 * i + 1][8] = Y;
    }
    if (!solve_8x8(A, H)) return false;
    H[8] = 1.0;
    return true;
}

se_status_t se_preprocess_find_page_quad(const se_image_t *src, se_quad_t *out) {
    if (!src || !src->data || !out) return SE_ERR_INVALID_ARG;
    se_image_t gray = {0};
    const se_image_t *g = src;
    if (src->channels != 1) {
        se_status_t st = se_image_to_gray(src, &gray);
        if (st != SE_OK) return st;
        g = &gray;
    }
    int w = g->width, h = g->height;
    /* Find extremal corners of bright paper foreground (> 140) */
    double min_sum = 1e18, max_sum = -1e18, min_diff = 1e18, max_diff = -1e18;
    bool found = false;
    for (int y = 0; y < h; ++y) {
        const uint8_t *row = g->data + y * g->stride;
        for (int x = 0; x < w; ++x) {
            if (row[x] < 140) continue;
            found = true;
            double s = (double)(x + y), d = (double)(x - y);
            if (s < min_sum) { min_sum = s; out->x[0] = x; out->y[0] = y; }
            if (d > max_diff) { max_diff = d; out->x[1] = x; out->y[1] = y; }
            if (s > max_sum) { max_sum = s; out->x[2] = x; out->y[2] = y; }
            if (d < min_diff) { min_diff = d; out->x[3] = x; out->y[3] = y; }
        }
    }
    se_image_free(&gray);
    return found ? SE_OK : SE_ERR_PARSE;
}

se_status_t se_preprocess_unwarp_quad(const se_image_t *src, const se_quad_t *quad,
                                      int out_w, int out_h, se_image_t *dst) {
    if (!src || !src->data || !quad || !dst || out_w <= 0 || out_h <= 0) return SE_ERR_INVALID_ARG;
    const double dx[4] = {0.0, (double)(out_w - 1), (double)(out_w - 1), 0.0};
    const double dy[4] = {0.0, 0.0, (double)(out_h - 1), (double)(out_h - 1)};
    double H[9];
    if (!compute_homography(dx, dy, quad->x, quad->y, H)) return SE_ERR_INVALID_ARG;

    se_status_t st = se_image_alloc(dst, out_w, out_h, src->channels);
    if (st != SE_OK) return st;
    memset(dst->data, 255, (size_t)dst->stride * (size_t)out_h);

    for (int y = 0; y < out_h; ++y) {
        for (int x = 0; x < out_w; ++x) {
            double denom = H[6] * x + H[7] * y + H[8];
            if (fabs(denom) < 1e-9) continue;
            double sx = (H[0] * x + H[1] * y + H[2]) / denom;
            double sy = (H[3] * x + H[4] * y + H[5]) / denom;
            int x0 = (int)floor(sx), y0 = (int)floor(sy);
            if (x0 < 0 || y0 < 0 || x0 + 1 >= src->width || y0 + 1 >= src->height) continue;
            double fx = sx - x0, fy = sy - y0;
            uint8_t *dp = dst->data + y * dst->stride + x * dst->channels;
            for (int c = 0; c < src->channels; ++c) {
                double p00 = src->data[y0 * src->stride + x0 * src->channels + c];
                double p10 = src->data[y0 * src->stride + (x0 + 1) * src->channels + c];
                double p01 = src->data[(y0 + 1) * src->stride + x0 * src->channels + c];
                double p11 = src->data[(y0 + 1) * src->stride + (x0 + 1) * src->channels + c];
                double v = (p00 * (1.0 - fx) + p10 * fx) * (1.0 - fy)
                         + (p01 * (1.0 - fx) + p11 * fx) * fy;
                dp[c] = (uint8_t)(v < 0.0 ? 0 : (v > 255.0 ? 255 : v + 0.5));
            }
        }
    }
    return SE_OK;
}

se_status_t se_preprocess_normalize_lighting(const se_image_t *src, se_image_t *dst) {
    (void)src; (void)dst;
    return SE_ERR_NOT_IMPLEMENTED;
}

se_status_t se_ingest_quality_check(const se_image_t *img, se_quality_t *out) {
    (void)img; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}
