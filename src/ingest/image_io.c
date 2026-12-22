#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

se_status_t se_image_load_file(const char *path, se_image_t *out) {
    FILE *file;
    int width = 0, height = 0, channels = 0;
    unsigned char *pix;
    if (!path || !out) return SE_ERR_INVALID_ARG;

    memset(out, 0, sizeof(*out));
    file = se_fopen_utf8(path, "rb");
    if (!file)
        return SE_ERR_IO;
    pix = stbi_load_from_file(file, &width, &height, &channels, 0);
    fclose(file);

    if (!pix || width <= 0 || height <= 0) {
        if (pix) stbi_image_free(pix);
        return SE_ERR_PARSE;
    }

    int use_ch = (channels == 1 || channels == 3 || channels == 4) ? channels : 3;
    if (use_ch != channels) {
        stbi_image_free(pix);
        file = se_fopen_utf8(path, "rb");
        if (!file) return SE_ERR_IO;
        pix = stbi_load_from_file(file, &width, &height, &channels, use_ch);
        fclose(file);
        if (!pix) return SE_ERR_PARSE;
    }

    se_status_t status = se_image_alloc(out, width, height, use_ch);
    if (status == SE_OK) memcpy(out->data, pix, (size_t)out->stride * (size_t)height);
    stbi_image_free(pix);
    return status;
}

static void png_write_cb(void *ctx, void *data, int size) {
    FILE *file = (FILE *)ctx;
    if (file && data && size > 0) (void)fwrite(data, 1, (size_t)size, file);
}

se_status_t se_image_save_png(const char *path, const se_image_t *img) {
    FILE *file;
    if (!path || !img || !img->data)
        return SE_ERR_INVALID_ARG;
    file = se_fopen_utf8(path, "wb");
    if (!file)
        return SE_ERR_IO;
    int write_ok = stbi_write_png_to_func(png_write_cb, file, img->width, img->height,
                                          img->channels, img->data, img->stride);
    fclose(file);
    return write_ok ? SE_OK : SE_ERR_IO;
}

se_status_t se_image_to_gray(const se_image_t *src, se_image_t *dst) {
    if (!src || !src->data || !dst) return SE_ERR_INVALID_ARG;

    se_status_t status = se_image_alloc(dst, src->width, src->height, 1);
    if (status != SE_OK) return status;

    if (src->channels == 1) {
        for (int pos_y = 0; pos_y < src->height; ++pos_y)
            memcpy(dst->data + pos_y * dst->stride, src->data + pos_y * src->stride, (size_t)src->width);
        return SE_OK;
    }

    for (int pos_y = 0; pos_y < src->height; ++pos_y) {
        const uint8_t *row = src->data + pos_y * src->stride;
        uint8_t *out_row = dst->data + pos_y * dst->stride;
        for (int pos_x = 0; pos_x < src->width; ++pos_x) {
            const uint8_t *pixel = row + pos_x * src->channels;
            out_row[pos_x] = (uint8_t)((77 * pixel[0] + 150 * pixel[1] + 29 * pixel[2]) >> 8);
        }
    }
    return SE_OK;
}

se_status_t se_image_crop(const se_image_t *src, se_rect_t roi, se_image_t *dst) {
    if (!src || !src->data || !dst || roi.w <= 0 || roi.h <= 0) return SE_ERR_INVALID_ARG;
    int min_x = roi.x < 0 ? 0 : roi.x;
    int min_y = roi.y < 0 ? 0 : roi.y;
    int max_x = roi.x + roi.w > src->width ? src->width : roi.x + roi.w;
    int max_y = roi.y + roi.h > src->height ? src->height : roi.y + roi.h;
    if (max_x <= min_x || max_y <= min_y) return SE_ERR_INVALID_ARG;
    se_status_t status = se_image_alloc(dst, max_x - min_x, max_y - min_y, src->channels);
    if (status != SE_OK) return status;
    for (int pos_y = 0; pos_y < dst->height; ++pos_y) {
        memcpy(dst->data + pos_y * dst->stride,
               src->data + (min_y + pos_y) * src->stride + min_x * src->channels,
               (size_t)dst->width * (size_t)src->channels);
    }
    return SE_OK;
}
