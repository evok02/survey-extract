#include "survey_extract/pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SE_HAS_MUPDF
#include <mupdf/fitz.h>
#include <mupdf/pdf.h>
#endif

static void derive_respondent_id(const char *path, char *out, size_t cap) {
    const char *base = path ? path : "form";
    for (const char *cursor = base; *cursor; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') base = cursor + 1;
    }
    const char *dot = strrchr(base, '.');
    size_t len = dot && dot > base ? (size_t)(dot - base) : strlen(base);
    if (len >= cap) len = cap - 1;
    memcpy(out, base, len);
    out[len] = '\0';
}

void se_form_result_free(se_form_result_t *form) {
    if (!form) return;
    free(form->answers);
    form->answers = NULL;
    form->answer_count = 0;
}

#ifdef SE_HAS_MUPDF
static fz_rect scale_rect(se_rect_t rect, const se_page_template_t *page_tpl, fz_rect page_bounds) {
    float scale_x = (page_bounds.x1 - page_bounds.x0) / (float)(page_tpl->width > 0 ? page_tpl->width : 1);
    float scale_y = (page_bounds.y1 - page_bounds.y0) / (float)(page_tpl->height > 0 ? page_tpl->height : 1);
    return fz_make_rect(page_bounds.x0 + rect.x * scale_x, page_bounds.y0 + rect.y * scale_y,
                        page_bounds.x0 + (rect.x + rect.w) * scale_x,
                        page_bounds.y0 + (rect.y + rect.h) * scale_y);
}

static bool rects_overlap(fz_rect rect_a, fz_rect rect_b) {
    return rect_a.x0 < rect_b.x1 && rect_a.x1 > rect_b.x0 &&
           rect_a.y0 < rect_b.y1 && rect_a.y1 > rect_b.y0;
}

static void extract_stext_in_rect(fz_stext_page *text_page, fz_rect box, char *out, size_t cap) {
    size_t pos = 0;
    out[0] = '\0';
    for (fz_stext_block *blk = text_page->first_block; blk; blk = blk->next) {
        if (blk->type != FZ_STEXT_BLOCK_TEXT) continue;
        for (fz_stext_line *line = blk->u.t.first_line; line; line = line->next) {
            bool added = false;
            for (fz_stext_char *ch = line->first_char; ch; ch = ch->next) {
                float orig_x = ch->origin.x, orig_y = ch->origin.y;
                if (orig_x >= box.x0 && orig_x <= box.x1 && orig_y >= box.y0 && orig_y <= box.y1) {
                    char utf8[8];
                    int bytes = fz_runetochar(utf8, ch->c);
                    if (pos + (size_t)bytes + 1 < cap) {
                        memcpy(out + pos, utf8, (size_t)bytes);
                        pos += (size_t)bytes;
                        added = true;
                    }
                }
            }
            if (added && pos > 0 && out[pos - 1] != ' ' && pos + 2 < cap) out[pos++] = ' ';
        }
    }
    while (pos > 0 && out[pos - 1] == ' ') pos--;
    out[pos] = '\0';
}

static bool widget_checked_in_rect(fz_context *ctx, pdf_page *pdf_pg, fz_rect box,
                                   char *raw_val, size_t raw_cap) {
    if (!pdf_pg) return false;
    for (pdf_annot *widget = pdf_first_widget(ctx, pdf_pg); widget; widget = pdf_next_widget(ctx, widget)) {
        enum pdf_widget_type wtype = pdf_widget_type(ctx, widget);
        if (wtype != PDF_WIDGET_TYPE_CHECKBOX && wtype != PDF_WIDGET_TYPE_RADIOBUTTON) continue;
        if (!rects_overlap(pdf_bound_widget(ctx, widget), box)) continue;
        const char *val = pdf_annot_field_value(ctx, widget);
        if (val && val[0] && strcmp(val, "Off") != 0) {
            snprintf(raw_val, raw_cap, "widget=%s", val);
            return true;
        }
    }
    return false;
}

