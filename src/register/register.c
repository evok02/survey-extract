#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void build_projections(const se_image_t *bin, double *px, double *py) {
    memset(px, 0, (size_t)bin->width * sizeof(double));
    memset(py, 0, (size_t)bin->height * sizeof(double));
    for (int y = 0; y < bin->height; ++y) {
        const uint8_t *row = bin->data + y * bin->stride;
        for (int x = 0; x < bin->width; ++x) {
            if (row[x] < 128) {
                px[x] += 1.0;
                py[y] += 1.0;
            }
        }
    }
}

static int best_shift_1d(const double *ref, const double *scan, int len, int max_shift) {
    if (max_shift > len / 3) max_shift = len / 3;
    int best_d = 0;
    double best_score = -1e30;
    for (int d = -max_shift; d <= max_shift; ++d) {
        /* aligned[i] = scan[i - d] -> correlate ref[i] with scan[i - d] */
        double dot = 0.0, nr = 0.0, ns = 0.0;
        for (int i = 0; i < len; ++i) {
            int j = i - d;
            if (j < 0 || j >= len) continue;
            dot += ref[i] * scan[j];
            nr += ref[i] * ref[i];
            ns += scan[j] * scan[j];
        }
        double denom = sqrt(nr * ns);
        double score = denom > 1e-9 ? dot / denom : 0.0;
        if (score > best_score) {
            best_score = score;
            best_d = d;
        }
    }
    return best_d;
}

static se_status_t resize_nearest(const se_image_t *src, int dw, int dh, se_image_t *dst) {
    se_status_t st = se_image_alloc(dst, dw, dh, src->channels);
    if (st != SE_OK) return st;
    for (int y = 0; y < dh; ++y) {
        int sy = (int)((long long)y * src->height / dh);
        for (int x = 0; x < dw; ++x) {
            int sx = (int)((long long)x * src->width / dw);
            memcpy(dst->data + y * dst->stride + x * dst->channels,
                   src->data + sy * src->stride + sx * src->channels, (size_t)src->channels);
        }
    }
    return SE_OK;
}

static double compute_residual(const se_image_t *ref_bin, const se_image_t *scan_bin,
                               int dx, int dy) {
    size_t ref_ink = 0, missed = 0;
    int w = ref_bin->width, h = ref_bin->height;
    for (int y = 0; y < h; ++y) {
        const uint8_t *rrow = ref_bin->data + y * ref_bin->stride;
        for (int x = 0; x < w; ++x) {
            if (rrow[x] >= 128) continue;
            ref_ink++;
            bool hit = false;
            for (int oy = -1; oy <= 1 && !hit; ++oy) {
                int sy = y - dy + oy;
                if (sy < 0 || sy >= h) continue;
                for (int ox = -1; ox <= 1; ++ox) {
                    int sx = x - dx + ox;
                    if (sx >= 0 && sx < w && scan_bin->data[sy * scan_bin->stride + sx] < 128) {
                        hit = true;
                        break;
                    }
                }
            }
            if (!hit) missed++;
        }
    }
    return ref_ink > 0 ? (double)missed / (double)ref_ink : 0.0;
}

double se_register_confidence_factor(double residual) {
    if (residual <= 0.15) return 1.0;
    if (residual >= 0.85) return 0.25;
    return 1.0 - (residual - 0.15) * (0.75 / 0.70);
}

se_status_t se_register_page(const se_image_t *ref, const se_image_t *scan,
                             se_image_t *aligned, se_reg_result_t *res) {
    if (!ref || !ref->data || !scan || !scan->data || !aligned) return SE_ERR_INVALID_ARG;
    se_image_t scaled = {0}, ref_bin = {0}, scan_bin = {0};
    const se_image_t *work = scan;
    se_status_t st;
    if (scan->width != ref->width || scan->height != ref->height) {
        st = resize_nearest(scan, ref->width, ref->height, &scaled);
        if (st != SE_OK) return st;
        work = &scaled;
    }
    st = se_preprocess_binarize(ref, &ref_bin);
    if (st == SE_OK) st = se_preprocess_binarize(work, &scan_bin);
    if (st != SE_OK) {
        se_image_free(&scaled); se_image_free(&ref_bin); se_image_free(&scan_bin);
        return st;
    }

    int w = ref->width, h = ref->height;
    double *rx = malloc((size_t)w * sizeof(double));
    double *sx = malloc((size_t)w * sizeof(double));
    double *ry = malloc((size_t)h * sizeof(double));
    double *sy = malloc((size_t)h * sizeof(double));
    if (!rx || !sx || !ry || !sy) {
        free(rx); free(sx); free(ry); free(sy);
        se_image_free(&scaled); se_image_free(&ref_bin); se_image_free(&scan_bin);
        return SE_ERR_NOMEM;
    }
    build_projections(&ref_bin, rx, ry);
    build_projections(&scan_bin, sx, sy);
    int dx = best_shift_1d(rx, sx, w, 48);
    int dy = best_shift_1d(ry, sy, h, 48);
    free(rx); free(sx); free(ry); free(sy);

    st = se_image_alloc(aligned, w, h, work->channels);
    if (st == SE_OK) {
        memset(aligned->data, 255, (size_t)aligned->stride * (size_t)h);
        for (int y = 0; y < h; ++y) {
            int sy_i = y - dy;
            if (sy_i < 0 || sy_i >= h) continue;
            for (int x = 0; x < w; ++x) {
                int sx_i = x - dx;
                if (sx_i < 0 || sx_i >= w) continue;
                memcpy(aligned->data + y * aligned->stride + x * aligned->channels,
                       work->data + sy_i * work->stride + sx_i * work->channels,
                       (size_t)work->channels);
            }
        }
        if (res) {
            res->dx = (double)dx;
            res->dy = (double)dy;
            res->angle_deg = 0.0;
            res->residual = compute_residual(&ref_bin, &scan_bin, dx, dy);
        }
    }
    se_image_free(&scaled);
    se_image_free(&ref_bin);
    se_image_free(&scan_bin);
    return st;
}
