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
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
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
        const char *a = argv[i];
        if (strcmp(a, "--template") == 0 && i + 1 < argc)
            copy_str(out->cfg.template_path, sizeof(out->cfg.template_path), argv[++i]);
        else if (strcmp(a, "--out") == 0 && i + 1 < argc)
            copy_str(out->cfg.out_path, sizeof(out->cfg.out_path), argv[++i]);
        else if (strcmp(a, "--review-dir") == 0 && i + 1 < argc)
            copy_str(out->cfg.review_dir, sizeof(out->cfg.review_dir), argv[++i]);
        else if (strcmp(a, "--config") == 0 && i + 1 < argc)
            copy_str(out->cfg.config_path, sizeof(out->cfg.config_path), argv[++i]);
        else if (strcmp(a, "--lang") == 0 && i + 1 < argc)
            copy_str(out->cfg.lang, sizeof(out->cfg.lang), argv[++i]);
        else if (strcmp(a, "--format") == 0 && i + 1 < argc) {
            if (parse_format(argv[++i], &out->cfg.formats, &seen_fmt) != SE_OK)
                return SE_ERR_INVALID_ARG;
        } else if (strcmp(a, "--dpi") == 0 && i + 1 < argc)
            out->cfg.dpi = atoi(argv[++i]);
        else if (strcmp(a, "--pages") == 0 && i + 1 < argc)
            out->cfg.detect_pages = atoi(argv[++i]);
        else if (strcmp(a, "--jobs") == 0 && i + 1 < argc)
            out->cfg.jobs = atoi(argv[++i]);
        else if (strcmp(a, "--review-threshold") == 0 && i + 1 < argc)
            out->cfg.review_threshold = atof(argv[++i]);
        else if (strcmp(a, "--report") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "none") == 0)
                out->cfg.report = SE_REPORT_NONE;
            else if (strcmp(v, "html") == 0)
                out->cfg.report = SE_REPORT_HTML;
            else return SE_ERR_INVALID_ARG;
        } else if (strcmp(a, "--no-deskew") == 0)
            out->cfg.deskew = false;
        else if (strcmp(a, "--no-register") == 0)
            out->cfg.use_register = false;
        else if (strcmp(a, "--log-level") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "debug") == 0)
                out->cfg.log_level = SE_LOG_DEBUG;
            else if (strcmp(v, "info") == 0)
                out->cfg.log_level = SE_LOG_INFO;
            else if (strcmp(v, "warn") == 0)
                out->cfg.log_level = SE_LOG_WARN;
            else if (strcmp(v, "error") == 0)
                out->cfg.log_level = SE_LOG_ERROR;
            else return SE_ERR_INVALID_ARG;
        } else if (strcmp(a, "--overwrite") == 0)
            out->cfg.overwrite = true;
        else if (strcmp(a, "--json-logs") == 0)
            out->cfg.json_logs = true;
        else if (a[0] == '-')
            return SE_ERR_INVALID_ARG;
        else if (out->input_count < 128)
            out->inputs[out->input_count++] = a;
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
        se_status_t st = se_ingest_probe(files.items[i], &info);
        if (st != SE_OK) {
            fail++;
            fprintf(stderr, "error: %s: %s\n", files.items[i], se_status_str(st));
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

static void run_form_worker(size_t i, void *vctx) {
    run_job_ctx_t *c = (run_job_ctx_t *)vctx;
    const se_form_job_t *job = &c->jobs->items[i];
    if (job->kind == SE_DOC_BORN_DIGITAL) {
        se_extract_born_digital(job->path, c->tpl, c->args->cfg.review_threshold, &c->slots[i]);
    } else if (job->kind == SE_DOC_SCANNED_PDF || job->kind == SE_DOC_PHOTO_IMAGE) {
        se_extract_scanned_form_pages(job->path, job->kind, c->tpl, &c->args->cfg,
                                      job->page_indices, job->respondent_id, &c->slots[i]);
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
    for (size_t p = 0; p < tpl->page_count; ++p) {
        for (size_t q = 0; q < tpl->pages[p].question_count; ++q) {
            if (strcmp(tpl->pages[p].questions[q].id, qid) == 0)
                return true;
        }
    }
    return false;
}

static se_exit_code_t run_validate(const se_cli_args_t *args) {
    se_template_t tpl;
    if (se_template_load_yaml(args->cfg.template_path, &tpl) != SE_OK)
        return SE_EXIT_FATAL;
    FILE *fp = se_fopen_utf8(args->inputs[0], "rb");
    if (!fp) {
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *buf = sz > 0 ? malloc((size_t)sz + 1) : NULL;
    if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    buf[sz] = '\0';
    fclose(fp);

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
        const cJSON *a = NULL;
        cJSON_ArrayForEach(a, answers) {
            const cJSON *qid = cJSON_GetObjectItemCaseSensitive(a, "question_id");
            const cJSON *raw = cJSON_GetObjectItemCaseSensitive(a, "raw");
            const cJSON *conf = cJSON_GetObjectItemCaseSensitive(a, "confidence");
            const cJSON *prov = cJSON_GetObjectItemCaseSensitive(a, "provenance");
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
        int np = args->cfg.detect_pages;
        if (np <= 0) np = (info.page_count <= 4) ? info.page_count : 1;
        if (np > info.page_count)
            np = info.page_count;
        if (args->cfg.detect_pages <= 0 && info.page_count > 4) {
            fprintf(stderr, "note: %s has %d pages; scanning page 1 (pass --pages N for multi-page templates)\n",
                    args->inputs[0], info.page_count);
        }
        se_box_list_t *pages = calloc((size_t)np, sizeof(se_box_list_t));
        int *ws = calloc((size_t)np, sizeof(int));
        int *hs = calloc((size_t)np, sizeof(int));
        if (!pages || !ws || !hs) {
            free(pages);
            free(ws);
            free(hs);
            return SE_EXIT_FATAL;
        }
        se_status_t st = SE_OK;
        for (int p = 0; p < np; ++p) {
            se_image_t img = {0};
            st = se_ingest_render_page(args->inputs[0], p, args->cfg.dpi, &img);
            if (st == SE_OK) {
                ws[p] = img.width;
                hs[p] = img.height;
                st = se_layout_detect_checkboxes(&img, &pages[p]);
            }
            se_image_free(&img);
            if (st != SE_OK) break;
        }
        if (st == SE_OK) {
            st = se_layout_write_generic_yaml_pages(args->cfg.out_path, pages, ws, hs, (size_t)np);
        }
        for (int p = 0; p < np; ++p)
            se_box_list_free(&pages[p]);
        free(pages);
        free(ws);
        free(hs);
        return st == SE_OK ? SE_EXIT_OK : SE_EXIT_ALL_FAILED;
    }
    return SE_EXIT_FATAL;
}
