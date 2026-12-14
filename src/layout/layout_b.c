#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include <stdlib.h>
#include <string.h>

static int cmp_y_b(const void *a, const void *b) { return ((const se_rect_t *)a)->y - ((const se_rect_t *)b)->y; }
static int cmp_x_b(const void *a, const void *b) { return ((const se_rect_t *)a)->x - ((const se_rect_t *)b)->x; }

static int pick_single(const se_image_t *img, uint8_t bg, const se_rect_t *boxes, int n) {
    int best = -1;
    double bf = 0.0;
    for (int i = 0; i < n; ++i) {
        se_omr_score_t sc;
        if (se_omr_score_box_adaptive(img, boxes[i], bg, &sc) != SE_OK) continue;
        double eff = sc.struck_through ? sc.fill_ratio * 0.35 : sc.fill_ratio;
        if (eff > bf && (sc.marked || eff >= 0.10)) { bf = eff; best = i; }
    }
    return best;
}

se_status_t se_layout_detect_front_page(const se_box_list_t *boxes, int img_w, int img_h,
                                        se_layout_b_t *out) {
    if (!boxes || !out || img_w <= 0 || img_h <= 0) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    se_rect_t *demo = malloc((boxes->count + 1) * sizeof(se_rect_t));
    se_rect_t *tbl = malloc((boxes->count + 1) * sizeof(se_rect_t));
    if (!demo || !tbl) { free(demo); free(tbl); return SE_ERR_NOMEM; }

    size_t nd = 0, nt = 0;
    int y_split = img_h * 48 / 100;
    int min_tbl = img_w / 72;
    for (size_t i = 0; i < boxes->count; ++i) {
        se_rect_t b = boxes->boxes[i];
        if (b.y > img_h * 27 / 100 && b.y < y_split && b.x < img_w * 60 / 100 &&
            b.w >= img_w / 92 && b.w <= img_w / 62 && abs(b.w - b.h) <= 2) {
            demo[nd++] = b;
        } else if (b.y >= y_split && b.x > img_w * 50 / 100 && b.w >= min_tbl && b.h >= min_tbl) {
            tbl[nt++] = b;
        }
    }

    int y_tol = img_h / 120;
    if (y_tol < 8) y_tol = 8;

    if (nd >= 12) {
        qsort(demo, nd, sizeof(se_rect_t), cmp_y_b);
        int row = 0, prev_y = 0;
        int min_row_dy = img_h / 30;
        for (size_t i = 0; i < nd && row < 4;) {
            size_t j = i + 1;
            while (j < nd && demo[j].y - demo[i].y <= y_tol) j++;
            size_t cnt = j - i;
            qsort(demo + i, cnt, sizeof(se_rect_t), cmp_x_b);
            se_rect_t filt[8];
            int nf = 0, min_gap = img_w / 14;
            for (size_t k = 0; k < cnt && nf < 8; ++k) {
                if (nf == 0 || (demo[i + k].x - filt[nf - 1].x) >= min_gap) {
                    filt[nf++] = demo[i + k];
                }
            }
            bool aligned = (row == 0) ||
                           (abs(filt[0].x - out->b1[0].x) <= 10 && (filt[0].y - prev_y) >= min_row_dy);
            if (aligned && row == 0 && nf == 4) { memcpy(out->b1, filt, 4 * sizeof(se_rect_t)); prev_y = filt[0].y; row++; }
            else if (aligned && row == 1 && nf == 4) { memcpy(out->b2, filt, 4 * sizeof(se_rect_t)); prev_y = filt[0].y; row++; }
            else if (aligned && row == 2 && nf == 2 && (filt[1].x - filt[0].x) < img_w / 6) {
                memcpy(out->b3, filt, 2 * sizeof(se_rect_t)); prev_y = filt[0].y; row++;
            } else if (aligned && row == 3 && nf == 2 && (filt[1].x - filt[0].x) < img_w / 6) {
                memcpy(out->b4, filt, 2 * sizeof(se_rect_t)); prev_y = filt[0].y; row++;
            }
            i = j;
        }
        out->valid_demo = (row == 4);
    }

    if (nt >= 40) {
        qsort(tbl, nt, sizeof(se_rect_t), cmp_y_b);
        int r5 = 0, r6 = 0, r7 = 0, r7n = 0;
        for (size_t i = 0; i < nt;) {
            size_t j = i + 1;
            while (j < nt && tbl[j].y - tbl[i].y <= y_tol) j++;
            size_t cnt = j - i;
            qsort(tbl + i, cnt, sizeof(se_rect_t), cmp_x_b);
            if (r5 < 7 && cnt == 1) out->b5[r5++] = tbl[i];
            else if (r5 == 7 && r6 < 6 && cnt == 5) { memcpy(out->b6[r6++], tbl + i, 5 * sizeof(se_rect_t)); }
            else if (r6 == 6 && r7 < 3 && cnt == 5) { memcpy(out->b7[r7++], tbl + i, 5 * sizeof(se_rect_t)); }
            else if (r7 == 3 && r7n < 2 && cnt == 1) out->b7_na[r7n++] = tbl[i];
            i = j;
        }
        out->valid_tables = (r5 == 7 && r6 == 6 && r7 == 3 && r7n == 2);
    }

    free(demo);
    free(tbl);
    return (out->valid_demo || out->valid_tables) ? SE_OK : SE_ERR_PARSE;
}

