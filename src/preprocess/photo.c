#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool solve_8x8(double A[8][9], double x[8]) {
    for (int col = 0; col < 8; ++col) {
        int piv = col;
        double best = fabs(A[col][col]);
        for (int r = col + 1; r < 8; ++r) {
            if (fabs(A[r][col]) > best) {
                best = fabs(A[r][col]);
                piv = r;
            }
        }
        if (best < 1e-12) return false;
        if (piv != col) {
            for (int c = col; c < 9; ++c) {
                double t = A[col][c];
                A[col][c] = A[piv][c];
                A[piv][c] = t;
            }
        }
        double div = A[col][col];
        for (int c = col; c < 9; ++c) A[col][c] /= div;
        for (int r = 0; r < 8; ++r) {
            if (r == col) continue;
            double f = A[r][col];
            for (int c = col; c < 9; ++c)
                A[r][c] -= f * A[col][c];
        }
    }
    for (int i = 0; i < 8; ++i)
        x[i] = A[i][8];
    return true;
}

static bool compute_homography(const double sx[4], const double sy[4],
                               const double dx[4], const double dy[4], double H[9]) {
    double A[8][9];
    memset(A, 0, sizeof(A));
    for (int i = 0; i < 4; ++i) {
        double u = sx[i], v = sy[i], X = dx[i], Y = dy[i];
        A[2 * i][0] = u;
        A[2 * i][1] = v;
        A[2 * i][2] = 1.0;
        A[2 * i][6] = -u * X;
        A[2 * i][7] = -v * X;
        A[2 * i][8] = X;
        A[2 * i + 1][3] = u;
        A[2 * i + 1][4] = v;
        A[2 * i + 1][5] = 1.0;
        A[2 * i + 1][6] = -u * Y;
        A[2 * i + 1][7] = -v * Y;
        A[2 * i + 1][8] = Y;
    }
    if (!solve_8x8(A, H)) return false;
    H[8] = 1.0;
    return true;
}

/* Finds the 4 extremal corners (TL, TR, BR, BL) of bright paper (>140 luma) in a photo. */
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

/* Perspective-rectifies a detected page quad into an out_w x out_h image via inverse homography. */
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

/* Normalizes uneven photo lighting by dividing each pixel by its local integral-image mean. */
se_status_t se_preprocess_normalize_lighting(const se_image_t *src, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    se_image_t gray = {0};
    const se_image_t *g = src;
    if (src->channels != 1) {
        se_status_t st = se_image_to_gray(src, &gray);
        if (st != SE_OK) return st;
        g = &gray;
    }
    int w = g->width, h = g->height;
    se_status_t st = se_image_alloc(dst, w, h, 1);
    if (st != SE_OK) { se_image_free(&gray); return st; }

    size_t iw = (size_t)(w + 1);
    double *integ = calloc(iw * (size_t)(h + 1), sizeof(double));
    if (!integ) { se_image_free(&gray); se_image_free(dst); return SE_ERR_NOMEM; }
    for (int y = 0; y < h; ++y) {
        double rs = 0.0;
        const uint8_t *row = g->data + y * g->stride;
        for (int x = 0; x < w; ++x) {
            rs += (double)row[x];
            integ[(size_t)(y + 1) * iw + (size_t)(x + 1)] = integ[(size_t)y * iw + (size_t)(x + 1)] + rs;
        }
    }
    int rad = (w < h ? w : h) / 16;
    if (rad < 16) rad = 16;
    if (rad > 64) rad = 64;
    for (int y = 0; y < h; ++y) {
        int y0 = y - rad < 0 ? 0 : y - rad;
        int y1 = y + rad >= h ? h - 1 : y + rad;
        const uint8_t *sr = g->data + y * g->stride;
        uint8_t *dr = dst->data + y * dst->stride;
        for (int x = 0; x < w; ++x) {
            int x0 = x - rad < 0 ? 0 : x - rad;
            int x1 = x + rad >= w ? w - 1 : x + rad;
            double area = (double)((x1 - x0 + 1) * (y1 - y0 + 1));
            double sum = integ[(size_t)(y1 + 1) * iw + (size_t)(x1 + 1)]
                       - integ[(size_t)y0 * iw + (size_t)(x1 + 1)]
                       - integ[(size_t)(y1 + 1) * iw + (size_t)x0]
                       + integ[(size_t)y0 * iw + (size_t)x0];
            double bg = sum / area;
            double v = bg > 12.0 ? ((double)sr[x] / bg) * 245.0 : (double)sr[x];
            dr[x] = (uint8_t)(v < 0.0 ? 0 : (v > 255.0 ? 255 : v + 0.5));
        }
    }
    free(integ);
    se_image_free(&gray);
    return SE_OK;
}

/* Scores sharpness (Laplacian variance) and 0.5%-95% contrast to flag blurry/washed-out pages. */
se_status_t se_ingest_quality_check(const se_image_t *img, se_quality_t *out) {
    if (!img || !img->data || !out || img->width < 3 || img->height < 3)
        return SE_ERR_INVALID_ARG;
    se_image_t gray = {0};
    const se_image_t *g = img;
    if (img->channels != 1) {
        se_status_t st = se_image_to_gray(img, &gray);
        if (st != SE_OK) return st;
        g = &gray;
    }
    int w = g->width, h = g->height;
    int step = w > 1000 ? 2 : 1;
    double sum = 0.0, sum2 = 0.0;
    size_t n = 0, hist[256] = {0};
    for (int y = 1; y < h - 1; y += step) {
        const uint8_t *up = g->data + (y - 1) * g->stride;
        const uint8_t *mid = g->data + y * g->stride;
        const uint8_t *dn = g->data + (y + 1) * g->stride;
        for (int x = 1; x < w - 1; x += step) {
            double lap = (double)up[x] + (double)dn[x] + (double)mid[x - 1]
                       + (double)mid[x + 1] - 4.0 * (double)mid[x];
            sum += lap;
            sum2 += lap * lap;
            hist[mid[x]]++;
            n++;
        }
    }
    double mean = n > 0 ? sum / (double)n : 0.0;
    double var = n > 0 ? (sum2 / (double)n) - mean * mean : 0.0;
    size_t p1 = n / 200, p95 = (n * 95) / 100, acc = 0;
    int v1 = -1, v95 = 255;
    for (int i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc >= p1 && v1 < 0) v1 = i;
        if (acc >= p95) { v95 = i; break; }
    }
    if (v1 < 0) v1 = 0;
    out->blur_score = var > 0.0 ? var : 0.0;
    out->contrast = (double)(v95 - v1) / 255.0;
    out->acceptable = (out->blur_score >= 25.0 && out->contrast >= 0.15);
    se_image_free(&gray);
    return SE_OK;
}
