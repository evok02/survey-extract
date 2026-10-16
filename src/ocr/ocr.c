#include "survey_extract/pipeline.h"

se_status_t se_ocr_region(const se_image_t *img, se_rect_t roi, const char *lang,
                          char *text_out, size_t text_cap, double *conf_out) {
    (void)img; (void)roi; (void)lang; (void)text_out; (void)text_cap; (void)conf_out;
    return SE_ERR_NOT_IMPLEMENTED;
}
