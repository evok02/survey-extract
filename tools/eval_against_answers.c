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
    int values[GRID_ITEMS]; /* -1 = blank; 0..17 B10_18..1, 18..25 B9_8..1, 26..28 B8_3..1 */
} gt_row_t;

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
    for (int i = 0; i < ncols; ++i) {
        if (strcmp(hdr[i], name) == 0) return i;
    }
    return -1;
}

static int load_ground_truth(const char *path, gt_row_t *rows, int cap) {
    FILE *fp = se_fopen_utf8(path, "rb");
    char line[4096], *hdr[MAX_COLS];
    int map[GRID_ITEMS], count = 0;
    if (!fp || !fgets(line, sizeof(line), fp)) { if (fp) fclose(fp); return -1; }
    int nh = split_csv_line(line, hdr, MAX_COLS);
    int c_id = find_col(hdr, nh, "ID");
    int c_coh = find_col(hdr, nh, "Cohort");
    int c_sem = find_col(hdr, nh, "Semester");
    if (c_id < 0 || c_coh < 0 || c_sem < 0) { fclose(fp); return -1; }

    for (int i = 0; i < 18; ++i) {
        char k[16]; snprintf(k, sizeof(k), "B10_%d", 18 - i);
        map[i] = find_col(hdr, nh, k);
    }
    for (int i = 0; i < 8; ++i) {
        char k[16]; snprintf(k, sizeof(k), "B9_%d", 8 - i);
        map[18 + i] = find_col(hdr, nh, k);
    }
    for (int i = 0; i < 3; ++i) {
        char k[16]; snprintf(k, sizeof(k), "B8_%d", 3 - i);
        map[26 + i] = find_col(hdr, nh, k);
    }

    while (count < cap && fgets(line, sizeof(line), fp)) {
        char *cols[MAX_COLS];
        int nc = split_csv_line(line, cols, MAX_COLS);
        if (nc <= c_sem || !cols[c_id][0]) continue;
        gt_row_t *r = &rows[count++];
        r->id = atoi(cols[c_id]);
        r->cohort = atoi(cols[c_coh]);
        r->semester = atoi(cols[c_sem]);
        for (int i = 0; i < GRID_ITEMS; ++i) {
            int idx = map[i];
            r->values[i] = (idx >= 0 && idx < nc && cols[idx][0]) ? atoi(cols[idx]) : -1;
        }
    }
    fclose(fp);
    return count;
}

static double pair_agreement(const gt_row_t *pred, const gt_row_t *truth, int *matched, int *total) {
    int ok = 0, tot = 0;
    for (int i = 0; i < GRID_ITEMS; ++i) {
        if (truth->values[i] < 0) continue;
        tot++;
        if (pred->values[i] == truth->values[i]) ok++;
    }
    if (matched) *matched = ok;
    if (total) *total = tot;
    return tot > 0 ? (double)ok / (double)tot : 0.0;
}

int main(int argc, char **argv) {
    const char *answers_csv = "examples/Answers(Tabelle1).csv";
    const char *pred_csv = NULL;
    double min_acc = 0.90;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--answers") == 0 && i + 1 < argc) answers_csv = argv[++i];
        else if (strcmp(argv[i], "--predictions") == 0 && i + 1 < argc) pred_csv = argv[++i];
        else if (strcmp(argv[i], "--min-accuracy") == 0 && i + 1 < argc) min_acc = atof(argv[++i]);
    }
    if (!se_path_exists(answers_csv)) {
        fprintf(stderr, "skip: ground-truth CSV missing: %s\n", answers_csv);
        return 77;
    }
    gt_row_t truth[MAX_ROWS];
    int n_truth = load_ground_truth(answers_csv, truth, MAX_ROWS);
    if (n_truth <= 0) { fprintf(stderr, "error: failed to parse %s\n", answers_csv); return 2; }
    printf("Loaded %d ground-truth respondents from %s\n", n_truth, answers_csv);
    if (!pred_csv) {
        fprintf(stderr, "skip: no --predictions CSV supplied (pipeline not yet wired)\n");
        return 77;
    }
    gt_row_t pred[MAX_ROWS];
    int n_pred = load_ground_truth(pred_csv, pred, MAX_ROWS);
    if (n_pred <= 0 || n_pred > n_truth) return 2;

    double *scores = malloc((size_t)n_pred * (size_t)n_truth * sizeof(double));
    int *assign = malloc((size_t)n_pred * sizeof(int));
    if (!scores || !assign) { free(scores); free(assign); return 2; }
    for (int i = 0; i < n_pred; ++i) {
        for (int j = 0; j < n_truth; ++j) {
            scores[i * n_truth + j] = pair_agreement(&pred[i], &truth[j], NULL, NULL);
        }
    }
    se_status_t st = se_eval_hungarian_max(scores, (size_t)n_pred, (size_t)n_truth, assign, NULL);
    int total_ok = 0, total_all = 0;
    if (st == SE_OK) {
        for (int i = 0; i < n_pred; ++i) {
            int ok = 0, tot = 0;
            pair_agreement(&pred[i], &truth[assign[i]], &ok, &tot);
            total_ok += ok;
            total_all += tot;
        }
    }
    free(scores);
    free(assign);
    double acc = total_all > 0 ? (double)total_ok / (double)total_all : 0.0;
    printf("Exact-match accuracy: %.2f%% (%d/%d)\n", acc * 100.0, total_ok, total_all);
    return (st == SE_OK && acc >= min_acc) ? 0 : 1;
}
