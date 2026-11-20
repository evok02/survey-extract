#include "eval.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_COLS 80
#define MAX_ROWS 128
#define GRID_ITEMS 29

typedef struct {
    int id, cohort, semester;
    int values[GRID_ITEMS];
} gt_row_t;

typedef struct {
    const char *name;
    int cohort, semester;
    int ok, tot, b10_ok, b10_tot, b9_ok, b9_tot, b8_ok, b8_tot;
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

static int load_gt(const char *path, gt_row_t *rows, int cap) {
    FILE *fp = se_fopen_utf8(path, "rb");
    char line[4096], *hdr[MAX_COLS];
    int map[GRID_ITEMS], count = 0;
    if (!fp || !fgets(line, sizeof(line), fp)) { if (fp) fclose(fp); return -1; }
    int nh = split_csv_line(line, hdr, MAX_COLS);
    int c_id = find_col(hdr, nh, "ID"), c_coh = find_col(hdr, nh, "Cohort");
    int c_sem = find_col(hdr, nh, "Semester");
    if (c_id < 0 || c_coh < 0 || c_sem < 0) { fclose(fp); return -1; }
    for (int i = 0; i < 18; ++i) { char k[16]; snprintf(k, sizeof(k), "B10_%d", 18 - i); map[i] = find_col(hdr, nh, k); }
    for (int i = 0; i < 8; ++i) { char k[16]; snprintf(k, sizeof(k), "B9_%d", 8 - i); map[18 + i] = find_col(hdr, nh, k); }
    for (int i = 0; i < 3; ++i) { char k[16]; snprintf(k, sizeof(k), "B8_%d", 3 - i); map[26 + i] = find_col(hdr, nh, k); }
    while (count < cap && fgets(line, sizeof(line), fp)) {
        char *cols[MAX_COLS];
        int nc = split_csv_line(line, cols, MAX_COLS);
        if (nc <= c_sem || !cols[c_id][0]) continue;
        gt_row_t *r = &rows[count++];
        r->id = atoi(cols[c_id]); r->cohort = atoi(cols[c_coh]); r->semester = atoi(cols[c_sem]);
        for (int i = 0; i < GRID_ITEMS; ++i) {
            int idx = map[i];
            r->values[i] = (idx >= 0 && idx < nc && cols[idx][0]) ? atoi(cols[idx]) : -1;
        }
    }
    fclose(fp);
    return count;
}

static double pair_agree(const gt_row_t *p, const gt_row_t *t) {
    int ok = 0, tot = 0;
    for (int i = 0; i < GRID_ITEMS; ++i) {
        if (t->values[i] < 0) continue;
        tot++;
        if (p->values[i] == t->values[i]) ok++;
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
            for (int k = 0; k < GRID_ITEMS; ++k) {
                if (t->values[k] < 0) continue;
                int hit = (p->values[k] == t->values[k]) ? 1 : 0;
                b->tot++; b->ok += hit;
                if (k < 18) { b->b10_tot++; b->b10_ok += hit; }
                else if (k < 26) { b->b9_tot++; b->b9_ok += hit; }
                else { b->b8_tot++; b->b8_ok += hit; }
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

    batch_acc_t bs[3] = {
        {"Coh1Sem1", 1, 1, 0, 0, 0, 0, 0, 0, 0, 0},
        {"Coh1Sem2", 1, 3, 0, 0, 0, 0, 0, 0, 0, 0},
        {"Coh2Sem1", 2, 1, 0, 0, 0, 0, 0, 0, 0, 0}
    };
    int tot_ok = 0, tot_all = 0;
    for (int i = 0; i < 3; ++i) {
        if (eval_batch(pred, np, truth, nt, &bs[i]) != SE_OK) return 1;
        tot_ok += bs[i].ok; tot_all += bs[i].tot;
        printf("%s: %.1f%% (%d/%d) | B10=%.1f%% B9=%.1f%% B8=%.1f%%\n",
               bs[i].name, pct(bs[i].ok, bs[i].tot), bs[i].ok, bs[i].tot,
               pct(bs[i].b10_ok, bs[i].b10_tot), pct(bs[i].b9_ok, bs[i].b9_tot),
               pct(bs[i].b8_ok, bs[i].b8_tot));
    }
    double overall = tot_all > 0 ? (double)tot_ok / (double)tot_all : 0.0;
    printf("Overall: %.2f%% (%d/%d)\n", overall * 100.0, tot_ok, tot_all);
    if (out_md) {
        FILE *fp = se_fopen_utf8(out_md, "wb");
        if (fp) {
            fprintf(fp, "# Ground-Truth Accuracy (Layout-A, Hungarian Assignment)\n\n"
                        "| Batch | Exact-Match | B10 | B9 | B8 |\n|---|---|---|---|---|\n");
            for (int i = 0; i < 3; ++i) {
                fprintf(fp, "| %s | **%.1f%%** (%d/%d) | %.1f%% | %.1f%% | %.1f%% |\n",
                        bs[i].name, pct(bs[i].ok, bs[i].tot), bs[i].ok, bs[i].tot,
                        pct(bs[i].b10_ok, bs[i].b10_tot), pct(bs[i].b9_ok, bs[i].b9_tot),
                        pct(bs[i].b8_ok, bs[i].b8_tot));
            }
            fprintf(fp, "\n**Overall: %.2f%% (%d/%d)**\n", overall * 100.0, tot_ok, tot_all);
            fclose(fp);
        }
    }
    return overall >= min_acc ? 0 : 1;
}
