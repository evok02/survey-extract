#ifndef SURVEY_EXTRACT_LAYOUT_H
#define SURVEY_EXTRACT_LAYOUT_H

#include "survey_extract/status.h"
#include "survey_extract/types.h"
#include <stddef.h>

typedef struct {
    se_rect_t *boxes;
    size_t count;
} se_box_list_t;

se_status_t se_layout_detect_checkboxes(const se_image_t *img, se_box_list_t *out);
void se_box_list_free(se_box_list_t *list);
se_status_t se_layout_write_generic_yaml(const char *path, const se_box_list_t *boxes,
                                         int img_w, int img_h);
se_status_t se_layout_write_generic_yaml_pages(const char *path, const se_box_list_t *pages,
                                               const int *widths, const int *heights,
                                               size_t page_count);

#endif
