#include "eval.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_COLS 80
#define MAX_ROWS 128
#define TOTAL_ITEMS 51 /* 0..3 B1..B4, 4..10 B5, 11..16 B6, 17..21 B7, 22..24 B8, 25..32 B9, 33..50 B10 */

typedef struct {
    int id, cohort, semester;
    char vals[TOTAL_ITEMS][16];
} gt_row_t;

typedef struct {
    const char *name;
    int cohort, semester;
    int ok_a, tot_a, ok_b, tot_b;
    int b_ok[7], b_tot[7]; /* 0:B1-4, 1:B5, 2:B6, 3:B7, 4:B8, 5:B9, 6:B10 */
} batch_acc_t;

static int split_csv_line(char *line, char **cols, int cap) {
    int n = 0;
    char *p = line;
    while (*p && (*p == '\r' || *p == '\n')) p++;
    while (n < cap) {
        if (*p == '"') {
            cols[n++] = ++p;
            while (*p && !(*p == '"' && (p[1] == ',' || p[1] == '\r' || p[1] == '\n' || !p[1]))) p++;
            if (*p == '"') *p++ = '\0';
        } else {
            cols[n++] = p;
            while (*p && *p != ',' && *p != '\r' && *p != '\n') p++;
        }
        if (*p == ',') *p++ = '\0';
        else { *p = '\0'; break; }
    }
    return n;
}

static int find_col(char **hdr, int ncols, const char *name) {
    for (int i = 0; i < ncols; ++i) if (strcmp(hdr[i], name) == 0) return i;
    return -1;
}

static int block_of(int idx) {
    if (idx < 4) return 0;
    if (idx < 11) return 1;
    if (idx < 17) return 2;
    if (idx < 22) return 3;
    if (idx < 25) return 4;
    if (idx < 33) return 5;
    return 6;
}

static int load_gt(const char *path, gt_row_t *rows, int cap) {
    static const char *k_cols[TOTAL_ITEMS] = {
        "B1_1","B2_1","B3_1","B4_1",
        "B5_1","B5_2","B5_3","B5_4","B5_5","B5_6","B5_7",
        "B6_1","B6_2","B6_3","B6_4","B6_5","B6_6",
        "B7_1","B7_2","B7_3","B7_4","B7_5",
        "B8_1","B8_2","B8_3",
        "B9_1","B9_2","B9_3","B9_4","B9_5","B9_6","B9_7","B9_8",
        "B10_1","B10_2","B10_3","B10_4","B10_5","B10_6","B10_7","B10_8","B10_9",
        "B10_10","B10_11","B10_12","B10_13","B10_14","B10_15","B10_16","B10_17","B10_18"
    };
    FILE *fp = se_fopen_utf8(path, "rb");
    char line[4096], *hdr[MAX_COLS];
    int map[TOTAL_ITEMS], count = 0;
    if (!fp || !fgets(line, sizeof(line), fp)) { if (fp) fclose(fp); return -1; }
    int nh = split_csv_line(line, hdr, MAX_COLS);
    int c_id = find_col(hdr, nh, "ID"), c_coh = find_col(hdr, nh, "Cohort");
    int c_sem = find_col(hdr, nh, "Semester");
    if (c_id < 0 || c_coh < 0 || c_sem < 0) { fclose(fp); return -1; }
    for (int i = 0; i < TOTAL_ITEMS; ++i) map[i] = find_col(hdr, nh, k_cols[i]);

    while (count < cap && fgets(line, sizeof(line), fp)) {
        char *cols[MAX_COLS];
        int nc = split_csv_line(line, cols, MAX_COLS);
        if (nc <= c_sem || !cols[c_id][0]) continue;
        gt_row_t *r = &rows[count++];
        memset(r, 0, sizeof(*r));
        r->id = atoi(cols[c_id]); r->cohort = atoi(cols[c_coh]); r->semester = atoi(cols[c_sem]);
        for (int i = 0; i < TOTAL_ITEMS; ++i) {
            int idx = map[i];
            if (idx >= 0 && idx < nc && cols[idx][0]) {
                snprintf(r->vals[i], sizeof(r->vals[i]), "%s", cols[idx]);
            }
        }
    }
    fclose(fp);
    return count;
}

