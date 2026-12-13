#include "fixtures.h"
#include "survey_extract/layout.h"
#include "survey_extract/pipeline.h"
#include "test_harness.h"
#include <string.h>

static int test_detect_checkboxes_synthetic(void) {
    se_image_t img;
    se_box_list_t boxes;
    se_template_t tpl;
    SE_ASSERT_EQ_INT(se_fixture_make_checkbox_row(&img, 4, 44, 1, false, false, 0, 0), SE_OK);
    SE_ASSERT_EQ_INT(se_layout_detect_checkboxes(&img, &boxes), SE_OK);
    SE_ASSERT_EQ_INT(boxes.count, 4);
    SE_ASSERT_EQ_INT(se_layout_write_generic_yaml("tmp_generic.yml", &boxes,
                                                  img.width, img.height), SE_OK);
    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_generic.yml", &tpl), SE_OK);
    SE_ASSERT_EQ_INT(tpl.pages[0].question_count, 1);
    SE_ASSERT_EQ_INT(tpl.pages[0].questions[0].option_count, 4);
    se_template_free(&tpl);
    se_box_list_free(&boxes);
    se_image_free(&img);
    return SE_TEST_PASS;
}

static int test_consensus_grid_and_yaml_roundtrip(void) {
    se_likert_grid_t grids[3], cons;
    memset(grids, 0, sizeof(grids));
    for (int g = 0; g < 3; ++g) {
        grids[g].valid = true;
        grids[g].ref_width = 2480;
        grids[g].ref_height = 3508;
        int jitter = (g == 2) ? 40 : g; /* grid[2] is a noisy outlier */
        for (int r = 0; r < 29; ++r) {
            int nc = r < 18 ? 4 : 5;
            grids[g].cols_per_row[r] = nc;
            for (int c = 0; c < nc; ++c) {
                grids[g].cells[r][c] = (se_rect_t){100 + c * 90 + jitter, 200 + r * 80, 44, 44};
            }
        }
    }
    SE_ASSERT_EQ_INT(se_layout_consensus_grid(grids, 3, &cons), SE_OK);
    SE_ASSERT(cons.valid);
    SE_ASSERT_EQ_INT(cons.cells[0][0].x, 101); /* median of {100, 101, 140} */

    SE_ASSERT_EQ_INT(se_layout_write_grid_yaml("tmp_auto_grid.yml", &cons), SE_OK);
    se_template_t tpl;
    SE_ASSERT_EQ_INT(se_template_load_yaml("tmp_auto_grid.yml", &tpl), SE_OK);
    SE_ASSERT_EQ_INT(tpl.pages[0].question_count, 29);
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[0].id, "B10_18");
    SE_ASSERT_EQ_STR(tpl.pages[0].questions[28].id, "B8_1");
    se_template_free(&tpl);
    return SE_TEST_PASS;
}

static int test_snap_grid_recovers_shift(void) {
    se_likert_grid_t base, snapped;
    se_box_list_t shifted;
    se_rect_t arr[127];
    memset(&base, 0, sizeof(base));
    base.valid = true;
    base.ref_width = 1240;
    base.ref_height = 1754;
    size_t k = 0;
    for (int r = 0; r < 29; ++r) {
        int nc = r < 18 ? 4 : 5;
        base.cols_per_row[r] = nc;
        for (int c = 0; c < nc; ++c) {
            base.cells[r][c] = (se_rect_t){80 + c * 50, 100 + r * 40, 22, 22};
            arr[k++] = (se_rect_t){80 + c * 50 + 14, 100 + r * 40 - 9, 22, 22};
        }
    }
    shifted.boxes = arr;
    shifted.count = k;
    SE_ASSERT_EQ_INT(se_layout_snap_grid(&base, &shifted, &snapped), SE_OK);
    SE_ASSERT_EQ_INT(snapped.cells[0][0].x, 94);
    SE_ASSERT_EQ_INT(snapped.cells[0][0].y, 91);
    return SE_TEST_PASS;
}

static int test_layout_b_snap_and_b11_crop(void) {
    se_layout_b_t base, snapped;
    se_rect_t shifted[30];
    se_box_list_t bl = {shifted, 30};
    memset(&base, 0, sizeof(base));
    base.valid_demo = true;
    base.valid_tables = true;
    base.b1[0] = (se_rect_t){108, 551, 15, 15};
    size_t k = 0;
    for (int r = 0; r < 6; ++r) {
        for (int c = 0; c < 5; ++c) {
            base.b6[r][c] = (se_rect_t){700 + c * 90, 1000 + r * 30, 22, 22};
            shifted[k++] = (se_rect_t){700 + c * 90 + 11, 1000 + r * 30 - 5, 22, 22};
        }
    }
    SE_ASSERT_EQ_INT(se_layout_snap_front_page(&base, &bl, 1242, &snapped), SE_OK);
    SE_ASSERT_EQ_INT(snapped.b1[0].x, 119);
    SE_ASSERT_EQ_INT(snapped.b1[0].y, 546);

    se_image_t img;
    char rel[128] = {0};
    SE_ASSERT_EQ_INT(se_image_alloc(&img, 400, 600, 1), SE_OK);
    memset(img.data, 240, (size_t)img.stride * (size_t)img.height);
    SE_ASSERT_EQ_INT(se_layout_crop_b11_open_text(&img, "tmp_b11_rev", "resp_01", rel, sizeof(rel)),
                     SE_OK);
    SE_ASSERT_EQ_STR(rel, "resp_01_B11_8T.png");
    se_image_free(&img);

    /* Multi-page consensus recovers all 12 demo boxes even if each page misses 1 */
    se_rect_t p0[11], p1[11], p2[11];
    const se_rect_t full[12] = {
        {108, 551, 15, 15}, {251, 551, 15, 15}, {375, 551, 15, 15}, {504, 551, 15, 15},
        {108, 627, 15, 15}, {251, 627, 15, 15}, {403, 627, 15, 15}, {550, 627, 15, 15},
        {108, 704, 15, 15}, {231, 704, 15, 15}, {108, 780, 15, 15}, {231, 780, 15, 15}
    };
    for (int i = 0, k0 = 0, k1 = 0, k2 = 0; i < 12; ++i) {
        if (i != 0) p0[k0++] = full[i];
        if (i != 5) p1[k1++] = full[i];
        if (i != 10) p2[k2++] = full[i];
    }
    se_box_list_t pages[3] = {{p0, 11}, {p1, 11}, {p2, 11}};
    se_layout_b_t cons_b;
    SE_ASSERT_EQ_INT(se_layout_detect_front_consensus(pages, 3, 1242, 1755, &cons_b), SE_OK);
    SE_ASSERT(cons_b.valid_demo);
    return SE_TEST_PASS;
}

int main(void) {
    const se_test_case_t cases[] = {
        {"detect_checkboxes_synthetic", test_detect_checkboxes_synthetic},
        {"consensus_grid_and_yaml_roundtrip", test_consensus_grid_and_yaml_roundtrip},
        {"snap_grid_recovers_shift", test_snap_grid_recovers_shift},
        {"layout_b_snap_and_b11_crop", test_layout_b_snap_and_b11_crop}
    };
    return se_run_suite("layout", cases, sizeof(cases) / sizeof(cases[0]));
}
