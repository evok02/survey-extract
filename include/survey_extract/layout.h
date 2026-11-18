#ifndef SURVEY_EXTRACT_LAYOUT_H
#define SURVEY_EXTRACT_LAYOUT_H

#include "survey_extract/status.h"
#include "survey_extract/types.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    SE_LAYOUT_UNKNOWN = 0,
    SE_LAYOUT_A_GRID = 1,
    SE_LAYOUT_B_FRONT = 2
} se_page_layout_t;

typedef struct {
    se_rect_t *boxes;
    size_t count;
} se_box_list_t;

typedef struct {
    se_rect_t cells[29][5];
    int cols_per_row[29];
    int ref_width;
    int ref_height;
    bool valid;
} se_likert_grid_t;

se_status_t se_layout_detect_checkboxes(const se_image_t *img, se_box_list_t *out);
void se_box_list_free(se_box_list_t *list);
se_page_layout_t se_layout_classify_page(const se_box_list_t *boxes, int img_w, int img_h);

se_status_t se_layout_extract_likert_grid(const se_box_list_t *boxes, int img_w, int img_h,
                                          se_likert_grid_t *out);
se_status_t se_layout_consensus_grid(const se_likert_grid_t *grids, size_t n,
                                     se_likert_grid_t *out);
se_status_t se_layout_write_grid_yaml(const char *path, const se_likert_grid_t *grid);
se_status_t se_layout_snap_grid(const se_likert_grid_t *base, const se_box_list_t *page_boxes,
                                se_likert_grid_t *snapped);
bool se_layout_is_blank_likert_page(const se_image_t *img, const se_likert_grid_t *grid);

#endif
