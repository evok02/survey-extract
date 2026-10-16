#include "survey_extract/pipeline.h"
#include <stdlib.h>

se_status_t se_image_alloc(se_image_t *img, int w, int h, int channels) {
    if (!img || w <= 0 || h <= 0 || (channels != 1 && channels != 3 && channels != 4)) {
        return SE_ERR_INVALID_ARG;
    }
    img->width = w;
    img->height = h;
    img->channels = channels;
    img->stride = w * channels;
    img->data = calloc((size_t)img->stride * (size_t)h, 1);
    return img->data ? SE_OK : SE_ERR_NOMEM;
}

void se_image_free(se_image_t *img) {
    if (!img) return;
    free(img->data);
    img->data = NULL;
    img->width = img->height = img->channels = img->stride = 0;
}

se_status_t se_ingest_probe(const char *path, se_doc_info_t *out) {
    (void)path; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}

se_status_t se_ingest_render_page(const char *path, int page_idx, int dpi, se_image_t *out) {
    (void)path; (void)page_idx; (void)dpi; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}