static double pair_agree(const gt_row_t *p, const gt_row_t *t) {
    int ok = 0, tot = 0;
    for (int i = 0; i < TOTAL_ITEMS; ++i) {
        if (!t->vals[i][0]) continue;
        tot++;
        if (strcmp(p->vals[i], t->vals[i]) == 0) ok++;
    }
    return tot > 0 ? (double)ok / (double)tot : 0.0;
}

static se_status_t eval_batch(const gt_row_t *all_p, int np_all, const gt_row_t *all_t, int nt_all,
                              batch_acc_t *b) {
    gt_row_t ps[MAX_ROWS], ts[MAX_ROWS];
    int np = 0, nt = 0;
    for (int i = 0; i < np_all; ++i)
        if (all_p[i].cohort == b->cohort && all_p[i].semester == b->semester) ps[np++] = all_p[i];
    for (int i = 0; i < nt_all; ++i)
        if (all_t[i].cohort == b->cohort && all_t[i].semester == b->semester) ts[nt++] = all_t[i];
    if (np == 0 || nt == 0 || np > nt) return SE_ERR_PARSE;

    double *sc = malloc((size_t)np * (size_t)nt * sizeof(double));
    int *asgn = malloc((size_t)np * sizeof(int));
    if (!sc || !asgn) { free(sc); free(asgn); return SE_ERR_NOMEM; }
    for (int i = 0; i < np; ++i)
        for (int j = 0; j < nt; ++j) sc[i * nt + j] = pair_agree(&ps[i], &ts[j]);
    se_status_t st = se_eval_hungarian_max(sc, (size_t)np, (size_t)nt, asgn, NULL);
    if (st == SE_OK) {
        for (int i = 0; i < np; ++i) {
            const gt_row_t *p = &ps[i], *t = &ts[asgn[i]];
            for (int k = 0; k < TOTAL_ITEMS; ++k) {
                if (!t->vals[k][0]) continue;
                int hit = (strcmp(p->vals[k], t->vals[k]) == 0) ? 1 : 0;
                int blk = block_of(k);
                b->b_tot[blk]++; b->b_ok[blk] += hit;
                if (k < 22) { b->tot_b++; b->ok_b += hit; }
                else { b->tot_a++; b->ok_a += hit; }
            }
        }
    }
    free(sc); free(asgn);
    return st;
}

static double pct(int a, int b) { return b > 0 ? 100.0 * (double)a / (double)b : 0.0; }

