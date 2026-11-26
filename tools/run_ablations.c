#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *label;
    const char *flags;
} ablation_cfg_t;

int main(int argc, char **argv) {
    const char *bin_dir = "build/tools";
    const char *examples_dir = "examples";
    const char *out_md = "benchmark/ABLATIONS.md";
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--bin-dir") == 0 && i + 1 < argc) bin_dir = argv[++i];
        else if (strcmp(argv[i], "--examples-dir") == 0 && i + 1 < argc) examples_dir = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
    }
    static const ablation_cfg_t cfgs[3] = {
        {"Consensus grid (no snap, fixed bg)", "--no-snap --fixed-bg"},
        {"Consensus + per-page snap (fixed bg)", "--fixed-bg"},
        {"Full (consensus + snap + adaptive bg)", ""}
    };
    FILE *fp = se_fopen_utf8(out_md, "wb");
    if (!fp) return 2;
    fprintf(fp, "# SurveyExtract Thesis Ablation Results\n\n"
                "| Configuration | Status | Output Accuracy File |\n|---|---|---|\n");
    for (int i = 0; i < 3; ++i) {
        char cmd[1024], pred[256], acc[256];
        snprintf(pred, sizeof(pred), "build/ablation_%d_pred.csv", i);
        snprintf(acc, sizeof(acc), "build/ablation_%d_acc.md", i);
        snprintf(cmd, sizeof(cmd),
                 "\"%s/se-benchmark\" --examples-dir \"%s\" --out \"build/ablation_%d_rep.md\" "
                 "--pred-csv \"%s\" %s && \"%s/se-eval-answers\" "
                 "--answers \"%s/Answers(Tabelle1).csv\" --predictions \"%s\" --out \"%s\" "
                 "--min-accuracy 0.50",
                 bin_dir, examples_dir, i, pred, cfgs[i].flags,
                 bin_dir, examples_dir, pred, acc);
        int rc = system(cmd);
        fprintf(fp, "| %s | %s | `%s` |\n", cfgs[i].label, rc == 0 ? "ok" : "failed", acc);
    }
    fclose(fp);
    return 0;
}
