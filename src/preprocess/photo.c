#include "survey_extract/pipeline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool solve_8x8(double mat[8][9], double sol[8]) {
    for (int col = 0; col < 8; ++col) {
        int piv = col;
        double best = fabs(mat[col][col]);
        for (int row = col + 1; row < 8; ++row) {
            if (fabs(mat[row][col]) > best) {
                best = fabs(mat[row][col]);
                piv = row;
            }
        }
        if (best < 1e-12) return false;
        if (piv != col) {
            for (int c_idx = col; c_idx < 9; ++c_idx) {
                double tmp = mat[col][c_idx];
                mat[col][c_idx] = mat[piv][c_idx];
                mat[piv][c_idx] = tmp;
            }
        }
        double div = mat[col][col];
        for (int c_idx = col; c_idx < 9; ++c_idx) mat[col][c_idx] /= div;
        for (int row = 0; row < 8; ++row) {
            if (row == col) continue;
            double factor = mat[row][col];
            for (int c_idx = col; c_idx < 9; ++c_idx)
                mat[row][c_idx] -= factor * mat[col][c_idx];
        }
    }
    for (int i = 0; i < 8; ++i)
        sol[i] = mat[i][8];
    return true;
}

static bool compute_homography(const double src_x[4], const double src_y[4],
                               const double dst_x[4], const double dst_y[4], double hom[9]) {
    double mat[8][9];
    memset(mat, 0, sizeof(mat));
    for (int i = 0; i < 4; ++i) {
        double u_coord = src_x[i], v_coord = src_y[i];
        double out_x = dst_x[i], out_y = dst_y[i];
        mat[2 * i][0] = u_coord;
        mat[2 * i][1] = v_coord;
        mat[2 * i][2] = 1.0;
        mat[2 * i][6] = -u_coord * out_x;
        mat[2 * i][7] = -v_coord * out_x;
        mat[2 * i][8] = out_x;
        mat[2 * i + 1][3] = u_coord;
        mat[2 * i + 1][4] = v_coord;
        mat[2 * i + 1][5] = 1.0;
        mat[2 * i + 1][6] = -u_coord * out_y;
        mat[2 * i + 1][7] = -v_coord * out_y;
        mat[2 * i + 1][8] = out_y;
    }
    if (!solve_8x8(mat, hom)) return false;
    hom[8] = 1.0;
    return true;
}

/* Finds the 4 extremal corners (TL, TR, BR, BL) of bright paper (>140 luma) in a photo. */
se_status_t se_preprocess_find_page_quad(const se_image_t *src, se_quad_t *out) {
    if (!src || !src->data || !out) return SE_ERR_INVALID_ARG;
    se_image_t gray_buf = {0};
    const se_image_t *gray_img = src;
    if (src->channels != 1) {
        se_status_t status = se_image_to_gray(src, &gray_buf);
        if (status != SE_OK) return status;
        gray_img = &gray_buf;
    }
    int width = gray_img->width, height = gray_img->height;
    /* Find extremal corners of bright paper foreground (> 140) */
    double min_sum = 1e18, max_sum = -1e18, min_diff = 1e18, max_diff = -1e18;
    bool found = false;
    for (int pos_y = 0; pos_y < height; ++pos_y) {
        const uint8_t *row = gray_img->data + pos_y * gray_img->stride;
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            if (row[pos_x] < 140) continue;
            found = true;
            double sum_xy = (double)(pos_x + pos_y), diff_xy = (double)(pos_x - pos_y);
            if (sum_xy < min_sum) { min_sum = sum_xy; out->x[0] = pos_x; out->y[0] = pos_y; }
            if (diff_xy > max_diff) { max_diff = diff_xy; out->x[1] = pos_x; out->y[1] = pos_y; }
            if (sum_xy > max_sum) { max_sum = sum_xy; out->x[2] = pos_x; out->y[2] = pos_y; }
            if (diff_xy < min_diff) { min_diff = diff_xy; out->x[3] = pos_x; out->y[3] = pos_y; }
        }
    }
    se_image_free(&gray_buf);
    return found ? SE_OK : SE_ERR_PARSE;
}

