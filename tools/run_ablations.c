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
    const char *tpl = NULL, *answers = NULL, *input_glob = NULL, *out_md = "ABLATIONS.md";
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--bin-dir") == 0 && i + 1 < argc) bin_dir = argv[++i];
        else if (strcmp(argv[i], "--template") == 0 && i + 1 < argc) tpl = argv[++i];
        else if (strcmp(argv[i], "--answers") == 0 && i + 1 < argc) answers = argv[++i];
        else if (strcmp(argv[i], "--inputs") == 0 && i + 1 < argc) input_glob = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
    }
    if (!tpl || !answers || !input_glob) {
        fprintf(stderr, "Usage: se-ablations --template <YAML> --answers <GT.csv> "
                        "--inputs <GLOB> [--out <MD>]\n");
        return 2;
    }
    static const ablation_cfg_t cfgs[3] = {
        {"Baseline (no deskew, no box snapping)", "--no-deskew --no-register"},
        {"Box snapping only (no deskew)", "--no-deskew"},
        {"Full general pipeline (deskew + box snapping)", ""}
    };
    FILE *file = se_fopen_utf8(out_md, "wb");
    if (!file) return 2;
    fprintf(file, "# SurveyExtract Ablation Results\n\n"
                  "| Configuration | Status | Accuracy Report |\n|---|---|---|\n");
    for (int i = 0; i < 3; ++i) {
        char cmd[1024], pred[128], acc[128];
        snprintf(pred, sizeof(pred), "ablation_%d_pred.csv", i);
        snprintf(acc, sizeof(acc), "ablation_%d_acc.md", i);
        snprintf(cmd, sizeof(cmd),
                 "\"%s/se-benchmark\" --template \"%s\" --out \"ablation_%d_rep.md\" "
                 "--pred-csv \"%s\" %s %s && \"%s/se-eval-answers\" "
                 "--answers \"%s\" --predictions \"%s\" --out \"%s\" --min-accuracy 0.50",
                 bin_dir, tpl, i, pred, cfgs[i].flags, input_glob,
                 bin_dir, answers, pred, acc);
        int exit_code = system(cmd);
        fprintf(file, "| %s | %s | `%s` |\n", cfgs[i].label, exit_code == 0 ? "ok" : "failed", acc);
    }
    fclose(file);
    return 0;
}
