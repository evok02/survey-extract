#ifndef SURVEY_EXTRACT_PIPELINE_H
#define SURVEY_EXTRACT_PIPELINE_H

#include "survey_extract/config.h"
#include "survey_extract/status.h"
#include "survey_extract/types.h"

typedef struct {
    int page_count;
    int dpi;
    bool has_text_layer;
    bool has_acroform;
} se_doc_info_t;

typedef struct {
    double dx, dy;
    double angle_deg;
    double residual;
} se_reg_result_t;

typedef struct {
    double fill_ratio;
    double confidence;
    bool marked;
    bool struck_through;
} se_omr_score_t;

/* Image lifecycle */
se_status_t se_image_alloc(se_image_t *img, int width, int height, int channels);
void se_image_free(se_image_t *img);
se_status_t se_image_load_file(const char *path, se_image_t *out);
se_status_t se_image_save_png(const char *path, const se_image_t *img);
se_status_t se_image_to_gray(const se_image_t *src, se_image_t *dst);
se_status_t se_image_crop(const se_image_t *src, se_rect_t roi, se_image_t *dst);

/* Schema & template */
se_status_t se_template_load_yaml(const char *path, se_template_t *out);
se_status_t se_template_validate(const se_template_t *tpl);
void se_template_free(se_template_t *tpl);
se_status_t se_answer_validate(const se_answer_record_t *rec);

/* Ingest & classify */
se_status_t se_ingest_probe(const char *path, se_doc_info_t *out);
se_status_t se_ingest_render_page(const char *path, int page_idx, int dpi, se_image_t *out);
se_doc_kind_t se_classify_document(const char *path, const se_doc_info_t *info);
const char *se_doc_kind_str(se_doc_kind_t kind);
se_status_t se_extract_born_digital(const char *path, const se_template_t *tpl,
                                    double review_threshold, se_form_result_t *out);
se_status_t se_extract_scanned_form(const char *path, se_doc_kind_t kind,
                                    const se_template_t *tpl, const se_config_t *cfg,
                                    se_form_result_t *out);
se_status_t se_extract_scanned_form_pages(const char *path, se_doc_kind_t kind,
                                          const se_template_t *tpl, const se_config_t *cfg,
                                          const int *page_indices, const char *respondent_id,
                                          se_form_result_t *out);
void se_form_result_free(se_form_result_t *form);

typedef struct {
    char path[260];
    char respondent_id[64];
    se_doc_kind_t kind;
    int *page_indices;
    size_t page_count;
} se_form_job_t;

typedef struct {
    se_form_job_t *items;
    size_t count;
} se_form_job_list_t;

se_status_t se_collect_form_jobs(const char *const *files, size_t file_count,
                                 const se_template_t *tpl, const se_config_t *cfg,
                                 se_form_job_list_t *out);
void se_form_job_list_free(se_form_job_list_t *list);

/* Preprocess & register */
se_status_t se_preprocess_deskew(const se_image_t *src, se_image_t *dst, double *angle_deg);
se_status_t se_preprocess_binarize(const se_image_t *src, se_image_t *dst);
se_status_t se_preprocess_rotate_90(const se_image_t *src, int deg, se_image_t *dst);

typedef struct {
    double x[4], y[4]; /* TL, TR, BR, BL */
} se_quad_t;

typedef struct {
    double blur_score;
    double contrast;
    bool acceptable;
} se_quality_t;

se_status_t se_preprocess_find_page_quad(const se_image_t *src, se_quad_t *out);
se_status_t se_preprocess_unwarp_quad(const se_image_t *src, const se_quad_t *quad,
                                      int out_w, int out_h, se_image_t *dst);
se_status_t se_preprocess_normalize_lighting(const se_image_t *src, se_image_t *dst);
se_status_t se_ingest_quality_check(const se_image_t *img, se_quality_t *out);
se_status_t se_register_page(const se_image_t *ref, const se_image_t *scan,
                             se_image_t *aligned, se_reg_result_t *res);
double se_register_confidence_factor(double residual);

/* OMR, OCR & interpret */
se_status_t se_omr_score_box(const se_image_t *img, se_rect_t box, se_omr_score_t *out);
uint8_t se_omr_estimate_page_bg(const se_image_t *img);
se_status_t se_omr_score_box_adaptive(const se_image_t *img, se_rect_t box,
                                      uint8_t bg_luma, se_omr_score_t *out);
se_status_t se_interpret_single_choice(const se_image_t *img, const se_question_def_t *question,
                                       double threshold, se_answer_record_t *out);
se_status_t se_interpret_multi_choice(const se_image_t *img, const se_question_def_t *question,
                                      double threshold, se_answer_record_t *out);
se_status_t se_interpret_open_text(const se_image_t *img, const se_question_def_t *question,
                                   const char *review_dir, const char *respondent_id,
                                   se_answer_record_t *out);
se_status_t se_ocr_region(const se_image_t *img, se_rect_t roi, const char *lang,
                          char *text_out, size_t text_cap, double *conf_out);
bool se_ocr_resolve_tessdata(const char *override_dir, char *out, size_t cap);

/* Review & export */
se_status_t se_export_csv(const char *path, const se_form_result_t *forms, size_t form_count);
se_status_t se_export_json(const char *path, const se_form_result_t *forms, size_t form_count);
se_status_t se_export_xlsx(const char *path, const se_form_result_t *forms, size_t form_count);
se_status_t se_review_save_crop(const se_image_t *img, se_rect_t roi, const char *review_dir,
                                const char *respondent_id, const char *qid,
                                char *rel_path_out, size_t cap);
se_status_t se_review_write_sidecar(const char *path, const se_form_result_t *forms, size_t form_count);
se_status_t se_review_write_html(const char *path, const se_form_result_t *forms, size_t form_count);
se_status_t se_review_write_md(const char *path, const se_form_result_t *forms, size_t form_count);

#endif