typedef struct {
    long sx, sy, sw, sh;
    int count;
} box_cluster_t;

se_status_t se_layout_detect_front_consensus(const se_box_list_t *pages, size_t n,
                                             int img_w, int img_h, se_layout_b_t *out) {
    if (!pages || n == 0 || !out || img_w <= 0 || img_h <= 0) return SE_ERR_INVALID_ARG;
    if (n == 1) return se_layout_detect_front_page(&pages[0], img_w, img_h, out);

    box_cluster_t *cl = calloc(1024, sizeof(box_cluster_t));
    if (!cl) return SE_ERR_NOMEM;
    size_t nc = 0;
    int y_split = img_h * 48 / 100;

    for (size_t p = 0; p < n; ++p) {
        for (size_t i = 0; i < pages[p].count; ++i) {
            se_rect_t b = pages[p].boxes[i];
            int tol = (b.y < y_split) ? 18 : 10;
            size_t match = nc;
            for (size_t c = 0; c < nc; ++c) {
                int cx = (int)(cl[c].sx / cl[c].count);
                int cy = (int)(cl[c].sy / cl[c].count);
                int cw = (int)(cl[c].sw / cl[c].count);
                if (abs(b.x - cx) <= tol && abs(b.y - cy) <= tol && abs(b.w - cw) <= 4) {
                    match = c;
                    break;
                }
            }
            if (match == nc && nc < 1024) nc++;
            if (match < nc) {
                cl[match].sx += b.x; cl[match].sy += b.y;
                cl[match].sw += b.w; cl[match].sh += b.h;
                cl[match].count++;
            }
        }
    }

    se_rect_t *merged = malloc((nc + 1) * sizeof(se_rect_t));
    if (!merged) { free(cl); return SE_ERR_NOMEM; }
    size_t nm = 0;
    for (size_t c = 0; c < nc; ++c) {
        int cy = (int)(cl[c].sy / cl[c].count);
        int req = (cy < y_split) ? 2 : (n >= 6 ? (int)(n / 3) : 2);
        if (cl[c].count >= req) {
            merged[nm++] = (se_rect_t){
                (int)(cl[c].sx / cl[c].count), cy,
                (int)(cl[c].sw / cl[c].count), (int)(cl[c].sh / cl[c].count)
            };
        }
    }
    se_box_list_t bl = {merged, nm};
    se_status_t st = se_layout_detect_front_page(&bl, img_w, img_h, out);
    free(merged);
    free(cl);
    return st;
}

