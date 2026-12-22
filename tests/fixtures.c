#include "fixtures.h"
#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static se_status_t write_minimal_pdf(const char *path, const char *stream_body, bool with_font) {
    FILE *file = se_fopen_utf8(path, "wb");
    long off[6];
    int nobj = with_font ? 5 : 4;
    if (!file) return SE_ERR_IO;
    fprintf(file, "%%PDF-1.4\n");
    off[1] = ftell(file);
    fprintf(file, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    off[2] = ftell(file);
    fprintf(file, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    off[3] = ftell(file);
    if (with_font) {
        fprintf(file, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] "
                      "/Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>\nendobj\n");
    } else {
        fprintf(file, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] "
                      "/Contents 4 0 R >>\nendobj\n");
    }
    off[4] = ftell(file);
    fprintf(file, "4 0 obj\n<< /Length %zu >>\nstream\n%s\nendstream\nendobj\n",
            strlen(stream_body), stream_body);
    if (with_font) {
        off[5] = ftell(file);
        fprintf(file, "5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");
    }
    long xref = ftell(file);
    fprintf(file, "xref\n0 %d\n0000000000 65535 f \n", nobj + 1);
    for (int i = 1; i <= nobj; ++i) fprintf(file, "%010ld 00000 n \n", off[i]);
    fprintf(file, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", nobj + 1, xref);
    fclose(file);
    return SE_OK;
}

se_status_t se_fixture_write_born_digital_pdf(const char *path, const char *text) {
    char stream[512];
    if (!path || !text) return SE_ERR_INVALID_ARG;
    snprintf(stream, sizeof(stream), "BT /F1 12 Tf 72 760 Td (%s) Tj ET", text);
    return write_minimal_pdf(path, stream, true);
}

se_status_t se_fixture_write_acroform_pdf(const char *path, bool q1_ja,
                                          bool q2_laufen, bool q2_radfahren,
                                          const char *q3_text) {
    FILE *file = se_fopen_utf8(path, "wb");
    long off[10];
    char stream[512];
    if (!file) return SE_ERR_IO;
    /* Coords mapped from health_survey_v1.yml (2480x3508 -> 595x842 PDF pts, bottom-up y) */
    snprintf(stream, sizeof(stream), "BT /F1 12 Tf 55 560 Td (%s) Tj ET", q3_text ? q3_text : "");
    fprintf(file, "%%PDF-1.4\n");
    off[1] = ftell(file);
    fprintf(file, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R "
                  "/AcroForm << /Fields [6 0 R 7 0 R 8 0 R] >> >>\nendobj\n");
    off[2] = ftell(file);
    fprintf(file, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    off[3] = ftell(file);
    fprintf(file, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] "
                  "/Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R "
                  "/Annots [6 0 R 7 0 R 8 0 R] >>\nendobj\n");
    off[4] = ftell(file);
    fprintf(file, "4 0 obj\n<< /Length %zu >>\nstream\n%s\nendstream\nendobj\n",
            strlen(stream), stream);
    off[5] = ftell(file);
    fprintf(file, "5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");
    off[6] = ftell(file);
    fprintf(file, "6 0 obj\n<< /Type /Annot /Subtype /Widget /FT /Btn /T (Q1_Ja) "
                  "/Rect [48 708 60 720] /V /%s /AS /%s >>\nendobj\n",
            q1_ja ? "Yes" : "Off", q1_ja ? "Yes" : "Off");
    off[7] = ftell(file);
    fprintf(file, "7 0 obj\n<< /Type /Annot /Subtype /Widget /FT /Btn /T (Q2_Laufen) "
                  "/Rect [48 646 60 658] /V /%s /AS /%s >>\nendobj\n",
            q2_laufen ? "Yes" : "Off", q2_laufen ? "Yes" : "Off");
    off[8] = ftell(file);
    fprintf(file, "8 0 obj\n<< /Type /Annot /Subtype /Widget /FT /Btn /T (Q2_Radfahren) "
                  "/Rect [211 646 223 658] /V /%s /AS /%s >>\nendobj\n",
            q2_radfahren ? "Yes" : "Off", q2_radfahren ? "Yes" : "Off");
    long xref = ftell(file);
    fprintf(file, "xref\n0 9\n0000000000 65535 f \n");
    for (int i = 1; i <= 8; ++i) fprintf(file, "%010ld 00000 n \n", off[i]);
    fprintf(file, "trailer\n<< /Size 9 /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", xref);
    fclose(file);
    return SE_OK;
}

se_status_t se_fixture_write_scanned_pdf(const char *path, int width, int height) {
    char stream[256];
    if (!path || width <= 0 || height <= 0) return SE_ERR_INVALID_ARG;
    snprintf(stream, sizeof(stream), "q %d 0 0 %d 50 50 cm 0.9 g 0 0 1 1 re f Q", width, height);
    return write_minimal_pdf(path, stream, false);
}

static void put_px(se_image_t *img, int pos_x, int pos_y, uint8_t val) {
    if (pos_x >= 0 && pos_x < img->width && pos_y >= 0 && pos_y < img->height) {
        img->data[pos_y * img->stride + pos_x] = val;
    }
}

se_status_t se_fixture_make_checkbox_row(se_image_t *img, int cols, int cell_sz,
                                         int marked_col, bool faint, bool strike,
                                         int shift_x, int shift_y) {
    int pad = 24, gap = 24;
    int width = pad * 2 + cols * cell_sz + (cols - 1) * gap;
    int height = pad * 2 + cell_sz;
    se_status_t status = se_image_alloc(img, width, height, 1);
    if (status != SE_OK) return status;
    memset(img->data, 255, (size_t)img->stride * (size_t)img->height);
    for (int col = 0; col < cols; ++col) {
        int box_x = pad + col * (cell_sz + gap) + shift_x;
        int box_y = pad + shift_y;
        for (int i = 0; i < cell_sz; ++i) {
            put_px(img, box_x + i, box_y, 20);
            put_px(img, box_x + i, box_y + cell_sz - 1, 20);
            put_px(img, box_x, box_y + i, 20);
            put_px(img, box_x + cell_sz - 1, box_y + i, 20);
        }
        if (col == marked_col) {
            uint8_t ink = faint ? 175 : 25;
            for (int diag = 6; diag < cell_sz - 6; ++diag) {
                for (int thick = -1; thick <= 1; ++thick) {
                    put_px(img, box_x + diag, box_y + diag + thick, ink);
                    put_px(img, box_x + cell_sz - 1 - diag, box_y + diag + thick, ink);
                }
            }
            if (strike) {
                for (int off_x = -8; off_x < cell_sz + 8; ++off_x) {
                    put_px(img, box_x + off_x, box_y + cell_sz / 2, 15);
                    put_px(img, box_x + off_x, box_y + cell_sz / 2 + 1, 15);
                }
            }
        }
    }
    return SE_OK;
}

se_status_t se_fixture_save_png(const char *path, const se_image_t *img) {
    return se_image_save_png(path, img);
}
