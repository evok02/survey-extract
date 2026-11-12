#ifndef SURVEY_EXTRACT_TYPES_H
#define SURVEY_EXTRACT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { int x, y, w, h; } se_rect_t;

typedef struct {
    int width, height, channels, stride;
    uint8_t *data;
} se_image_t;

typedef enum {
    SE_DOC_UNKNOWN = 0, SE_DOC_BORN_DIGITAL = 1,
    SE_DOC_SCANNED_PDF = 2, SE_DOC_PHOTO_IMAGE = 3
} se_doc_kind_t;

typedef enum {
    SE_QTYPE_SINGLE_CHOICE = 0, SE_QTYPE_MULTI_CHOICE = 1, SE_QTYPE_OPEN_TEXT = 2
} se_question_type_t;

typedef struct {
    char id[32], type[32];
    se_rect_t bbox;
} se_anchor_def_t;

typedef struct {
    char value[64], kind[24];
    se_rect_t region;
} se_option_def_t;

typedef struct {
    char id[48], text[256];
    se_question_type_t type;
    se_rect_t text_region, open_region;
    se_option_def_t *options;
    size_t option_count;
} se_question_def_t;

typedef struct {
    int index, width, height;
    se_anchor_def_t *anchors;
    size_t anchor_count;
    se_question_def_t *questions;
    size_t question_count;
} se_page_template_t;

typedef struct {
    char survey_id[64], languages[32];
    se_page_template_t *pages;
    size_t page_count;
} se_template_t;

typedef struct {
    se_rect_t bbox;
    char method[32];
    char crop_path[260];
} se_provenance_t;

typedef struct {
    char respondent_id[64], source_file[260], question_id[48];
    int page;
    se_question_type_t type;
    char value[256], raw[128];
    double confidence;
    bool needs_review;
    se_provenance_t provenance;
} se_answer_record_t;

typedef struct {
    char respondent_id[64], source_file[260];
    se_doc_kind_t doc_kind;
    se_answer_record_t *answers;
    size_t answer_count;
    bool ok;
} se_form_result_t;

#endif
