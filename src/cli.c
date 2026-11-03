#include "survey_extract/cli.h"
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
    if (strcmp(val, "csv") == 0) bit = SE_FMT_CSV;
    else if (strcmp(val, "json") == 0) bit = SE_FMT_JSON;
    else if (strcmp(val, "xlsx") == 0) bit = SE_FMT_XLSX;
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
    } else if (strcmp(argv[1], "run") == 0) out->cmd = SE_CMD_RUN;
    else if (strcmp(argv[1], "inspect") == 0) out->cmd = SE_CMD_INSPECT;
    else if (strcmp(argv[1], "validate") == 0) out->cmd = SE_CMD_VALIDATE;
    else return SE_ERR_INVALID_ARG;

    for (int i = 2; i < argc; ++i) {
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
        } else if (strcmp(a, "--dpi") == 0 && i + 1 < argc) out->cfg.dpi = atoi(argv[++i]);
        else if (strcmp(a, "--jobs") == 0 && i + 1 < argc) out->cfg.jobs = atoi(argv[++i]);
        else if (strcmp(a, "--review-threshold") == 0 && i + 1 < argc)
            out->cfg.review_threshold = atof(argv[++i]);
        else if (strcmp(a, "--report") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "none") == 0) out->cfg.report = SE_REPORT_NONE;
            else if (strcmp(v, "html") == 0) out->cfg.report = SE_REPORT_HTML;
            else return SE_ERR_INVALID_ARG;
        } else if (strcmp(a, "--deskew") == 0) out->cfg.deskew = true;
        else if (strcmp(a, "--no-deskew") == 0) out->cfg.deskew = false;
        else if (strcmp(a, "--overwrite") == 0) out->cfg.overwrite = true;
        else if (strcmp(a, "--json-logs") == 0) out->cfg.json_logs = true;
        else if (strcmp(a, "--dry-run") == 0) out->cfg.dry_run = true;
        else if (a[0] == '-') return SE_ERR_INVALID_ARG;
        else if (out->input_count < 128) out->inputs[out->input_count++] = a;
    }
    if (se_config_validate(&out->cfg) != SE_OK) return SE_ERR_INVALID_ARG;
    if (out->cmd == SE_CMD_RUN && (!out->cfg.template_path[0] || !out->cfg.out_path[0]))
        return SE_ERR_INVALID_ARG;
    if (out->cmd == SE_CMD_VALIDATE && !out->cfg.template_path[0]) return SE_ERR_INVALID_ARG;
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
    se_form_result_t *forms = calloc(files.count, sizeof(se_form_result_t));
    if (!forms) {
        se_file_list_free(&files);
        se_template_free(&tpl);
        return SE_EXIT_FATAL;
    }
    size_t ok = 0, fail = 0;
    for (size_t i = 0; i < files.count; ++i) {
        se_doc_info_t info;
        if (se_ingest_probe(files.items[i], &info) != SE_OK) { fail++; continue; }
        se_doc_kind_t kind = se_classify_document(files.items[i], &info);
        if (kind == SE_DOC_BORN_DIGITAL &&
            se_extract_born_digital(files.items[i], &tpl, args->cfg.review_threshold,
                                    &forms[ok]) == SE_OK) {
            ok++;
        } else {
            fprintf(stderr, "warn: unsupported/unimplemented route for %s (%s)\n",
                    files.items[i], se_doc_kind_str(kind));
            fail++;
        }
    }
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
        if (se_path_join(out_file, sizeof(out_file), args->cfg.out_path, "review.json") == SE_OK) {
            se_review_write_sidecar(out_file, forms, ok);
        }
        if (args->cfg.report == SE_REPORT_HTML) {
            const char *rdir = args->cfg.review_dir[0] ? args->cfg.review_dir : args->cfg.out_path;
            se_mkdir_p(rdir);
            if (se_path_join(out_file, sizeof(out_file), rdir, "review.html") == SE_OK) {
                se_review_write_html(out_file, forms, ok);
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

se_exit_code_t se_cli_execute(const se_cli_args_t *args) {
    if (!args) return SE_EXIT_FATAL;
    if (args->cmd == SE_CMD_HELP) {
        puts("Usage: survey-extract <run|inspect|validate> [options] <inputs...>");
        return SE_EXIT_OK;
    }
    if ((args->cmd == SE_CMD_RUN || args->cmd == SE_CMD_VALIDATE) &&
        !se_path_exists(args->cfg.template_path)) {
        fprintf(stderr, "error: template not found: %s\n", args->cfg.template_path);
        return SE_EXIT_FATAL;
    }
    if (args->cmd == SE_CMD_INSPECT || (args->cmd == SE_CMD_RUN && args->cfg.dry_run)) {
        return run_inspect(args);
    }
    if (args->cmd == SE_CMD_RUN) return run_pipeline(args);
    fprintf(stderr, "survey-extract: command not yet implemented\n");
    return SE_EXIT_ALL_FAILED;
}
