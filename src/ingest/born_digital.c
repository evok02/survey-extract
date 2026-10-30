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
    for (const char *p = base; *p; ++p) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    const char *dot = strrchr(base, '.');
    size_t n = dot && dot > base ? (size_t)(dot - base) : strlen(base);
    if (n >= cap) n = cap - 1;
    memcpy(out, base, n);
    out[n] = '\0';
}

void se_form_result_free(se_form_result_t *form) {
    if (!form) return;
    free(form->answers);
    form->answers = NULL;
    form->answer_count = 0;
}

#ifdef SE_HAS_MUPDF
static fz_rect scale_rect(se_rect_t r, const se_page_template_t *pg, fz_rect pb) {
    float sx = (pb.x1 - pb.x0) / (float)(pg->width > 0 ? pg->width : 1);
    float sy = (pb.y1 - pb.y0) / (float)(pg->height > 0 ? pg->height : 1);
    return fz_make_rect(pb.x0 + r.x * sx, pb.y0 + r.y * sy,
                        pb.x0 + (r.x + r.w) * sx, pb.y0 + (r.y + r.h) * sy);
}

static bool rects_overlap(fz_rect a, fz_rect b) {
    return a.x0 < b.x1 && a.x1 > b.x0 && a.y0 < b.y1 && a.y1 > b.y0;
}

static void extract_stext_in_rect(fz_stext_page *tp, fz_rect box, char *out, size_t cap) {
    size_t pos = 0;
    out[0] = '\0';
    for (fz_stext_block *b = tp->first_block; b; b = b->next) {
        if (b->type != FZ_STEXT_BLOCK_TEXT) continue;
        for (fz_stext_line *ln = b->u.t.first_line; ln; ln = ln->next) {
            bool added = false;
            for (fz_stext_char *ch = ln->first_char; ch; ch = ch->next) {
                float cx = ch->origin.x, cy = ch->origin.y;
                if (cx >= box.x0 && cx <= box.x1 && cy >= box.y0 && cy <= box.y1) {
                    char utf8[8];
                    int k = fz_runetochar(utf8, ch->c);
                    if (pos + (size_t)k + 1 < cap) {
                        memcpy(out + pos, utf8, (size_t)k);
                        pos += (size_t)k;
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

static bool widget_checked_in_rect(fz_context *ctx, pdf_page *pp, fz_rect box,
                                   char *raw_val, size_t raw_cap) {
    if (!pp) return false;
    for (pdf_annot *w = pdf_first_widget(ctx, pp); w; w = pdf_next_widget(ctx, w)) {
        enum pdf_widget_type wt = pdf_widget_type(ctx, w);
        if (wt != PDF_WIDGET_TYPE_CHECKBOX && wt != PDF_WIDGET_TYPE_RADIOBUTTON) continue;
        if (!rects_overlap(pdf_bound_widget(ctx, w), box)) continue;
        const char *val = pdf_annot_field_value(ctx, w);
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
    for (size_t p = 0; p < tpl->page_count; ++p) total_q += tpl->pages[p].question_count;
    out->answers = calloc(total_q ? total_q : 1, sizeof(se_answer_record_t));
    if (!out->answers) return SE_ERR_NOMEM;

    fz_context *ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
    if (!ctx) { se_form_result_free(out); return SE_ERR_NOMEM; }
    fz_document *doc = NULL;
    se_status_t st = SE_OK;
    fz_var(doc); fz_var(st);
    fz_try(ctx) {
        fz_register_document_handlers(ctx);
        doc = fz_open_document(ctx, path);
        int np = fz_count_pages(ctx, doc);
        pdf_document *pdoc = pdf_document_from_fz_document(ctx, doc);
        size_t ai = 0;
        for (size_t p = 0; p < tpl->page_count; ++p) {
            const se_page_template_t *pg = &tpl->pages[p];
            if (pg->index < 0 || pg->index >= np) continue;
            fz_page *fp = fz_load_page(ctx, doc, pg->index);
            fz_rect pb = fz_bound_page(ctx, fp);
            fz_stext_page *tp = fz_new_stext_page_from_page(ctx, fp, NULL);
            pdf_page *pp = pdoc ? pdf_load_page(ctx, pdoc, pg->index) : NULL;
            for (size_t qi = 0; qi < pg->question_count; ++qi) {
                const se_question_def_t *q = &pg->questions[qi];
                se_answer_record_t *rec = &out->answers[ai++];
                snprintf(rec->respondent_id, sizeof(rec->respondent_id), "%s", out->respondent_id);
                snprintf(rec->source_file, sizeof(rec->source_file), "%s", path);
                snprintf(rec->question_id, sizeof(rec->question_id), "%s", q->id);
                rec->page = pg->index + 1;
                rec->type = q->type;
                rec->confidence = 1.0;
                if (q->type == SE_QTYPE_OPEN_TEXT) {
                    fz_rect r = scale_rect(q->open_region, pg, pb);
                    extract_stext_in_rect(tp, r, rec->value, sizeof(rec->value));
                    snprintf(rec->raw, sizeof(rec->raw), "text_len=%zu", strlen(rec->value));
                    snprintf(rec->provenance.method, sizeof(rec->provenance.method), "born_digital");
                    rec->provenance.bbox = q->open_region;
                } else {
                    int hits = 0;
                    snprintf(rec->provenance.method, sizeof(rec->provenance.method), "acroform");
                    snprintf(rec->raw, sizeof(rec->raw), "checked=0");
                    for (size_t oi = 0; oi < q->option_count; ++oi) {
                        fz_rect r = scale_rect(q->options[oi].region, pg, pb);
                        char wraw[64] = {0};
                        if (widget_checked_in_rect(ctx, pp, r, wraw, sizeof(wraw))) {
                            if (hits > 0 && strlen(rec->value) + 2 < sizeof(rec->value))
                                strcat(rec->value, ";");
                            strncat(rec->value, q->options[oi].value,
                                    sizeof(rec->value) - strlen(rec->value) - 1);
                            snprintf(rec->raw, sizeof(rec->raw), "%s", wraw);
                            rec->provenance.bbox = q->options[oi].region;
                            hits++;
                        }
                    }
                    if (q->type == SE_QTYPE_SINGLE_CHOICE && hits > 1) rec->confidence = 0.5;
                }
                rec->needs_review = rec->confidence < review_threshold;
            }
            if (pp) fz_drop_page(ctx, &pp->super);
            fz_drop_stext_page(ctx, tp);
            fz_drop_page(ctx, fp);
        }
        out->answer_count = ai;
        out->ok = true;
    } fz_catch(ctx) {
        st = SE_ERR_PARSE;
    }
    if (doc) fz_drop_document(ctx, doc);
    fz_drop_context(ctx);
    if (st != SE_OK) se_form_result_free(out);
    return st;
}
#else
se_status_t se_extract_born_digital(const char *path, const se_template_t *tpl,
                                    double review_threshold, se_form_result_t *out) {
    (void)path; (void)tpl; (void)review_threshold; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}
#endif
