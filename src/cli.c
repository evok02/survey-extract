#include "cJSON.h"
#include "survey_extract/cli.h"
#include "survey_extract/layout.h"
#include "survey_extract/log.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t cap, const char *src) {
    size_t len = strlen(src);
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static se_status_t parse_format(const char *val, unsigned int *mask, bool *seen) {
    unsigned int bit = 0;
    if (strcmp(val, "csv") == 0)
        bit = SE_FMT_CSV;
    else if (strcmp(val, "json") == 0)
        bit = SE_FMT_JSON;
    else if (strcmp(val, "xlsx") == 0)
        bit = SE_FMT_XLSX;
    else return SE_ERR_INVALID_ARG;

    if (!*seen) { *mask = 0; *seen = true; }
    *mask |= bit;

    return SE_OK;
}

se_status_t se_cli_parse(int argc, char **argv, se_cli_args_t *out) {
    bool seen_fmt = false;
    if (!out || argc < 2) return SE_ERR_INVALID_ARG;

    memset(out, 0, sizeof(*out));
    se_config_init_defaults(&out->cfg);

    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        out->cmd = SE_CMD_HELP;
        return SE_OK;
    } else if (strcmp(argv[1], "run") == 0)
        out->cmd = SE_CMD_RUN;
    else if (strcmp(argv[1], "inspect") == 0)
        out->cmd = SE_CMD_INSPECT;
    else if (strcmp(argv[1], "validate") == 0)
        out->cmd = SE_CMD_VALIDATE;
    else if (strcmp(argv[1], "template") == 0 && argc >= 3 && strcmp(argv[2], "detect") == 0) {
        out->cmd = SE_CMD_TEMPLATE_DETECT;
    } else return SE_ERR_INVALID_ARG;

    for (int i = (out->cmd == SE_CMD_TEMPLATE_DETECT ? 3 : 2); i < argc; ++i) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            copy_str(out->cfg.config_path, sizeof(out->cfg.config_path), argv[++i]);
            if (se_config_load_file(out->cfg.config_path, &out->cfg) != SE_OK) {
                return SE_ERR_INVALID_ARG;
            }
        }
    }

    for (int i = (out->cmd == SE_CMD_TEMPLATE_DETECT ? 3 : 2); i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--template") == 0 && i + 1 < argc)
            copy_str(out->cfg.template_path, sizeof(out->cfg.template_path), argv[++i]);
        else if (strcmp(arg, "--out") == 0 && i + 1 < argc)
            copy_str(out->cfg.out_path, sizeof(out->cfg.out_path), argv[++i]);
        else if (strcmp(arg, "--review-dir") == 0 && i + 1 < argc)
            copy_str(out->cfg.review_dir, sizeof(out->cfg.review_dir), argv[++i]);
        else if (strcmp(arg, "--config") == 0 && i + 1 < argc)
            copy_str(out->cfg.config_path, sizeof(out->cfg.config_path), argv[++i]);
        else if (strcmp(arg, "--lang") == 0 && i + 1 < argc)
            copy_str(out->cfg.lang, sizeof(out->cfg.lang), argv[++i]);
        else if (strcmp(arg, "--format") == 0 && i + 1 < argc) {
            if (parse_format(argv[++i], &out->cfg.formats, &seen_fmt) != SE_OK)
                return SE_ERR_INVALID_ARG;
        } else if (strcmp(arg, "--dpi") == 0 && i + 1 < argc)
            out->cfg.dpi = atoi(argv[++i]);
        else if (strcmp(arg, "--pages") == 0 && i + 1 < argc)
            out->cfg.detect_pages = atoi(argv[++i]);
        else if (strcmp(arg, "--jobs") == 0 && i + 1 < argc)
            out->cfg.jobs = atoi(argv[++i]);
        else if (strcmp(arg, "--review-threshold") == 0 && i + 1 < argc)
            out->cfg.review_threshold = atof(argv[++i]);
        else if (strcmp(arg, "--report") == 0 && i + 1 < argc) {
            const char *val = argv[++i];
            if (strcmp(val, "none") == 0)
                out->cfg.report = SE_REPORT_NONE;
            else if (strcmp(val, "html") == 0)
                out->cfg.report = SE_REPORT_HTML;
            else return SE_ERR_INVALID_ARG;
        } else if (strcmp(arg, "--no-deskew") == 0)
            out->cfg.deskew = false;
        else if (strcmp(arg, "--no-register") == 0)
            out->cfg.use_register = false;
        else if (strcmp(arg, "--log-level") == 0 && i + 1 < argc) {
            const char *val = argv[++i];
            if (strcmp(val, "debug") == 0)
                out->cfg.log_level = SE_LOG_DEBUG;
            else if (strcmp(val, "info") == 0)
                out->cfg.log_level = SE_LOG_INFO;
            else if (strcmp(val, "warn") == 0)
                out->cfg.log_level = SE_LOG_WARN;
            else if (strcmp(val, "error") == 0)
                out->cfg.log_level = SE_LOG_ERROR;
            else return SE_ERR_INVALID_ARG;
        } else if (strcmp(arg, "--overwrite") == 0)
            out->cfg.overwrite = true;
        else if (strcmp(arg, "--json-logs") == 0)
            out->cfg.json_logs = true;
        else if (arg[0] == '-')
            return SE_ERR_INVALID_ARG;
        else if (out->input_count < 128)
            out->inputs[out->input_count++] = arg;
    }
    if (se_config_validate(&out->cfg) != SE_OK)
        return SE_ERR_INVALID_ARG;
    if (out->cmd == SE_CMD_RUN && (!out->cfg.template_path[0] || !out->cfg.out_path[0]))
        return SE_ERR_INVALID_ARG;
    if (out->cmd == SE_CMD_VALIDATE && !out->cfg.template_path[0])
        return SE_ERR_INVALID_ARG;
    if (out->cmd == SE_CMD_TEMPLATE_DETECT && !out->cfg.out_path[0])
        return SE_ERR_INVALID_ARG;
    if (out->input_count == 0) return SE_ERR_INVALID_ARG;
    return SE_OK;
}