/* Perspective-rectifies a detected page quad into an out_w x out_h image via inverse homography. */
se_status_t se_preprocess_unwarp_quad(const se_image_t *src, const se_quad_t *quad,
                                      int out_w, int out_h, se_image_t *dst) {
    if (!src || !src->data || !quad || !dst || out_w <= 0 || out_h <= 0) return SE_ERR_INVALID_ARG;
    const double dst_x[4] = {0.0, (double)(out_w - 1), (double)(out_w - 1), 0.0};
    const double dst_y[4] = {0.0, 0.0, (double)(out_h - 1), (double)(out_h - 1)};
    double hom[9];
    if (!compute_homography(dst_x, dst_y, quad->x, quad->y, hom)) return SE_ERR_INVALID_ARG;

    se_status_t status = se_image_alloc(dst, out_w, out_h, src->channels);
    if (status != SE_OK) return status;
    memset(dst->data, 255, (size_t)dst->stride * (size_t)out_h);

    for (int pos_y = 0; pos_y < out_h; ++pos_y) {
        for (int pos_x = 0; pos_x < out_w; ++pos_x) {
            double denom = hom[6] * pos_x + hom[7] * pos_y + hom[8];
            if (fabs(denom) < 1e-9) continue;
            double src_x = (hom[0] * pos_x + hom[1] * pos_y + hom[2]) / denom;
            double src_y = (hom[3] * pos_x + hom[4] * pos_y + hom[5]) / denom;
            int ix0 = (int)floor(src_x), iy0 = (int)floor(src_y);
            if (ix0 < 0 || iy0 < 0 || ix0 + 1 >= src->width || iy0 + 1 >= src->height) continue;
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

/* Normalizes uneven photo lighting by dividing each pixel by its local integral-image mean. */
se_status_t se_preprocess_normalize_lighting(const se_image_t *src, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;
    se_image_t gray_buf = {0};
    const se_image_t *gray_img = src;
    if (src->channels != 1) {
        se_status_t status = se_image_to_gray(src, &gray_buf);
        if (status != SE_OK) return status;
        gray_img = &gray_buf;
    }
    int width = gray_img->width, height = gray_img->height;
    se_status_t status = se_image_alloc(dst, width, height, 1);
    if (status != SE_OK) { se_image_free(&gray_buf); return status; }

    size_t integ_w = (size_t)(width + 1);
    double *integ = calloc(integ_w * (size_t)(height + 1), sizeof(double));
    if (!integ) { se_image_free(&gray_buf); se_image_free(dst); return SE_ERR_NOMEM; }
    for (int pos_y = 0; pos_y < height; ++pos_y) {
        double row_sum = 0.0;
        const uint8_t *row = gray_img->data + pos_y * gray_img->stride;
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            row_sum += (double)row[pos_x];
            integ[(size_t)(pos_y + 1) * integ_w + (size_t)(pos_x + 1)] =
                integ[(size_t)pos_y * integ_w + (size_t)(pos_x + 1)] + row_sum;
        }
    }
    int rad = (width < height ? width : height) / 16;
    if (rad < 16) rad = 16;
    if (rad > 64) rad = 64;
    for (int pos_y = 0; pos_y < height; ++pos_y) {
        int min_y = pos_y - rad < 0 ? 0 : pos_y - rad;
        int max_y = pos_y + rad >= height ? height - 1 : pos_y + rad;
        const uint8_t *src_row = gray_img->data + pos_y * gray_img->stride;
        uint8_t *dst_row = dst->data + pos_y * dst->stride;
        for (int pos_x = 0; pos_x < width; ++pos_x) {
            int min_x = pos_x - rad < 0 ? 0 : pos_x - rad;
            int max_x = pos_x + rad >= width ? width - 1 : pos_x + rad;
            double area = (double)((max_x - min_x + 1) * (max_y - min_y + 1));
            double sum = integ[(size_t)(max_y + 1) * integ_w + (size_t)(max_x + 1)]
                       - integ[(size_t)min_y * integ_w + (size_t)(max_x + 1)]
                       - integ[(size_t)(max_y + 1) * integ_w + (size_t)min_x]
                       + integ[(size_t)min_y * integ_w + (size_t)min_x];
            double bg_mean = sum / area;
            double val = bg_mean > 12.0 ? ((double)src_row[pos_x] / bg_mean) * 245.0 : (double)src_row[pos_x];
            dst_row[pos_x] = (uint8_t)(val < 0.0 ? 0 : (val > 255.0 ? 255 : val + 0.5));
        }
    }
    free(integ);
    se_image_free(&gray_buf);
    return SE_OK;
}

/* Scores sharpness (Laplacian variance) and 0.5%-95% contrast to flag blurry/washed-out pages. */
se_status_t se_ingest_quality_check(const se_image_t *img, se_quality_t *out) {
    if (!img || !img->data || !out || img->width < 3 || img->height < 3)
        return SE_ERR_INVALID_ARG;
    se_image_t gray_buf = {0};
    const se_image_t *gray_img = img;
    if (img->channels != 1) {
        se_status_t status = se_image_to_gray(img, &gray_buf);
        if (status != SE_OK) return status;
        gray_img = &gray_buf;
    }
    int width = gray_img->width, height = gray_img->height;
    int step = width > 1000 ? 2 : 1;
    double sum = 0.0, sum_sq = 0.0;
    size_t sample_count = 0, hist[256] = {0};
    for (int pos_y = 1; pos_y < height - 1; pos_y += step) {
        const uint8_t *up_row = gray_img->data + (pos_y - 1) * gray_img->stride;
        const uint8_t *mid_row = gray_img->data + pos_y * gray_img->stride;
        const uint8_t *dn_row = gray_img->data + (pos_y + 1) * gray_img->stride;
        for (int pos_x = 1; pos_x < width - 1; pos_x += step) {
            double lap = (double)up_row[pos_x] + (double)dn_row[pos_x] + (double)mid_row[pos_x - 1]
                       + (double)mid_row[pos_x + 1] - 4.0 * (double)mid_row[pos_x];
            sum += lap;
            sum_sq += lap * lap;
            hist[mid_row[pos_x]]++;
            sample_count++;
        }
    }
    double mean = sample_count > 0 ? sum / (double)sample_count : 0.0;
    double var = sample_count > 0 ? (sum_sq / (double)sample_count) - mean * mean : 0.0;
    size_t pct_low = sample_count / 200, pct_high = (sample_count * 95) / 100, acc = 0;
    int luma_low = -1, luma_high = 255;
    for (int i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc >= pct_low && luma_low < 0) luma_low = i;
        if (acc >= pct_high) { luma_high = i; break; }
    }
    if (luma_low < 0) luma_low = 0;
    out->blur_score = var > 0.0 ? var : 0.0;
    out->contrast = (double)(luma_high - luma_low) / 255.0;
    out->acceptable = (out->blur_score >= 25.0 && out->contrast >= 0.15);
    se_image_free(&gray_buf);
    return SE_OK;
}
