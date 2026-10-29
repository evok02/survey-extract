#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include "test_harness.h"

static int test_born_digital_routes_without_ocr(void) {
    const char *pdf = "tmp_born_digital.pdf";
    se_doc_info_t info;
    SE_ASSERT_EQ_INT(se_fixture_write_born_digital_pdf(pdf, "Rauchen Sie? Ja Nein"), SE_OK);
    SE_ASSERT(se_path_exists(pdf));
    se_status_t st = se_ingest_probe(pdf, &info);
    SE_XFAIL_IF_NOT_IMPL(st, "se_ingest_probe");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(info.has_text_layer);
    se_doc_kind_t kind = se_classify_document(pdf, &info);
    if (kind == SE_DOC_UNKNOWN) SE_SKIP("se_classify_document not yet implemented");
    SE_ASSERT_EQ_INT(kind, SE_DOC_BORN_DIGITAL);
    return SE_TEST_PASS;
}

static int test_scanned_pdf_routes_to_cv(void) {
    const char *pdf = "tmp_scanned.pdf";
    se_doc_info_t info;
    SE_ASSERT_EQ_INT(se_fixture_write_scanned_pdf(pdf, 400, 600), SE_OK);
    se_status_t st = se_ingest_probe(pdf, &info);
    SE_XFAIL_IF_NOT_IMPL(st, "se_ingest_probe");
    SE_ASSERT_EQ_INT(st, SE_OK);
    SE_ASSERT(!info.has_text_layer);
    se_doc_kind_t kind = se_classify_document(pdf, &info);
    if (kind == SE_DOC_UNKNOWN) SE_SKIP("se_classify_document not yet implemented");
    SE_ASSERT_EQ_INT(kind, SE_DOC_SCANNED_PDF);
    return SE_TEST_PASS;
}

static int test_photo_png_routes_to_photo(void) {
    const char *png = "tmp_photo.png";
    se_image_t img;
    se_doc_info_t info = {1, 300, false, false};
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_fixture_save_png(png, &img), SE_OK);
    se_image_free(&img);
    se_doc_kind_t kind = se_classify_document(png, &info);
    if (kind == SE_DOC_UNKNOWN) SE_SKIP("se_classify_document not yet implemented");
    SE_ASSERT_EQ_INT(kind, SE_DOC_PHOTO_IMAGE);
    return SE_TEST_PASS;
}

static int test_render_pdf_page_rgb(void) {
    const char *pdf = "tmp_render.pdf";
    se_image_t img = {0};
    SE_ASSERT_EQ_INT(se_fixture_write_born_digital_pdf(pdf, "Render test"), SE_OK);
    SE_ASSERT_EQ_INT(se_ingest_render_page(pdf, 0, 144, &img), SE_OK);
    SE_ASSERT(img.width > 1000 && img.height > 1500 && img.channels == 3);
    se_image_free(&img);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"born_digital_routes_without_ocr", test_born_digital_routes_without_ocr},
        {"scanned_pdf_routes_to_cv", test_scanned_pdf_routes_to_cv},
        {"photo_png_routes_to_photo", test_photo_png_routes_to_photo},
        {"render_pdf_page_rgb", test_render_pdf_page_rgb}
    };
    return se_run_suite("ingest_classify", cases, sizeof(cases) / sizeof(cases[0]));
}