int main(int argc, char **argv) {
    const char *answers_csv = "examples/Answers(Tabelle1).csv";
    const char *pred_csv = NULL, *out_md = NULL;
    double min_acc = 0.90;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--answers") == 0 && i + 1 < argc) answers_csv = argv[++i];
        else if (strcmp(argv[i], "--predictions") == 0 && i + 1 < argc) pred_csv = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
        else if (strcmp(argv[i], "--min-accuracy") == 0 && i + 1 < argc) min_acc = atof(argv[++i]);
    }
    if (!se_path_exists(answers_csv)) return 77;
    gt_row_t truth[MAX_ROWS], pred[MAX_ROWS];
    int nt = load_gt(answers_csv, truth, MAX_ROWS);
    if (nt <= 0) return 2;
    if (!pred_csv) return 77;
    int np = load_gt(pred_csv, pred, MAX_ROWS);
    if (np <= 0) return 2;

    batch_acc_t bs[3];
    memset(bs, 0, sizeof(bs));
    bs[0].name = "Coh1Sem1"; bs[0].cohort = 1; bs[0].semester = 1;
    bs[1].name = "Coh1Sem2"; bs[1].cohort = 1; bs[1].semester = 3;
    bs[2].name = "Coh2Sem1"; bs[2].cohort = 2; bs[2].semester = 1;

    int ok_a = 0, tot_a = 0, ok_b = 0, tot_b = 0;
    for (int i = 0; i < 3; ++i) {
        if (eval_batch(pred, np, truth, nt, &bs[i]) != SE_OK) return 1;
        ok_a += bs[i].ok_a; tot_a += bs[i].tot_a;
        ok_b += bs[i].ok_b; tot_b += bs[i].tot_b;
        printf("%s: Front=%.1f%% (B1-4=%.1f%% B5=%.1f%% B6=%.1f%% B7=%.1f%%) | "
               "Back=%.1f%% (B8=%.1f%% B9=%.1f%% B10=%.1f%%)\n",
               bs[i].name, pct(bs[i].ok_b, bs[i].tot_b),
               pct(bs[i].b_ok[0], bs[i].b_tot[0]), pct(bs[i].b_ok[1], bs[i].b_tot[1]),
               pct(bs[i].b_ok[2], bs[i].b_tot[2]), pct(bs[i].b_ok[3], bs[i].b_tot[3]),
               pct(bs[i].ok_a, bs[i].tot_a), pct(bs[i].b_ok[4], bs[i].b_tot[4]),
               pct(bs[i].b_ok[5], bs[i].b_tot[5]), pct(bs[i].b_ok[6], bs[i].b_tot[6]));
    }
    double overall_all = (tot_a + tot_b) > 0 ? (double)(ok_a + ok_b) / (double)(tot_a + tot_b) : 0.0;
    printf("Overall Front (B1-B7): %.2f%% (%d/%d) | Back (B8-B10): %.2f%% (%d/%d) | Combined: %.2f%% (%d/%d)\n",
           pct(ok_b, tot_b), ok_b, tot_b, pct(ok_a, tot_a), ok_a, tot_a,
           overall_all * 100.0, ok_a + ok_b, tot_a + tot_b);

    if (out_md) {
        FILE *fp = se_fopen_utf8(out_md, "wb");
        if (fp) {
            fprintf(fp, "# Ground-Truth Accuracy (Front B1–B7 + Back B8–B10, Hungarian Assignment)\n\n"
                        "| Batch | Front (B1–B7) | B1–4 | B5 | B6 | B7 | Back (B8–B10) | B8 | B9 | B10 |\n"
                        "|---|---|---|---|---|---|---|---|---|---|\n");
            for (int i = 0; i < 3; ++i) {
                fprintf(fp, "| %s | **%.1f%%** | %.1f%% | %.1f%% | %.1f%% | %.1f%% | "
                            "**%.1f%%** | %.1f%% | %.1f%% | %.1f%% |\n",
                        bs[i].name, pct(bs[i].ok_b, bs[i].tot_b),
                        pct(bs[i].b_ok[0], bs[i].b_tot[0]), pct(bs[i].b_ok[1], bs[i].b_tot[1]),
                        pct(bs[i].b_ok[2], bs[i].b_tot[2]), pct(bs[i].b_ok[3], bs[i].b_tot[3]),
                        pct(bs[i].ok_a, bs[i].tot_a), pct(bs[i].b_ok[4], bs[i].b_tot[4]),
                        pct(bs[i].b_ok[5], bs[i].b_tot[5]), pct(bs[i].b_ok[6], bs[i].b_tot[6]));
            }
            fprintf(fp, "\n- **Front (B1–B7):** %.2f%% (%d/%d)\n"
                        "- **Back (B8–B10):** %.2f%% (%d/%d)\n"
                        "- **Combined (B1–B10):** **%.2f%% (%d/%d)**\n",
                    pct(ok_b, tot_b), ok_b, tot_b, pct(ok_a, tot_a), ok_a, tot_a,
                    overall_all * 100.0, ok_a + ok_b, tot_a + tot_b);
            fclose(fp);
        }
    }
    return overall_all >= min_acc ? 0 : 1;
}
