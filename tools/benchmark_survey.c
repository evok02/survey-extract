#include "survey_extract/config.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const se_template_t *tpl;
    const se_config_t *cfg;
    const se_form_job_list_t *jobs;
    se_form_result_t *slots;
    double *ms_per_form;
} bench_ctx_t;

static void bench_worker(size_t idx, void *vctx) {
    bench_ctx_t *ctx = (bench_ctx_t *)vctx;
    const se_form_job_t *job = &ctx->jobs->items[idx];
    double start_ms = se_monotonic_ms();
    if (job->kind == SE_DOC_BORN_DIGITAL) {
        se_extract_born_digital(job->path, ctx->tpl, ctx->cfg->review_threshold, &ctx->slots[idx]);
    } else if (job->kind == SE_DOC_SCANNED_PDF || job->kind == SE_DOC_PHOTO_IMAGE) {
        se_extract_scanned_form_pages(job->path, job->kind, ctx->tpl, ctx->cfg,
                                      job->page_indices, job->respondent_id, &ctx->slots[idx]);
    }
    ctx->ms_per_form[idx] = se_monotonic_ms() - start_ms;
}

int main(int argc, char **argv) {
    se_config_t cfg;
    se_config_init_defaults(&cfg);
    const char *out_md = "REPORT.md", *pred_csv = NULL, *out_json = NULL, *out_xlsx = NULL;
    const char *inputs[256];
    size_t n_in = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--template") == 0 && i + 1 < argc)
            snprintf(cfg.template_path, sizeof(cfg.template_path), "%s", argv[++i]);
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_md = argv[++i];
        else if (strcmp(argv[i], "--pred-csv") == 0 && i + 1 < argc) pred_csv = argv[++i];
        else if (strcmp(argv[i], "--out-json") == 0 && i + 1 < argc) out_json = argv[++i];
        else if (strcmp(argv[i], "--out-xlsx") == 0 && i + 1 < argc) out_xlsx = argv[++i];
        else if (strcmp(argv[i], "--review-dir") == 0 && i + 1 < argc)
            snprintf(cfg.review_dir, sizeof(cfg.review_dir), "%s", argv[++i]);
        else if (strcmp(argv[i], "--dpi") == 0 && i + 1 < argc) cfg.dpi = atoi(argv[++i]);
        else if (strcmp(argv[i], "--jobs") == 0 && i + 1 < argc) cfg.jobs = atoi(argv[++i]);
        else if (strcmp(argv[i], "--review-threshold") == 0 && i + 1 < argc)
            cfg.review_threshold = atof(argv[++i]);
        else if (strcmp(argv[i], "--no-deskew") == 0) cfg.deskew = false;
        else if (strcmp(argv[i], "--no-register") == 0) cfg.use_register = false;
        else if (argv[i][0] != '-' && n_in < 256) inputs[n_in++] = argv[i];
    }
    if (!cfg.template_path[0] || n_in == 0) {
        fprintf(stderr, "Usage: se-benchmark --template <YAML> [options] <inputs...>\n");
        return 2;
    }

    se_template_t tpl;
    if (se_template_load_yaml(cfg.template_path, &tpl) != SE_OK) {
        fprintf(stderr, "error: invalid template: %s\n", cfg.template_path);
        return 2;
    }
    se_file_list_t files;
    if (se_collect_inputs(inputs, n_in, &files) != SE_OK || files.count == 0) {
        se_template_free(&tpl);
        se_file_list_free(&files);
        return 77;
    }

    se_form_job_list_t jobs;
    if (se_collect_form_jobs((const char *const *)files.items, files.count, &tpl,
                             &cfg, &jobs) != SE_OK) {
        se_file_list_free(&files); se_template_free(&tpl);
        return 2;
    }

    se_form_result_t *slots = calloc(jobs.count ? jobs.count : 1, sizeof(se_form_result_t));
    se_form_result_t *forms = calloc(jobs.count ? jobs.count : 1, sizeof(se_form_result_t));
    double *ms = calloc(jobs.count ? jobs.count : 1, sizeof(double));
    if (!slots || !forms || !ms) {
        free(slots); free(forms); free(ms);
        se_form_job_list_free(&jobs);
        se_file_list_free(&files); se_template_free(&tpl);
        return 2;
    }

    double start_ms = se_monotonic_ms();
    bench_ctx_t ctx = {&tpl, &cfg, &jobs, slots, ms};
    se_parallel_for(jobs.count, cfg.jobs, bench_worker, &ctx);
    double wall_ms = se_monotonic_ms() - start_ms;

    size_t ok = 0, tot_fields = 0, flagged = 0, blanks = 0;
    double sum_ms = 0.0;
    for (size_t i = 0; i < jobs.count; ++i) {
        sum_ms += ms[i];
        if (!slots[i].ok) { se_form_result_free(&slots[i]); continue; }
        forms[ok++] = slots[i];
        for (size_t j = 0; j < slots[i].answer_count; ++j) {
            const se_answer_record_t *answer = &slots[i].answers[j];
            tot_fields++;
            if (answer->needs_review) flagged++;
            if (!answer->value[0] && answer->type != SE_QTYPE_OPEN_TEXT) blanks++;
        }
    }
    free(slots);
    size_t job_count = jobs.count;
    se_form_job_list_free(&jobs);

    if (ok > 0) {
        if (pred_csv) se_export_csv(pred_csv, forms, ok);
        if (out_json) se_export_json(out_json, forms, ok);
        if (out_xlsx) se_export_xlsx(out_xlsx, forms, ok);
        if (cfg.review_dir[0]) {
            char review_path[512];
            se_mkdir_p(cfg.review_dir);
            if (se_path_join(review_path, sizeof(review_path), cfg.review_dir, "review.json") == SE_OK)
                se_review_write_sidecar(review_path, forms, ok);
            if (se_path_join(review_path, sizeof(review_path), cfg.review_dir, "review.html") == SE_OK)
                se_review_write_html(review_path, forms, ok);
            if (se_path_join(review_path, sizeof(review_path), cfg.review_dir, "review.md") == SE_OK)
                se_review_write_md(review_path, forms, ok);
        }
    }

    FILE *file = se_fopen_utf8(out_md, "wb");
    if (file) {
        double denom_fields = tot_fields > 0 ? (double)tot_fields : 1.0;
        fprintf(file, "# SurveyExtract Benchmark Report\n\n"
                      "| Template | Forms OK | Total Fields | Flagged | Blank | Avg ms/form | Wall ms |\n"
                      "|---|---|---|---|---|---|---|\n"
                      "| `%s` | %zu/%zu | %zu | %.1f%% (%zu) | %.1f%% (%zu) | %.1f | %.1f |\n",
                tpl.survey_id, ok, job_count, tot_fields,
                100.0 * (double)flagged / denom_fields, flagged,
                100.0 * (double)blanks / denom_fields, blanks,
                job_count > 0 ? sum_ms / (double)job_count : 0.0, wall_ms);
        fclose(file);
    }

    for (size_t i = 0; i < ok; ++i) se_form_result_free(&forms[i]);
    free(forms); free(ms);
    se_file_list_free(&files);
    se_template_free(&tpl);
    return ok > 0 ? 0 : 1;
}