static int cmp_int_b(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static bool find_group_shift(const se_rect_t *arr, int n, const se_box_list_t *pb,
                             int search, int *dx_out, int *dy_out) {
    int dxs[64], dys[64];
    size_t nd = 0;
    for (int k = 0; k < n; ++k) {
        se_rect_t b = arr[k];
        int best_d2 = search * search + 1, bdx = 0, bdy = 0;
        for (size_t i = 0; i < pb->count; ++i) {
            int ox = pb->boxes[i].x - b.x, oy = pb->boxes[i].y - b.y;
            if (ox < -search || ox > search || oy < -search || oy > search) continue;
            if (pb->boxes[i].w < b.w * 70 / 100 || pb->boxes[i].w > b.w * 135 / 100) continue;
            int d2 = ox * ox + oy * oy;
            if (d2 < best_d2) { best_d2 = d2; bdx = ox; bdy = oy; }
        }
        if (best_d2 <= search * search && nd < 64) { dxs[nd] = bdx; dys[nd] = bdy; nd++; }
    }
    if (nd < 3) return false;
    qsort(dxs, nd, sizeof(int), cmp_int_b);
    qsort(dys, nd, sizeof(int), cmp_int_b);
    *dx_out = dxs[nd / 2];
    *dy_out = dys[nd / 2];
    return true;
}

static void shift_and_snap(se_rect_t *arr, int n, const se_box_list_t *pb,
                           int dx, int dy, int snap_tol) {
    for (int k = 0; k < n; ++k) {
        se_rect_t b = arr[k];
        b.x += dx;
        b.y += dy;
        se_rect_t chosen = b;
        int best_d2 = snap_tol * snap_tol + 1;
        for (size_t i = 0; i < pb->count; ++i) {
            int ox = pb->boxes[i].x - b.x, oy = pb->boxes[i].y - b.y;
            int d2 = ox * ox + oy * oy;
            if (d2 < best_d2 && pb->boxes[i].w >= b.w * 75 / 100 &&
                pb->boxes[i].w <= b.w * 130 / 100) {
                best_d2 = d2;
                chosen = pb->boxes[i];
            }
        }
        arr[k] = chosen;
    }
}

se_status_t se_layout_snap_front_page(const se_layout_b_t *base, const se_box_list_t *page_boxes,
                                      int img_w, se_layout_b_t *snapped) {
    if (!base || !snapped) return SE_ERR_INVALID_ARG;
    *snapped = *base;
    if (!page_boxes || page_boxes->count == 0) return SE_OK;

    int search = img_w > 0 ? img_w / 35 : 32;
    int snap_tol = img_w > 0 ? img_w / 200 : 6;
    if (snap_tol < 6) snap_tol = 6;

    int tdx = 0, tdy = 0;
    if (base->valid_tables) {
        se_rect_t b6_flat[30];
        for (int r = 0; r < 6; ++r) memcpy(b6_flat + r * 5, base->b6[r], 5 * sizeof(se_rect_t));
        find_group_shift(b6_flat, 30, page_boxes, search, &tdx, &tdy);
        shift_and_snap(snapped->b5, 7, page_boxes, tdx, tdy, snap_tol);
        for (int r = 0; r < 6; ++r) shift_and_snap(snapped->b6[r], 5, page_boxes, tdx, tdy, snap_tol);
        for (int r = 0; r < 3; ++r) shift_and_snap(snapped->b7[r], 5, page_boxes, tdx, tdy, snap_tol);
        shift_and_snap(snapped->b7_na, 2, page_boxes, tdx, tdy, snap_tol);
    }
    if (base->valid_demo) {
        se_rect_t demo_flat[12];
        memcpy(demo_flat, base->b1, 4 * sizeof(se_rect_t));
        memcpy(demo_flat + 4, base->b2, 4 * sizeof(se_rect_t));
        memcpy(demo_flat + 8, base->b3, 2 * sizeof(se_rect_t));
        memcpy(demo_flat + 10, base->b4, 2 * sizeof(se_rect_t));
        int ddx = tdx, ddy = tdy;
        find_group_shift(demo_flat, 12, page_boxes, search, &ddx, &ddy);
        shift_and_snap(snapped->b1, 4, page_boxes, ddx, ddy, snap_tol);
        shift_and_snap(snapped->b2, 4, page_boxes, ddx, ddy, snap_tol);
        shift_and_snap(snapped->b3, 2, page_boxes, ddx, ddy, snap_tol);
        shift_and_snap(snapped->b4, 2, page_boxes, ddx, ddy, snap_tol);
    }
    return SE_OK;
}

se_status_t se_layout_extract_front_answers(const se_image_t *img, const se_layout_b_t *lb,
                                            se_front_answers_t *out) {
    static const char *k_b1[4] = {"female", "male", "other", "none"};
    static const char *k_b2[4] = {"17-19", "20-25", "26-30", "31+"};
    static const char *k_yn[2] = {"yes", "no"};
    if (!img || !lb || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    uint8_t bg = se_omr_estimate_page_bg(img);
    if (lb->valid_demo) {
        int i1 = pick_single(img, bg, lb->b1, 4);
        int i2 = pick_single(img, bg, lb->b2, 4);
        int i3 = pick_single(img, bg, lb->b3, 2);
        int i4 = pick_single(img, bg, lb->b4, 2);
        if (i1 >= 0) strcpy(out->b1, k_b1[i1]);
        if (i2 >= 0) strcpy(out->b2, k_b2[i2]);
        if (i3 >= 0) strcpy(out->b3, k_yn[i3]);
        if (i4 >= 0) strcpy(out->b4, k_yn[i4]);
    }
    if (lb->valid_tables) {
        for (int r = 0; r < 7; ++r) {
            se_omr_score_t sc;
            out->b5[r] = (se_omr_score_box_adaptive(img, lb->b5[r], bg, &sc) == SE_OK && sc.marked) ? 1 : 0;
        }
        for (int r = 0; r < 6; ++r) {
            int c = pick_single(img, bg, lb->b6[r], 5);
            out->b6[r] = c >= 0 ? c + 1 : -1;
        }
        for (int r = 0; r < 3; ++r) {
            int c = pick_single(img, bg, lb->b7[r], 5);
            out->b7[r] = c >= 0 ? c + 1 : -1;
        }
        for (int r = 0; r < 2; ++r) {
            se_omr_score_t sc;
            out->b7[3 + r] = (se_omr_score_box_adaptive(img, lb->b7_na[r], bg, &sc) == SE_OK && sc.marked) ? 1 : -1;
        }
    }
    return SE_OK;
}

se_status_t se_layout_crop_b11_open_text(const se_image_t *layout_a_img, const char *review_dir,
                                         const char *respondent_id, char *rel_out, size_t cap) {
    if (!layout_a_img || !layout_a_img->data || !review_dir || !respondent_id) return SE_ERR_INVALID_ARG;
    /* On upside-down Layout-A, Q11 "Other reasons (please specify)" sits in top band y=[9%..15%] */
    se_rect_t roi = {
        layout_a_img->width * 28 / 100, layout_a_img->height * 9 / 100,
        layout_a_img->width * 66 / 100, layout_a_img->height * 6 / 100
    };
    se_image_t raw_crop = {0}, upright = {0};
    se_status_t st = se_image_crop(layout_a_img, roi, &raw_crop);
    if (st != SE_OK) return st;
    st = se_preprocess_rotate_90(&raw_crop, 180, &upright);
    se_image_free(&raw_crop);
    if (st != SE_OK) return st;
    st = se_review_save_crop(&upright, (se_rect_t){0, 0, upright.width, upright.height},
                             review_dir, respondent_id, "B11_8T", rel_out, cap);
    se_image_free(&upright);
    return st;
}
