#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void build_projections(const se_image_t *bin, double *proj_x, double *proj_y) {
    memset(proj_x, 0, (size_t)bin->width * sizeof(double));
    memset(proj_y, 0, (size_t)bin->height * sizeof(double));
    for (int pos_y = 0; pos_y < bin->height; ++pos_y) {
        const uint8_t *row = bin->data + pos_y * bin->stride;
        for (int pos_x = 0; pos_x < bin->width; ++pos_x) {
            if (row[pos_x] < 128) {
                proj_x[pos_x] += 1.0;
                proj_y[pos_y] += 1.0;
            }
        }
    }
}

static int best_shift_1d(const double *ref, const double *scan, int len, int max_shift) {
    if (max_shift > len / 3) max_shift = len / 3;
    int best_shift = 0;
    double best_score = -1e30;
    for (int shift = -max_shift; shift <= max_shift; ++shift) {
        /* aligned[i] = scan[i - shift] -> correlate ref[i] with scan[i - shift] */
        double dot = 0.0, norm_ref = 0.0, norm_scan = 0.0;
        for (int i = 0; i < len; ++i) {
            int j = i - shift;
            if (j < 0 || j >= len) continue;
            dot += ref[i] * scan[j];
            norm_ref += ref[i] * ref[i];
            norm_scan += scan[j] * scan[j];
        }
        double denom = sqrt(norm_ref * norm_scan);
        double score = denom > 1e-9 ? dot / denom : 0.0;
        if (score > best_score) {
            best_score = score;
            best_shift = shift;
        }
    }
    return best_shift;
}

static se_status_t resize_nearest(const se_image_t *src, int dst_w, int dst_h, se_image_t *dst) {
    se_status_t status = se_image_alloc(dst, dst_w, dst_h, src->channels);
    if (status != SE_OK) return status;
    for (int pos_y = 0; pos_y < dst_h; ++pos_y) {
        int src_y = (int)((long long)pos_y * src->height / dst_h);
        for (int pos_x = 0; pos_x < dst_w; ++pos_x) {
            int src_x = (int)((long long)pos_x * src->width / dst_w);
            memcpy(dst->data + pos_y * dst->stride + pos_x * dst->channels,
                   src->data + src_y * src->stride + src_x * src->channels, (size_t)src->channels);
        }
    }
    return SE_OK;
}

static double compute_residual(const se_image_t *ref_bin, const se_image_t *scan_bin,
                               int shift_x, int shift_y) {
    size_t ref_ink = 0, missed = 0;
    int width = ref_bin->width, height = ref_bin->height;
    for (int pos_y = 0; pos_y < height; ++pos_y) {
        const uint8_t *ref_row = ref_bin->data + pos_y * ref_bin->stride;
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            if (ref_row[pos_x] >= 128) continue;
            ref_ink++;
            bool hit = false;
            for (int off_y = -1; off_y <= 1 && !hit; ++off_y) {
                int scan_y = pos_y - shift_y + off_y;
                if (scan_y < 0 || scan_y >= height) continue;
                for (int off_x = -1; off_x <= 1; ++off_x) {
                    int scan_x = pos_x - shift_x + off_x;
                    if (scan_x >= 0 && scan_x < width &&
                        scan_bin->data[scan_y * scan_bin->stride + scan_x] < 128) {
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
    se_status_t status;
    if (scan->width != ref->width || scan->height != ref->height) {
        status = resize_nearest(scan, ref->width, ref->height, &scaled);
        if (status != SE_OK) return status;
        work = &scaled;
    }
    status = se_preprocess_binarize(ref, &ref_bin);
    if (status == SE_OK) status = se_preprocess_binarize(work, &scan_bin);
    if (status != SE_OK) {
        se_image_free(&scaled); se_image_free(&ref_bin); se_image_free(&scan_bin);
        return status;
    }

    int width = ref->width, height = ref->height;
    double *ref_proj_x = malloc((size_t)width * sizeof(double));
    double *scan_proj_x = malloc((size_t)width * sizeof(double));
    double *ref_proj_y = malloc((size_t)height * sizeof(double));
    double *scan_proj_y = malloc((size_t)height * sizeof(double));
    if (!ref_proj_x || !scan_proj_x || !ref_proj_y || !scan_proj_y) {
        free(ref_proj_x); free(scan_proj_x); free(ref_proj_y); free(scan_proj_y);
        se_image_free(&scaled); se_image_free(&ref_bin); se_image_free(&scan_bin);
        return SE_ERR_NOMEM;
    }
    build_projections(&ref_bin, ref_proj_x, ref_proj_y);
    build_projections(&scan_bin, scan_proj_x, scan_proj_y);
    int shift_x = best_shift_1d(ref_proj_x, scan_proj_x, width, 48);
    int shift_y = best_shift_1d(ref_proj_y, scan_proj_y, height, 48);
    free(ref_proj_x); free(scan_proj_x); free(ref_proj_y); free(scan_proj_y);

    status = se_image_alloc(aligned, width, height, work->channels);
    if (status == SE_OK) {
        memset(aligned->data, 255, (size_t)aligned->stride * (size_t)height);
        for (int pos_y = 0; pos_y < height; ++pos_y) {
            int scan_y = pos_y - shift_y;
            if (scan_y < 0 || scan_y >= height) continue;
            for (int pos_x = 0; pos_x < width; ++pos_x) {
                int scan_x = pos_x - shift_x;
                if (scan_x < 0 || scan_x >= width) continue;
                memcpy(aligned->data + pos_y * aligned->stride + pos_x * aligned->channels,
                       work->data + scan_y * work->stride + scan_x * work->channels,
                       (size_t)work->channels);
            }
        }
        if (res) {
            res->dx = (double)shift_x;
            res->dy = (double)shift_y;
            res->angle_deg = 0.0;
            res->residual = compute_residual(&ref_bin, &scan_bin, shift_x, shift_y);
        }
    }
    se_image_free(&scaled);
    se_image_free(&ref_bin);
    se_image_free(&scan_bin);
    return status;
}
