#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "test_harness.h"
#include <stdlib.h>
#include <string.h>

static int test_perspective_quad_and_unwarp(void) {
    se_image_t photo, unwarp = {0};
    SE_ASSERT_EQ_INT(se_image_alloc(&photo, 320, 400, 1), SE_OK);
    memset(photo.data, 25, (size_t)photo.stride * (size_t)photo.height);
    /* Draw a bright trapezoid simulating a tilted phone photo of a sheet */
    for (int y = 40; y <= 360; ++y) {
        double t = (double)(y - 40) / 320.0;
        int xl = (int)(60.0 - 30.0 * t);
        int xr = (int)(260.0 + 30.0 * t);
        for (int x = xl; x <= xr; ++x) photo.data[y * photo.stride + x] = 240;
    }
    for (int y = 165; y <= 215; ++y)
        for (int x = 140; x <= 180; ++x) photo.data[y * photo.stride + x] = 20;

    se_quad_t q;
    SE_ASSERT_EQ_INT(se_preprocess_find_page_quad(&photo, &q), SE_OK);
    SE_ASSERT_EQ_DBL(q.x[0], 60.0, 2.0);
    SE_ASSERT_EQ_DBL(q.x[1], 260.0, 2.0);
    SE_ASSERT_EQ_DBL(q.x[2], 290.0, 2.0);
    SE_ASSERT_EQ_DBL(q.x[3], 30.0, 2.0);

    SE_ASSERT_EQ_INT(se_preprocess_unwarp_quad(&photo, &q, 200, 260, &unwarp), SE_OK);
    int corner = unwarp.data[10 * unwarp.stride + 10];
    int center = unwarp.data[130 * unwarp.stride + 100];
    se_image_free(&photo);
    se_image_free(&unwarp);
    SE_ASSERT(corner > 200);
    SE_ASSERT(center < 80);
    return SE_TEST_PASS;
}

static int test_lighting_gradient_normalization(void) {
    se_image_t src, norm = {0};
    SE_ASSERT_EQ_INT(se_image_alloc(&src, 200, 120, 1), SE_OK);
    for (int y = 0; y < 120; ++y) {
        for (int x = 0; x < 200; ++x) {
            src.data[y * src.stride + x] = (uint8_t)(90 + (150 * x) / 200);
        }
    }
    SE_ASSERT_EQ_INT(se_preprocess_normalize_lighting(&src, &norm), SE_OK);
    int left = norm.data[60 * norm.stride + 20];
    int right = norm.data[60 * norm.stride + 180];
    SE_ASSERT(abs(left - right) < 15);
    se_image_free(&src);
    se_image_free(&norm);
    return SE_TEST_PASS;
}

static int test_quality_gate_blur_vs_crisp(void) {
    se_image_t flat, crisp;
    se_quality_t qf, qc;
    SE_ASSERT_EQ_INT(se_image_alloc(&flat, 160, 100, 1), SE_OK);
    memset(flat.data, 180, (size_t)flat.stride * (size_t)flat.height);
    SE_ASSERT_EQ_INT(se_ingest_quality_check(&flat, &qf), SE_OK);
    SE_ASSERT(!qf.acceptable);
    se_image_free(&flat);

    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&crisp, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_ingest_quality_check(&crisp, &qc), SE_OK);
    SE_ASSERT(qc.acceptable && qc.blur_score > 100.0);
    se_image_free(&crisp);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"perspective_quad_and_unwarp", test_perspective_quad_and_unwarp},
        {"lighting_gradient_normalization", test_lighting_gradient_normalization},
        {"quality_gate_blur_vs_crisp", test_quality_gate_blur_vs_crisp}
    };
    return se_run_suite("photo", cases, sizeof(cases) / sizeof(cases[0]));
}
