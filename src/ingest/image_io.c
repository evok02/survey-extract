#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

se_status_t se_image_load_file(const char *path, se_image_t *out) {
    FILE *fp;
    int w = 0, h = 0, ch = 0;
    unsigned char *pix;
    if (!path || !out) return SE_ERR_INVALID_ARG;

    memset(out, 0, sizeof(*out));
    fp = se_fopen_utf8(path, "rb");
    if (!fp)
        return SE_ERR_IO;
    pix = stbi_load_from_file(fp, &w, &h, &ch, 0);
    fclose(fp);

    if (!pix || w <= 0 || h <= 0) {
        if (pix) stbi_image_free(pix);
        return SE_ERR_PARSE;
    }

    int use_ch = (ch == 1 || ch == 3 || ch == 4) ? ch : 3;
    if (use_ch != ch) {
        stbi_image_free(pix);
        fp = se_fopen_utf8(path, "rb");
        if (!fp) return SE_ERR_IO;
        pix = stbi_load_from_file(fp, &w, &h, &ch, use_ch);
        fclose(fp);
        if (!pix) return SE_ERR_PARSE;
    }

    se_status_t st = se_image_alloc(out, w, h, use_ch);
    if (st == SE_OK) memcpy(out->data, pix, (size_t)out->stride * (size_t)h);
    stbi_image_free(pix);
    return st;
}

static void png_write_cb(void *ctx, void *data, int size) {
    FILE *fp = (FILE *)ctx;
    if (fp && data && size > 0) (void)fwrite(data, 1, (size_t)size, fp);
}

se_status_t se_image_save_png(const char *path, const se_image_t *img) {
    FILE *fp;
    if (!path || !img || !img->data)
        return SE_ERR_INVALID_ARG;
    fp = se_fopen_utf8(path, "wb");
    if (!fp)
        return SE_ERR_IO;
    int ok = stbi_write_png_to_func(png_write_cb, fp, img->width, img->height,
                                    img->channels, img->data, img->stride);
    fclose(fp);
    return ok ? SE_OK : SE_ERR_IO;
}

se_status_t se_image_to_gray(const se_image_t *src, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;

    se_status_t st = se_image_alloc(dst, src->width, src->height, 1);
    if (st != SE_OK) return st;

    if (src->channels == 1) {
        for (int y = 0; y < src->height; ++y)
            memcpy(dst->data + y * dst->stride, src->data + y * src->stride, (size_t)src->width);
        return SE_OK;
    }

    for (int y = 0; y < src->height; ++y) {
        const uint8_t *row = src->data + y * src->stride;
        uint8_t *out_row = dst->data + y * dst->stride;
        for (int x = 0; x < src->width; ++x) {
            const uint8_t *p = row + x * src->channels;
            out_row[x] = (uint8_t)((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
        }
    }
    return SE_OK;
}

se_status_t se_image_crop(const se_image_t *src, se_rect_t roi, se_image_t *dst) {
    if (!src || !src->data || !dst || roi.w <= 0 || roi.h <= 0) return SE_ERR_INVALID_ARG;
    int x0 = roi.x < 0 ? 0 : roi.x;
    int y0 = roi.y < 0 ? 0 : roi.y;
    int x1 = roi.x + roi.w > src->width ? src->width : roi.x + roi.w;
    int y1 = roi.y + roi.h > src->height ? src->height : roi.y + roi.h;
    if (x1 <= x0 || y1 <= y0) return SE_ERR_INVALID_ARG;
    se_status_t st = se_image_alloc(dst, x1 - x0, y1 - y0, src->channels);
    if (st != SE_OK) return st;
    for (int y = 0; y < dst->height; ++y) {
        memcpy(dst->data + y * dst->stride,
               src->data + (y0 + y) * src->stride + x0 * src->channels,
               (size_t)dst->width * (size_t)src->channels);
    }
    return SE_OK;
}
