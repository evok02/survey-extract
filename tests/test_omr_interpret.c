#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "test_harness.h"
#include <string.h>

static se_question_def_t make_q1(se_option_def_t opts[4]) {
    se_question_def_t question;
    memset(&question, 0, sizeof(question));
    strcpy(question.id, "Q1");
    question.type = SE_QTYPE_SINGLE_CHOICE;
    for (int i = 0; i < 4; ++i) {
        memset(&opts[i], 0, sizeof(opts[i]));
        snprintf(opts[i].value, sizeof(opts[i].value), "%d", 4 - i);
        strcpy(opts[i].kind, "checkbox");
        opts[i].region = (se_rect_t){24 + i * (44 + 24), 24, 44, 44};
    }
    question.options = opts;
    question.option_count = 4;
    return question;
}

static int test_omr_fill_separation(void) {
    se_image_t img;
    se_omr_score_t marked, empty;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 1, false, false, 0, 0), SE_OK);
    se_status_t status = se_omr_score_box(&img, (se_rect_t){24 + 68, 24, 44, 44}, &marked);
    if (status == SE_OK) status = se_omr_score_box(&img, (se_rect_t){24, 24, 44, 44}, &empty);
    se_image_free(&img);
    SE_XFAIL_IF_NOT_IMPL(status, "se_omr_score_box");
    SE_ASSERT_EQ_INT(status, SE_OK);
    SE_ASSERT(marked.fill_ratio > 0.18 && empty.fill_ratio < 0.05);
    return SE_TEST_PASS;
}

static int test_single_choice_clean_vs_strike(void) {
    se_option_def_t opts[4];
    se_question_def_t question = make_q1(opts);
    se_image_t clean, struck;
    se_answer_record_t rec_clean, rec_struck;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&clean, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&struck, 4, 44, 1, false, true, 0, 0), SE_OK);
    se_status_t status = se_interpret_single_choice(&clean, &question, 0.85, &rec_clean);
    if (status == SE_OK) status = se_interpret_single_choice(&struck, &question, 0.85, &rec_struck);
    se_image_free(&clean);
    se_image_free(&struck);
    SE_XFAIL_IF_NOT_IMPL(status, "se_interpret_single_choice");
    SE_ASSERT_EQ_INT(status, SE_OK);
    SE_ASSERT_EQ_STR(rec_clean.value, "3");
    SE_ASSERT(!rec_clean.needs_review);
    SE_ASSERT(rec_struck.needs_review && rec_struck.confidence < rec_clean.confidence);
    return SE_TEST_PASS;
}

static void draw_mark(se_image_t *img, int col, uint8_t ink) {
    int box_x = 24 + col * 68, box_y = 24;
    for (int diag = 6; diag < 38; ++diag) {
        for (int thick = -1; thick <= 1; ++thick) {
            img->data[(box_y + diag + thick) * img->stride + (box_x + diag)] = ink;
            img->data[(box_y + diag + thick) * img->stride + (box_x + 43 - diag)] = ink;
        }
    }
}

static int test_blank_faint_double_and_multi(void) {
    se_option_def_t opts[4];
    se_question_def_t question = make_q1(opts);
    se_image_t blank, faint, dbl;
    se_answer_record_t rec_blank, rec_faint, rec_dbl, rec_multi;

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&blank, 4, 44, -1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&blank, &question, 0.85, &rec_blank), SE_OK);
    SE_ASSERT_EQ_STR(rec_blank.value, "");
    SE_ASSERT(rec_blank.needs_review);
    se_image_free(&blank);

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&faint, 4, 44, 2, true, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&faint, &question, 0.85, &rec_faint), SE_OK);
    SE_ASSERT_EQ_STR(rec_faint.value, "2");
    SE_ASSERT(rec_faint.needs_review);
    se_image_free(&faint);

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&dbl, 4, 44, 0, false, false, 0, 0), SE_OK);
    draw_mark(&dbl, 2, 25);
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&dbl, &question, 0.85, &rec_dbl), SE_OK);
    SE_ASSERT(rec_dbl.needs_review && rec_dbl.confidence <= 0.56);

    question.type = SE_QTYPE_MULTI_CHOICE;
    SE_ASSERT_EQ_INT(se_interpret_multi_choice(&dbl, &question, 0.85, &rec_multi), SE_OK);
    SE_ASSERT_EQ_STR(rec_multi.value, "4;2");
    SE_ASSERT(!rec_multi.needs_review);
    se_image_free(&dbl);

    /* Very light mark (~0.11 fill, below 0.14 marked threshold) with 0.00 in others */
    se_image_t vlight;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&vlight, 4, 44, -1, false, false, 0, 0), SE_OK);
    for (int diag = 10; diag < 34; ++diag) {
        vlight.data[(24 + diag) * vlight.stride + (24 + 68 + diag)] = 150;
        vlight.data[(24 + diag) * vlight.stride + (24 + 68 + diag + 1)] = 150;
        vlight.data[(24 + diag) * vlight.stride + (24 + 68 + 43 - diag)] = 150;
        vlight.data[(24 + diag) * vlight.stride + (24 + 68 + 42 - diag)] = 150;
    }
    question.type = SE_QTYPE_SINGLE_CHOICE;
    se_answer_record_t rec_vlight;
    SE_ASSERT_EQ_INT(se_interpret_single_choice(&vlight, &question, 0.85, &rec_vlight), SE_OK);
    SE_ASSERT_EQ_STR(rec_vlight.value, "3");
    SE_ASSERT(rec_vlight.needs_review);
    se_image_free(&vlight);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"omr_fill_separation", test_omr_fill_separation},
        {"single_choice_clean_vs_strike", test_single_choice_clean_vs_strike},
        {"blank_faint_double_and_multi", test_blank_faint_double_and_multi}
    };
    return se_run_suite("omr_interpret", cases, sizeof(cases) / sizeof(cases[0]));
}