se_status_t se_extract_born_digital(const char *path, const se_template_t *tpl,
                                    double review_threshold, se_form_result_t *out) {
    if (!path || !tpl || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    derive_respondent_id(path, out->respondent_id, sizeof(out->respondent_id));
    snprintf(out->source_file, sizeof(out->source_file), "%s", path);
    out->doc_kind = SE_DOC_BORN_DIGITAL;

    size_t total_q = 0;
    for (size_t page_idx = 0; page_idx < tpl->page_count; ++page_idx)
        total_q += tpl->pages[page_idx].question_count;
    out->answers = calloc(total_q ? total_q : 1, sizeof(se_answer_record_t));
    if (!out->answers) return SE_ERR_NOMEM;

    fz_context *ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!ctx) { se_form_result_free(out); return SE_ERR_NOMEM; }
    fz_document *doc = NULL;
    se_status_t status = SE_OK;
    fz_var(doc); fz_var(status);
    fz_try(ctx) {
        fz_register_document_handlers(ctx);
        doc = fz_open_document(ctx, path);
        int num_pages = fz_count_pages(ctx, doc);
        pdf_document *pdoc = pdf_document_from_fz_document(ctx, doc);
        size_t answer_idx = 0;
        for (size_t page_idx = 0; page_idx < tpl->page_count; ++page_idx) {
            const se_page_template_t *page_tpl = &tpl->pages[page_idx];
            if (page_tpl->index < 0 || page_tpl->index >= num_pages) continue;
            fz_page *fz_pg = fz_load_page(ctx, doc, page_tpl->index);
            fz_rect page_bounds = fz_bound_page(ctx, fz_pg);
            fz_stext_page *text_page = fz_new_stext_page_from_page(ctx, fz_pg, NULL);
            pdf_page *pdf_pg = pdoc ? pdf_load_page(ctx, pdoc, page_tpl->index) : NULL;
            for (size_t q_idx = 0; q_idx < page_tpl->question_count; ++q_idx) {
                const se_question_def_t *question = &page_tpl->questions[q_idx];
                se_answer_record_t *rec = &out->answers[answer_idx++];
                snprintf(rec->respondent_id, sizeof(rec->respondent_id), "%s", out->respondent_id);
                snprintf(rec->source_file, sizeof(rec->source_file), "%s", path);
                snprintf(rec->question_id, sizeof(rec->question_id), "%s", question->id);
                rec->page = page_tpl->index + 1;
                rec->type = question->type;
                rec->confidence = 1.0;
                if (question->type == SE_QTYPE_OPEN_TEXT) {
                    fz_rect rect = scale_rect(question->open_region, page_tpl, page_bounds);
                    extract_stext_in_rect(text_page, rect, rec->value, sizeof(rec->value));
                    snprintf(rec->raw, sizeof(rec->raw), "text_len=%zu", strlen(rec->value));
                    snprintf(rec->provenance.method, sizeof(rec->provenance.method), "born_digital");
                    rec->provenance.bbox = question->open_region;
                } else {
                    int hits = 0;
                    snprintf(rec->provenance.method, sizeof(rec->provenance.method), "acroform");
                    snprintf(rec->raw, sizeof(rec->raw), "checked=0");
                    for (size_t opt_idx = 0; opt_idx < question->option_count; ++opt_idx) {
                        fz_rect rect = scale_rect(question->options[opt_idx].region, page_tpl, page_bounds);
                        char widget_raw[64] = {0};
                        if (widget_checked_in_rect(ctx, pdf_pg, rect, widget_raw, sizeof(widget_raw))) {
                            if (hits > 0 && strlen(rec->value) + 2 < sizeof(rec->value))
                                strcat(rec->value, ";");
                            strncat(rec->value, question->options[opt_idx].value,
                                    sizeof(rec->value) - strlen(rec->value) - 1);
                            snprintf(rec->raw, sizeof(rec->raw), "%s", widget_raw);
                            rec->provenance.bbox = question->options[opt_idx].region;
                            hits++;
                        }
                    }
                    if (question->type == SE_QTYPE_SINGLE_CHOICE && hits > 1) rec->confidence = 0.5;
                }
                rec->needs_review = rec->confidence < review_threshold;
            }
            if (pdf_pg) fz_drop_page(ctx, &pdf_pg->super);
            fz_drop_stext_page(ctx, text_page);
            fz_drop_page(ctx, fz_pg);
        }
        out->answer_count = answer_idx;
        out->ok = true;
    } fz_catch(ctx) {
        status = SE_ERR_PARSE;
    }
    if (doc) fz_drop_document(ctx, doc);
    fz_drop_context(ctx);
    if (status != SE_OK) se_form_result_free(out);
    return status;
}
#else
se_status_t se_extract_born_digital(const char *path, const se_template_t *tpl,
                                    double review_threshold, se_form_result_t *out) {
    (void)path; (void)tpl; (void)review_threshold; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}
#endif
