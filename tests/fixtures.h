#ifndef SURVEY_EXTRACT_TEST_FIXTURES_H
#define SURVEY_EXTRACT_TEST_FIXTURES_H

#include "survey_extract/status.h"
#include "survey_extract/types.h"
#include <stdbool.h>

se_status_t se_fixture_write_born_digital_pdf(const char *path, const char *text);
se_status_t se_fixture_write_acroform_pdf(const char *path, bool q1_ja,
                                          bool q2_laufen, bool q2_radfahren,
                                          const char *q3_text);
se_status_t se_fixture_write_scanned_pdf(const char *path, int width, int height);
se_status_t se_fixture_make_checkbox_row(se_image_t *img, int cols, int cell_sz,
                                         int marked_col, bool faint, bool strike,
                                         int shift_x, int shift_y);
se_status_t se_fixture_save_png(const char *path, const se_image_t *img);

#endif
