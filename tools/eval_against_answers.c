#include "eval.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_COLS 128
#define MAX_ROWS 512

typedef struct {
    char id[64];
    char **cells;
} csv_row_t;

typedef struct {
    char col_names[MAX_COLS][48];
    int ncols;
    int id_col;
    csv_row_t *rows;
    int nrows;
} csv_table_t;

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

static bool is_meta_col(const char *s) {
    return strcmp(s, "ID") == 0 || strcmp(s, "respondent_id") == 0 ||
           strcmp(s, "Cohort") == 0 || strcmp(s, "Semester") == 0 || strcmp(s, "Flag") == 0;
}

static void csv_free(csv_table_t *t) {
    if (!t) return;
    for (int r = 0; r < t->nrows; ++r) {
        for (int c = 0; c < t->ncols; ++c) free(t->rows[r].cells[c]);
        free(t->rows[r].cells);
    }
    free(t->rows);
    memset(t, 0, sizeof(*t));
}

static bool csv_load(const char *path, csv_table_t *t) {
    FILE *fp = se_fopen_utf8(path, "rb");
    char line[8192], *cols[MAX_COLS];
    memset(t, 0, sizeof(*t));
    t->id_col = -1;
    if (!fp || !fgets(line, sizeof(line), fp)) { if (fp) fclose(fp); return false; }
    t->ncols = split_csv_line(line, cols, MAX_COLS);
    for (int c = 0; c < t->ncols; ++c) {
        snprintf(t->col_names[c], sizeof(t->col_names[c]), "%s", cols[c]);
        if (strcmp(cols[c], "respondent_id") == 0 || (t->id_col < 0 && strcmp(cols[c], "ID") == 0))
            t->id_col = c;
    }
    t->rows = calloc(MAX_ROWS, sizeof(csv_row_t));
    if (!t->rows) { fclose(fp); return false; }
    while (t->nrows < MAX_ROWS && fgets(line, sizeof(line), fp)) {
        int nc = split_csv_line(line, cols, MAX_COLS);
        if (nc <= 0 || !cols[0][0]) continue;
        csv_row_t *r = &t->rows[t->nrows++];
        r->cells = calloc((size_t)t->ncols, sizeof(char *));
        if (!r->cells) { fclose(fp); csv_free(t); return false; }
        if (t->id_col >= 0 && t->id_col < nc) snprintf(r->id, sizeof(r->id), "%s", cols[t->id_col]);
        for (int c = 0; c < t->ncols; ++c) {
            const char *v = (c < nc) ? cols[c] : "";
            size_t len = strlen(v);
            r->cells[c] = malloc(len + 1);
            if (r->cells[c]) memcpy(r->cells[c], v, len + 1);
        }
    }
    fclose(fp);
    return t->nrows > 0;
}

static double row_agree(const csv_row_t *pr, const csv_row_t *tr,
                        const int *pcol, const int *tcol, int nshared) {
    int ok = 0, tot = 0;
    for (int k = 0; k < nshared; ++k) {
        const char *tv = tr->cells[tcol[k]];
        if (!tv || !tv[0]) continue;
        tot++;
        if (strcmp(pr->cells[pcol[k]], tv) == 0) ok++;
    }
    return tot > 0 ? (double)ok / (double)tot : 0.0;
}

