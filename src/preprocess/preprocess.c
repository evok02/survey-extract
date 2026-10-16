#include "survey_extract/pipeline.h"

se_status_t se_preprocess_deskew(const se_image_t *src, se_image_t *dst, double *angle_deg) {
    (void)src; (void)dst; (void)angle_deg;
    return SE_ERR_NOT_IMPLEMENTED;
}

se_status_t se_preprocess_binarize(const se_image_t *src, se_image_t *dst) {
    (void)src; (void)dst;
    return SE_ERR_NOT_IMPLEMENTED;
}
