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
    int count = 0;
    char *cursor = line;
    while (*cursor && (*cursor == '\r' || *cursor == '\n')) cursor++;
    while (count < cap) {
        if (*cursor == '"') {
            cols[count++] = ++cursor;
            while (*cursor && !(*cursor == '"' &&
                   (cursor[1] == ',' || cursor[1] == '\r' || cursor[1] == '\n' || !cursor[1])))
                cursor++;
            if (*cursor == '"') *cursor++ = '\0';
        } else {
            cols[count++] = cursor;
            while (*cursor && *cursor != ',' && *cursor != '\r' && *cursor != '\n') cursor++;
        }
        if (*cursor == ',') *cursor++ = '\0';
        else { *cursor = '\0'; break; }
    }
    return count;
}

static bool is_meta_col(const char *name) {
    return strcmp(name, "ID") == 0 || strcmp(name, "respondent_id") == 0 ||
           strcmp(name, "Cohort") == 0 || strcmp(name, "Semester") == 0 || strcmp(name, "Flag") == 0;
}

static void csv_free(csv_table_t *table) {
    if (!table) return;
    for (int row_idx = 0; row_idx < table->nrows; ++row_idx) {
        for (int col_idx = 0; col_idx < table->ncols; ++col_idx)
            free(table->rows[row_idx].cells[col_idx]);
        free(table->rows[row_idx].cells);
    }
    free(table->rows);
    memset(table, 0, sizeof(*table));
}

static bool csv_load(const char *path, csv_table_t *table) {
    FILE *file = se_fopen_utf8(path, "rb");
    char line[8192], *cols[MAX_COLS];
    memset(table, 0, sizeof(*table));
    table->id_col = -1;
    if (!file || !fgets(line, sizeof(line), file)) { if (file) fclose(file); return false; }
    table->ncols = split_csv_line(line, cols, MAX_COLS);
    for (int col_idx = 0; col_idx < table->ncols; ++col_idx) {
        snprintf(table->col_names[col_idx], sizeof(table->col_names[col_idx]), "%s", cols[col_idx]);
        if (strcmp(cols[col_idx], "respondent_id") == 0 ||
            (table->id_col < 0 && strcmp(cols[col_idx], "ID") == 0))
            table->id_col = col_idx;
    }
    table->rows = calloc(MAX_ROWS, sizeof(csv_row_t));
    if (!table->rows) { fclose(file); return false; }
    while (table->nrows < MAX_ROWS && fgets(line, sizeof(line), file)) {
        int num_cols = split_csv_line(line, cols, MAX_COLS);
        if (num_cols <= 0 || !cols[0][0]) continue;
        csv_row_t *row = &table->rows[table->nrows++];
        row->cells = calloc((size_t)table->ncols, sizeof(char *));
        if (!row->cells) { fclose(file); csv_free(table); return false; }
        if (table->id_col >= 0 && table->id_col < num_cols)
            snprintf(row->id, sizeof(row->id), "%s", cols[table->id_col]);
        for (int col_idx = 0; col_idx < table->ncols; ++col_idx) {
            const char *val = (col_idx < num_cols) ? cols[col_idx] : "";
            size_t len = strlen(val);
            row->cells[col_idx] = malloc(len + 1);
            if (row->cells[col_idx]) memcpy(row->cells[col_idx], val, len + 1);
        }
    }
    fclose(file);
    return table->nrows > 0;
}

static double row_agree(const csv_row_t *pred_row, const csv_row_t *truth_row,
                        const int *pcol, const int *tcol, int nshared) {
    int ok = 0, tot = 0;
    for (int col_idx = 0; col_idx < nshared; ++col_idx) {
        const char *truth_val = truth_row->cells[tcol[col_idx]];
        if (!truth_val || !truth_val[0]) continue;
        tot++;
        if (strcmp(pred_row->cells[pcol[col_idx]], truth_val) == 0) ok++;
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
    for (int col_idx = 0; col_idx < pred.ncols; ++col_idx) {
        if (is_meta_col(pred.col_names[col_idx])) continue;
        for (int j = 0; j < truth.ncols; ++j) {
            if (strcmp(pred.col_names[col_idx], truth.col_names[j]) == 0) {
                pcol[nshared] = col_idx; tcol[nshared] = j; nshared++;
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
        double *scores = malloc((size_t)pred.nrows * (size_t)truth.nrows * sizeof(double));
        if (!scores) { free(assign); csv_free(&truth); csv_free(&pred); return 2; }
        for (int i = 0; i < pred.nrows; ++i)
            for (int j = 0; j < truth.nrows; ++j)
                scores[i * truth.nrows + j] = row_agree(&pred.rows[i], &truth.rows[j], pcol, tcol, nshared);
        se_eval_hungarian_max(scores, (size_t)pred.nrows, (size_t)truth.nrows, assign, NULL);
        free(scores);
    }

    int col_ok[MAX_COLS] = {0}, col_tot[MAX_COLS] = {0}, ok = 0, tot = 0;
    for (int i = 0; i < pred.nrows; ++i) {
        if (assign[i] < 0) continue;
        for (int col_idx = 0; col_idx < nshared; ++col_idx) {
            const char *truth_val = truth.rows[assign[i]].cells[tcol[col_idx]];
            if (!truth_val || !truth_val[0]) continue;
            col_tot[col_idx]++; tot++;
            if (strcmp(pred.rows[i].cells[pcol[col_idx]], truth_val) == 0) { col_ok[col_idx]++; ok++; }
        }
    }
    double acc = tot > 0 ? (double)ok / (double)tot : 0.0;
    printf("Matched %d forms across %d shared columns | Exact-match: %.2f%% (%d/%d)\n",
           pred.nrows, nshared, acc * 100.0, ok, tot);

    if (out_md) {
        FILE *file = se_fopen_utf8(out_md, "wb");
        if (file) {
            fprintf(file, "# Ground-Truth Accuracy Report\n\n"
                          "- **Forms evaluated:** %d\n- **Shared columns:** %d\n"
                          "- **Overall exact-match:** **%.2f%% (%d/%d)**\n\n"
                          "| Question | Exact-Match | Correct / Total |\n|---|---|---|\n",
                    pred.nrows, nshared, acc * 100.0, ok, tot);
            for (int col_idx = 0; col_idx < nshared; ++col_idx) {
                double pct = col_tot[col_idx] > 0
                                 ? 100.0 * (double)col_ok[col_idx] / (double)col_tot[col_idx] : 0.0;
                fprintf(file, "| `%s` | %.1f%% | %d / %d |\n",
                        pred.col_names[pcol[col_idx]], pct, col_ok[col_idx], col_tot[col_idx]);
            }
            fclose(file);
        }
    }
    free(assign);
    csv_free(&truth);
    csv_free(&pred);
    return acc >= min_acc ? 0 : 1;
}