int main(int argc, char **argv) {
    const char *answers_csv = NULL, *pred_csv = NULL, *out_md = NULL;
    double min_acc = 0.90;
    bool by_id = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--answers") == 0 && i + 1 < argc) answers_csv = argv[++i];
        else if (strcmp(argv[i], "--predictions") == 0 && i + 1 < argc) pred_csv = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
        else if (strcmp(argv[i], "--min-accuracy") == 0 && i + 1 < argc) min_acc = atof(argv[++i]);
        else if (strcmp(argv[i], "--by-id") == 0) by_id = true;
    }
    if (!answers_csv || !pred_csv) {
        fprintf(stderr, "Usage: se-eval-answers --answers <GT.csv> --predictions <PRED.csv> "
                        "[--out <MD>] [--min-accuracy F] [--by-id]\n");
        return 2;
    }
    csv_table_t truth, pred;
    if (!csv_load(answers_csv, &truth) || !csv_load(pred_csv, &pred)) {
        csv_free(&truth); csv_free(&pred);
        return 2;
    }

    int pcol[MAX_COLS], tcol[MAX_COLS], nshared = 0;
    for (int c = 0; c < pred.ncols; ++c) {
        if (is_meta_col(pred.col_names[c])) continue;
        for (int j = 0; j < truth.ncols; ++j) {
            if (strcmp(pred.col_names[c], truth.col_names[j]) == 0) {
                pcol[nshared] = c; tcol[nshared] = j; nshared++;
                break;
            }
        }
    }
    if (nshared == 0 || pred.nrows > truth.nrows) { csv_free(&truth); csv_free(&pred); return 2; }

    int *assign = malloc((size_t)pred.nrows * sizeof(int));
    if (!assign) { csv_free(&truth); csv_free(&pred); return 2; }
    for (int i = 0; i < pred.nrows; ++i) assign[i] = -1;

    if (by_id) {
        for (int i = 0; i < pred.nrows; ++i) {
            for (int j = 0; j < truth.nrows; ++j) {
                if (strcmp(pred.rows[i].id, truth.rows[j].id) == 0) { assign[i] = j; break; }
            }
        }
    } else {
        double *sc = malloc((size_t)pred.nrows * (size_t)truth.nrows * sizeof(double));
        if (!sc) { free(assign); csv_free(&truth); csv_free(&pred); return 2; }
        for (int i = 0; i < pred.nrows; ++i)
            for (int j = 0; j < truth.nrows; ++j)
                sc[i * truth.nrows + j] = row_agree(&pred.rows[i], &truth.rows[j], pcol, tcol, nshared);
        se_eval_hungarian_max(sc, (size_t)pred.nrows, (size_t)truth.nrows, assign, NULL);
        free(sc);
    }

    int col_ok[MAX_COLS] = {0}, col_tot[MAX_COLS] = {0}, ok = 0, tot = 0;
    for (int i = 0; i < pred.nrows; ++i) {
        if (assign[i] < 0) continue;
        for (int k = 0; k < nshared; ++k) {
            const char *tv = truth.rows[assign[i]].cells[tcol[k]];
            if (!tv || !tv[0]) continue;
            col_tot[k]++; tot++;
            if (strcmp(pred.rows[i].cells[pcol[k]], tv) == 0) { col_ok[k]++; ok++; }
        }
    }
    double acc = tot > 0 ? (double)ok / (double)tot : 0.0;
    printf("Matched %d forms across %d shared columns | Exact-match: %.2f%% (%d/%d)\n",
           pred.nrows, nshared, acc * 100.0, ok, tot);

    if (out_md) {
        FILE *fp = se_fopen_utf8(out_md, "wb");
        if (fp) {
            fprintf(fp, "# Ground-Truth Accuracy Report\n\n"
                        "- **Forms evaluated:** %d\n- **Shared columns:** %d\n"
                        "- **Overall exact-match:** **%.2f%% (%d/%d)**\n\n"
                        "| Question | Exact-Match | Correct / Total |\n|---|---|---|\n",
                    pred.nrows, nshared, acc * 100.0, ok, tot);
            for (int k = 0; k < nshared; ++k) {
                double p = col_tot[k] > 0 ? 100.0 * (double)col_ok[k] / (double)col_tot[k] : 0.0;
                fprintf(fp, "| `%s` | %.1f%% | %d / %d |\n",
                        pred.col_names[pcol[k]], p, col_ok[k], col_tot[k]);
            }
            fclose(fp);
        }
    }
    free(assign);
    csv_free(&truth);
    csv_free(&pred);
    return acc >= min_acc ? 0 : 1;
}
