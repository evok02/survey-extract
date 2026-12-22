#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#ifdef SE_HAS_MUPDF
#include <mupdf/fitz.h>
#include <mupdf/pdf.h>
#endif

static bool has_pdf_ext(const char *path) {
    size_t len = path ? strlen(path) : 0;
    if (len < 4) return false;
    const char *ext = path + len - 4;
    return ext[0] == '.' && tolower((unsigned char)ext[1]) == 'p' &&
           tolower((unsigned char)ext[2]) == 'd' && tolower((unsigned char)ext[3]) == 'f';
}

se_status_t se_image_alloc(se_image_t *img, int width, int height, int channels) {
    if (!img || width <= 0 || height <= 0 || (channels != 1 && channels != 3 && channels != 4)) {
        return SE_ERR_INVALID_ARG;
    }
    img->width = width;
    img->height = height;
    img->channels = channels;
    img->stride = width * channels;
    img->data = calloc((size_t)img->stride * (size_t)height, 1);
    return img->data ? SE_OK : SE_ERR_NOMEM;
}

void se_image_free(se_image_t *img) {
    if (!img) return;
    free(img->data);
    img->data = NULL;
    img->width = img->height = img->channels = img->stride = 0;
}

/* Probes a file (first 3 PDF pages via MuPDF) for page count, text layer, and AcroForm widgets. */
se_status_t se_ingest_probe(const char *path, se_doc_info_t *out) {
    if (!path || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    if (!se_path_exists(path)) return SE_ERR_IO;
    if (!has_pdf_ext(path)) {
        out->page_count = 1;
        out->dpi = 300;
        return SE_OK;
    }
#ifdef SE_HAS_MUPDF
    fz_context *ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!ctx) return SE_ERR_NOMEM;
    fz_document *doc = NULL;
    se_status_t status = SE_OK;
    fz_var(doc);
    fz_var(status);
    fz_try(ctx) {
        fz_register_document_handlers(ctx);
        doc = fz_open_document(ctx, path);
        int num_pages = fz_count_pages(ctx, doc);
        out->page_count = num_pages;
        out->dpi = 72;
        int check = num_pages < 3 ? num_pages : 3;
        pdf_document *pdoc = pdf_document_from_fz_document(ctx, doc);
        for (int i = 0; i < check; ++i) {
            fz_stext_page *text_page = fz_new_stext_page_from_page_number(ctx, doc, i, NULL);
            for (fz_stext_block *blk = text_page->first_block; blk && !out->has_text_layer; blk = blk->next) {
                if (blk->type == FZ_STEXT_BLOCK_TEXT && blk->u.t.first_line != NULL) {
                    out->has_text_layer = true;
                }
            }
            fz_drop_stext_page(ctx, text_page);
            if (pdoc && !out->has_acroform) {
                pdf_page *pdf_pg = pdf_load_page(ctx, pdoc, i);
                if (pdf_first_widget(ctx, pdf_pg) != NULL)
                    out->has_acroform = true;
                fz_drop_page(ctx, &pdf_pg->super);
            }
        }
    } fz_catch(ctx) {
        status = SE_ERR_PARSE;
    }
    if (doc) fz_drop_document(ctx, doc);
    fz_drop_context(ctx);
    return status;
#else
    return SE_ERR_NOT_IMPLEMENTED;
#endif
}

/* Rasterizes a PDF page at the requested DPI (or loads an image file for page 0) into RGB. */
se_status_t se_ingest_render_page(const char *path, int page_idx, int dpi, se_image_t *out) {
    if (!path || !out || page_idx < 0 || dpi < 72) return SE_ERR_INVALID_ARG;
    if (!has_pdf_ext(path)) {
        return page_idx == 0 ? se_image_load_file(path, out) : SE_ERR_INVALID_ARG;
    }
#ifdef SE_HAS_MUPDF
    fz_context *ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!ctx) return SE_ERR_NOMEM;
    fz_document *doc = NULL;
    fz_pixmap *pix = NULL;
    se_status_t status = SE_OK;
    fz_var(doc);
    fz_var(pix);
    fz_var(status);
    fz_try(ctx) {
        fz_register_document_handlers(ctx);
        doc = fz_open_document(ctx, path);
        float zoom = (float)dpi / 72.0f;
        pix = fz_new_pixmap_from_page_number(ctx, doc, page_idx, fz_scale(zoom, zoom),
                                             fz_device_rgb(ctx), 0);
        status = se_image_alloc(out, pix->w, pix->h, 3);
        if (status == SE_OK) {
            for (int pos_y = 0; pos_y < pix->h; ++pos_y) {
                memcpy(out->data + pos_y * out->stride,
                       pix->samples + (size_t)pos_y * (size_t)pix->stride, (size_t)pix->w * 3);
            }
        }
    } fz_catch(ctx) {
        status = SE_ERR_PARSE;
    }
    if (pix) fz_drop_pixmap(ctx, pix);
    if (doc) fz_drop_document(ctx, doc);
    fz_drop_context(ctx);
    return status;
#else
    return SE_ERR_NOT_IMPLEMENTED;
#endif
}