static se_exit_code_t run_inspect(const se_cli_args_t *args) {
    se_file_list_t files;
    size_t ok = 0, fail = 0;
    if (se_collect_inputs(args->inputs, args->input_count, &files) != SE_OK) {
        return SE_EXIT_FATAL;
    }
    if (files.count == 0) {
        fprintf(stderr, "error: no input files matched\n");
        se_file_list_free(&files);
        return SE_EXIT_ALL_FAILED;
    }
    for (size_t i = 0; i < files.count; ++i) {
        se_doc_info_t info;
        se_status_t status = se_ingest_probe(files.items[i], &info);
        if (status != SE_OK) {
            fail++;
            fprintf(stderr, "error: %s: %s\n", files.items[i], se_status_str(status));
            continue;
        }
        se_doc_kind_t kind = se_classify_document(files.items[i], &info);
        if (args->cfg.json_logs) {
            printf("{\"file\":\"%s\",\"kind\":\"%s\",\"pages\":%d,"
                   "\"text_layer\":%s,\"acroform\":%s}\n",
                   files.items[i], se_doc_kind_str(kind), info.page_count,
                   info.has_text_layer ? "true" : "false",
                   info.has_acroform ? "true" : "false");
        } else {
            printf("%s\t%s\tpages=%d\ttext=%s\tacroform=%s\n",
                   files.items[i], se_doc_kind_str(kind), info.page_count,
                   info.has_text_layer ? "yes" : "no",
                   info.has_acroform ? "yes" : "no");
        }
        ok++;
    }
    se_file_list_free(&files);
    if (ok == 0) return SE_EXIT_ALL_FAILED;
    return fail > 0 ? SE_EXIT_PARTIAL : SE_EXIT_OK;
}

typedef struct {
    const se_cli_args_t *args;
    const se_template_t *tpl;
    const se_form_job_list_t *jobs;
    se_form_result_t *slots;
} run_job_ctx_t;

static void run_form_worker(size_t idx, void *vctx) {
    run_job_ctx_t *ctx = (run_job_ctx_t *)vctx;
    const se_form_job_t *job = &ctx->jobs->items[idx];
    if (job->kind == SE_DOC_BORN_DIGITAL) {
        se_extract_born_digital(job->path, ctx->tpl, ctx->args->cfg.review_threshold, &ctx->slots[idx]);
    } else if (job->kind == SE_DOC_SCANNED_PDF || job->kind == SE_DOC_PHOTO_IMAGE) {
        se_extract_scanned_form_pages(job->path, job->kind, ctx->tpl, &ctx->args->cfg,
                                      job->page_indices, job->respondent_id, &ctx->slots[idx]);
    }
}

