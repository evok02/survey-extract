#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#ifdef SE_HAS_TESSERACT
#include <tesseract/capi.h>
#endif

static void trim_copy(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    while (*src && isspace((unsigned char)*src)) src++;
    size_t n = strlen(src);
    while (n > 0 && isspace((unsigned char)src[n - 1])) n--;
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

bool se_ocr_resolve_tessdata(const char *override_dir, char *out, size_t cap) {
    const char *env = getenv("TESSDATA_PREFIX");
    const char *candidates[6] = {
        override_dir, env, "tessdata", "../tessdata",
        "/usr/share/tessdata", "/usr/share/tesseract-ocr/5/tessdata"
    };
    if (!out || cap == 0) return false;
    out[0] = '\0';
    for (size_t i = 0; i < 6; ++i) {
        if (candidates[i] && candidates[i][0] && se_path_is_dir(candidates[i])) {
            size_t n = strlen(candidates[i]);
            if (n >= cap) n = cap - 1;
            memcpy(out, candidates[i], n);
            out[n] = '\0';
            return true;
        }
    }
    return false;
}

se_status_t se_ocr_region(const se_image_t *img, se_rect_t roi, const char *lang,
                          char *text_out, size_t text_cap, double *conf_out) {
    if (!img || !img->data || !text_out || text_cap == 0) return SE_ERR_INVALID_ARG;
    text_out[0] = '\0';
    if (conf_out) *conf_out = 0.0;

#ifdef SE_HAS_TESSERACT
    se_image_t crop = {0};
    const se_image_t *target = img;
    if (roi.w > 0 && roi.h > 0) {
        se_status_t st = se_image_crop(img, roi, &crop);
        if (st != SE_OK) return st;
        target = &crop;
    }

    TessBaseAPI *api = TessBaseAPICreate();
    if (!api) { se_image_free(&crop); return SE_ERR_NOMEM; }

    char dp_buf[512];
    const char *dp = se_ocr_resolve_tessdata(NULL, dp_buf, sizeof(dp_buf)) ? dp_buf : NULL;
    const char *use_lang = (lang && lang[0]) ? lang : "deu+eng";
    if (TessBaseAPIInit3(api, dp, use_lang) != 0) {
        TessBaseAPIDelete(api);
        se_image_free(&crop);
        return SE_ERR_UNSUPPORTED;
    }

    TessBaseAPISetImage(api, target->data, target->width, target->height,
                        target->channels, target->stride);
    char *raw = TessBaseAPIGetUTF8Text(api);
    int mean_conf = TessBaseAPIMeanTextConf(api);
    if (raw) {
        trim_copy(raw, text_out, text_cap);
        TessDeleteText(raw);
    }
    if (conf_out) {
        double c = (double)mean_conf / 100.0;
        *conf_out = c < 0.0 ? 0.0 : (c > 1.0 ? 1.0 : c);
    }
    TessBaseAPIDelete(api);
    se_image_free(&crop);
    return SE_OK;
#else
    (void)roi; (void)lang;
    return SE_ERR_NOT_IMPLEMENTED;
#endif
}
