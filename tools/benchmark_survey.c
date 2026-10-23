#include "cJSON.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *name;
    const char *filename;
} batch_spec_t;

static const batch_spec_t k_batches[] = {
    {"Coh1Sem1", "Coh1Sem1.pdf"},
    {"Coh1Sem2", "Coh1Sem2.pdf"},
    {"Coh2Sem1", "Coh2Sem1.pdf"}
};

static void write_report_md(const char *path, const se_doc_info_t *infos,
                            const double *ms_vals, size_t n) {
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return;
    fprintf(fp, "# SurveyExtract Internal Consistency Benchmark\n\n");
    fprintf(fp, "| Batch | Pages | Text Layer | Probe Latency (ms) |\n");
    fprintf(fp, "|---|---|---|---|\n");
    for (size_t i = 0; i < n; ++i) {
        fprintf(fp, "| %s | %d | %s | %.2f |\n",
                k_batches[i].name, infos[i].page_count,
                infos[i].has_text_layer ? "yes" : "no", ms_vals[i]);
    }
    fclose(fp);
}

int main(int argc, char **argv) {
    const char *examples_dir = "examples";
    const char *out_md = "benchmark/REPORT.md";
    const char *out_json = NULL;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--examples-dir") == 0 && i + 1 < argc) examples_dir = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
        else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) out_json = argv[++i];
    }

    se_doc_info_t infos[3];
    double elapsed[3] = {0.0, 0.0, 0.0};
    memset(infos, 0, sizeof(infos));

    for (size_t i = 0; i < 3; ++i) {
        char pdf_path[512];
        if (se_path_join(pdf_path, sizeof(pdf_path), examples_dir, k_batches[i].filename) != SE_OK)
            return 2;
        if (!se_path_exists(pdf_path)) {
            fprintf(stderr, "skip: dataset file missing: %s\n", pdf_path);
            return 77;
        }
        double t0 = se_monotonic_ms();
        se_status_t st = se_ingest_probe(pdf_path, &infos[i]);
        elapsed[i] = se_monotonic_ms() - t0;
        if (st == SE_ERR_NOT_IMPLEMENTED) {
            fprintf(stderr, "skip: ingest pipeline not yet implemented\n");
            return 77;
        }
        if (st != SE_OK) {
            fprintf(stderr, "error: probe failed for %s: %s\n", pdf_path, se_status_str(st));
            return 1;
        }
    }

    write_report_md(out_md, infos, elapsed, 3);
    if (out_json) {
        cJSON *root = cJSON_CreateObject();
        cJSON *arr = cJSON_AddArrayToObject(root, "batches");
        for (size_t i = 0; i < 3; ++i) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "batch", k_batches[i].name);
            cJSON_AddNumberToObject(item, "pages", infos[i].page_count);
            cJSON_AddNumberToObject(item, "probe_ms", elapsed[i]);
            cJSON_AddItemToArray(arr, item);
        }
        char *txt = cJSON_Print(root);
        FILE *fp = se_fopen_utf8(out_json, "wb");
        if (fp && txt) { fputs(txt, fp); fclose(fp); }
        cJSON_free(txt);
        cJSON_Delete(root);
    }
    return 0;
}