static se_exit_code_t run_pipeline(const se_cli_args_t *args) {
    se_template_t tpl;
    se_file_list_t files;
    if (se_template_load_yaml(args->cfg.template_path, &tpl) != SE_OK) {
        fprintf(stderr, "error: invalid template: %s\n", args->cfg.template_path);
        return SE_EXIT_FATAL;
    }
    if (se_collect_inputs(args->inputs, args->input_count, &files) != SE_OK) {
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    if (files.count == 0) {
        se_file_list_free(&files);
        se_template_free(&tpl);
        return SE_EXIT_ALL_FAILED;
    }
    if (se_mkdir_p(args->cfg.out_path) != SE_OK) {
        se_file_list_free(&files);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    se_form_job_list_t jobs;
    if (se_collect_form_jobs((const char *const *)files.items, files.count, &tpl,
                             &args->cfg, &jobs) != SE_OK) {
        se_file_list_free(&files);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    se_form_result_t *slots = calloc(jobs.count ? jobs.count : 1, sizeof(se_form_result_t));
    se_form_result_t *forms = calloc(jobs.count ? jobs.count : 1, sizeof(se_form_result_t));
    if (!slots || !forms) {
        free(slots); free(forms);
        se_form_job_list_free(&jobs);
        se_file_list_free(&files);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    run_job_ctx_t jctx = {args, &tpl, &jobs, slots};
    se_parallel_for(jobs.count, args->cfg.jobs, run_form_worker, &jctx);
    size_t ok = 0, fail = 0;
    for (size_t i = 0; i < jobs.count; ++i) {
        if (slots[i].ok)
            forms[ok++] = slots[i];
        else {
            bool skipped = slots[i].doc_kind != SE_DOC_UNKNOWN;
            se_form_result_free(&slots[i]);
            if (!skipped) fail++;
        }
    }
    free(slots);
    se_form_job_list_free(&jobs);
    char out_file[512];
    if (ok > 0) {
        if ((args->cfg.formats & SE_FMT_CSV) &&
            se_path_join(out_file, sizeof(out_file), args->cfg.out_path, "results.csv") == SE_OK) {
            se_export_csv(out_file, forms, ok);
        }
        if ((args->cfg.formats & SE_FMT_JSON) &&
            se_path_join(out_file, sizeof(out_file), args->cfg.out_path, "results.json") == SE_OK) {
            se_export_json(out_file, forms, ok);
        }
        if ((args->cfg.formats & SE_FMT_XLSX) &&
            se_path_join(out_file, sizeof(out_file), args->cfg.out_path, "results.xlsx") == SE_OK) {
            se_export_xlsx(out_file, forms, ok);
        }
        if (se_path_join(out_file, sizeof(out_file), args->cfg.out_path, "review.json") == SE_OK) {
            se_review_write_sidecar(out_file, forms, ok);
        }
        if (args->cfg.report == SE_REPORT_HTML) {
            const char *rdir = args->cfg.review_dir[0] ? args->cfg.review_dir : args->cfg.out_path;
            se_mkdir_p(rdir);
            if (se_path_join(out_file, sizeof(out_file), rdir, "review.html") == SE_OK) {
                se_review_write_html(out_file, forms, ok);
            }
            if (se_path_join(out_file, sizeof(out_file), rdir, "review.md") == SE_OK) {
                se_review_write_md(out_file, forms, ok);
            }
        }
    }
    for (size_t i = 0; i < ok; ++i) se_form_result_free(&forms[i]);
    free(forms);
    se_file_list_free(&files);
    se_template_free(&tpl);
    if (ok == 0) return SE_EXIT_ALL_FAILED;
    return fail > 0 ? SE_EXIT_PARTIAL : SE_EXIT_OK;
}

static bool template_has_qid(const se_template_t *tpl, const char *qid) {
    for (size_t page_idx = 0; page_idx < tpl->page_count; ++page_idx) {
        for (size_t q_idx = 0; q_idx < tpl->pages[page_idx].question_count; ++q_idx) {
            if (strcmp(tpl->pages[page_idx].questions[q_idx].id, qid) == 0)
                return true;
        }
    }
    return false;
}

static se_exit_code_t run_validate(const se_cli_args_t *args) {
    se_template_t tpl;
    if (se_template_load_yaml(args->cfg.template_path, &tpl) != SE_OK)
        return SE_EXIT_FATAL;
    FILE *file = se_fopen_utf8(args->inputs[0], "rb");
    if (!file) {
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *buf = file_size > 0 ? malloc((size_t)file_size + 1) : NULL;
    if (!buf || fread(buf, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(buf);
        fclose(file);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    buf[file_size] = '\0';
    fclose(file);

    cJSON *root = cJSON_Parse(buf);
    free(buf);
    if (!root || !cJSON_IsArray(root)) {
        cJSON_Delete(root);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    bool valid = true;
    const cJSON *form = NULL;
    cJSON_ArrayForEach(form, root) {
        const cJSON *answers = cJSON_GetObjectItemCaseSensitive(form, "answers");
        if (!cJSON_IsArray(answers)) {
            valid = false;
            break; 
        }
        const cJSON *answer = NULL;
        cJSON_ArrayForEach(answer, answers) {
            const cJSON *qid = cJSON_GetObjectItemCaseSensitive(answer, "question_id");
            const cJSON *raw = cJSON_GetObjectItemCaseSensitive(answer, "raw");
            const cJSON *conf = cJSON_GetObjectItemCaseSensitive(answer, "confidence");
            const cJSON *prov = cJSON_GetObjectItemCaseSensitive(answer, "provenance");
            const cJSON *meth = prov ? cJSON_GetObjectItemCaseSensitive(prov, "method") : NULL;
            if (!cJSON_IsString(qid) || !template_has_qid(&tpl, qid->valuestring) ||
                !cJSON_IsString(raw) || !raw->valuestring[0] || !cJSON_IsNumber(conf) ||
                conf->valuedouble < 0.0 || conf->valuedouble > 1.0 ||
                !cJSON_IsString(meth) || !meth->valuestring[0]) {
                valid = false;
                break;
            }
        }
        if (!valid) break;
    }
    cJSON_Delete(root);
    se_template_free(&tpl);
    return valid ? SE_EXIT_OK : SE_EXIT_FATAL;
}

se_exit_code_t se_cli_execute(const se_cli_args_t *args) {
    if (!args) return SE_EXIT_FATAL;
    se_log_configure(args->cfg.log_level, args->cfg.json_logs);
    if (args->cmd == SE_CMD_HELP) {
        puts("Usage: survey-extract <run|inspect|validate> [options] <inputs...>");
        return SE_EXIT_OK;
    }
    if ((args->cmd == SE_CMD_RUN || args->cmd == SE_CMD_VALIDATE) &&
        !se_path_exists(args->cfg.template_path)) {
        fprintf(stderr, "error: template not found: %s\n", args->cfg.template_path);
        return SE_EXIT_FATAL;
    }
    if (args->cmd == SE_CMD_INSPECT) {
        return run_inspect(args);
    }
    if (args->cmd == SE_CMD_RUN) 
        return run_pipeline(args);
    if (args->cmd == SE_CMD_VALIDATE)
        return run_validate(args);
    if (args->cmd == SE_CMD_TEMPLATE_DETECT) {
        se_doc_info_t info;
        if (se_ingest_probe(args->inputs[0], &info) != SE_OK || info.page_count <= 0)
            return SE_EXIT_ALL_FAILED;
        int num_pages = args->cfg.detect_pages;
        if (num_pages <= 0) num_pages = (info.page_count <= 4) ? info.page_count : 1;
        if (num_pages > info.page_count)
            num_pages = info.page_count;
        if (args->cfg.detect_pages <= 0 && info.page_count > 4) {
            fprintf(stderr, "note: %s has %d pages; scanning page 1 (pass --pages N for multi-page templates)\n",
                    args->inputs[0], info.page_count);
        }
        se_box_list_t *pages = calloc((size_t)num_pages, sizeof(se_box_list_t));
        int *widths = calloc((size_t)num_pages, sizeof(int));
        int *heights = calloc((size_t)num_pages, sizeof(int));
        if (!pages || !widths || !heights) {
            free(pages);
            free(widths);
            free(heights);
            return SE_EXIT_FATAL;
        }
        se_status_t status = SE_OK;
        for (int page_idx = 0; page_idx < num_pages; ++page_idx) {
            se_image_t img = {0};
            status = se_ingest_render_page(args->inputs[0], page_idx, args->cfg.dpi, &img);
            if (status == SE_OK) {
                widths[page_idx] = img.width;
                heights[page_idx] = img.height;
                status = se_layout_detect_checkboxes(&img, &pages[page_idx]);
            }
            se_image_free(&img);
            if (status != SE_OK) break;
        }
        if (status == SE_OK) {
            status = se_layout_write_generic_yaml_pages(args->cfg.out_path, pages, widths, heights, (size_t)num_pages);
        }
        for (int page_idx = 0; page_idx < num_pages; ++page_idx)
            se_box_list_free(&pages[page_idx]);
        free(pages);
        free(widths);
        free(heights);
        return status == SE_OK ? SE_EXIT_OK : SE_EXIT_ALL_FAILED;
    }
    return SE_EXIT_FATAL;
}
