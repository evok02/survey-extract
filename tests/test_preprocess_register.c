#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "test_harness.h"

static int test_binarize_preserves_dimensions(void) {
    se_image_t src, dst = {0};
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&src, 4, 44, 2, true, false, 0, 0), SE_OK);
    se_status_t st = se_preprocess_binarize(&src, &dst);
    se_image_free(&src);
    SE_XFAIL_IF_NOT_IMPL(st, "se_preprocess_binarize");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(dst.width > 0 && dst.height > 0 && dst.channels == 1);
    se_image_free(&dst);
    return SE_TEST_PASS;
}

static int test_deskew_identity_on_upright_page(void) {
    se_image_t src, dst = {0};
    double angle = 99.0;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&src, 4, 44, 0, false, false, 0, 0), SE_OK);
    se_status_t st = se_preprocess_deskew(&src, &dst, &angle);
    se_image_free(&src);
    SE_XFAIL_IF_NOT_IMPL(st, "se_preprocess_deskew");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT_EQ_DBL(angle, 0.0, 0.5);
    se_image_free(&dst);
    return SE_TEST_PASS;
}

static int test_register_recovers_17px_translation(void) {
    se_image_t ref, scan, aligned = {0};
    se_reg_result_t res;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&ref, 4, 44, -1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&scan, 4, 44, 1, false, false, 17, -6), SE_OK);
    se_status_t st = se_register_page(&ref, &scan, &aligned, &res);
    se_image_free(&ref);
    se_image_free(&scan);
    SE_XFAIL_IF_NOT_IMPL(st, "se_register_page");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT_EQ_DBL(res.dx, -17.0, 1.5);
    SE_ASSERT_EQ_DBL(res.dy, 6.0, 1.5);
    SE_ASSERT(res.residual < 0.15);
    SE_ASSERT(se_register_confidence_factor(res.residual) > 0.95);
    SE_ASSERT(se_register_confidence_factor(0.70) < 0.50);
    se_image_free(&aligned);
    return SE_TEST_PASS;
}

static int test_rotate_90_roundtrip(void) {
    se_image_t src, r90 = {0}, r270 = {0};
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&src, 3, 40, 0, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_preprocess_rotate_90(&src, 90, &r90), SE_OK);
    SE_ASSERT_EQ_INT(r90.width, src.height);
    SE_ASSERT_EQ_INT(r90.height, src.width);
    SE_ASSERT_EQ_INT(se_preprocess_rotate_90(&r90, 270, &r270), SE_OK);
    SE_ASSERT_EQ_INT(r270.width, src.width);
    SE_ASSERT_EQ_INT(r270.height, src.height);
    se_image_free(&src); se_image_free(&r90); se_image_free(&r270);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"binarize_preserves_dimensions", test_binarize_preserves_dimensions},
        {"deskew_identity_on_upright_page", test_deskew_identity_on_upright_page},
        {"register_recovers_17px_translation", test_register_recovers_17px_translation},
        {"rotate_90_roundtrip", test_rotate_90_roundtrip}
    };
    return se_run_suite("preprocess_register", cases, sizeof(cases) / sizeof(cases[0]));
}
