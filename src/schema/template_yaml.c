#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>
#ifdef SE_HAS_LIBYAML
#include <yaml.h>
#endif

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

#ifdef SE_HAS_LIBYAML
static const char *node_str(const yaml_node_t *n) {
    return (n && n->type == YAML_SCALAR_NODE) ? (const char *)n->data.scalar.value : NULL;
}

static int node_int(const yaml_node_t *n, int fallback) {
    const char *s = node_str(n);
    return s ? atoi(s) : fallback;
}

static yaml_node_t *map_get(yaml_document_t *doc, const yaml_node_t *map, const char *key) {
    if (!map || map->type != YAML_MAPPING_NODE) return NULL;
    for (yaml_node_pair_t *p = map->data.mapping.pairs.start;
         p < map->data.mapping.pairs.top; ++p) {
        yaml_node_t *k = yaml_document_get_node(doc, p->key);
        const char *ks = node_str(k);
        if (ks && strcmp(ks, key) == 0) return yaml_document_get_node(doc, p->value);
    }
    return NULL;
}

static bool parse_rect(yaml_document_t *doc, const yaml_node_t *seq, se_rect_t *r) {
    if (!seq || seq->type != YAML_SEQUENCE_NODE) return false;
    ptrdiff_t cnt = seq->data.sequence.items.top - seq->data.sequence.items.start;
    if (cnt != 4) return false;
    r->x = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[0]), 0);
    r->y = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[1]), 0);
    r->w = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[2]), 0);
    r->h = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[3]), 0);
    return true;
}

static se_status_t parse_anchors(yaml_document_t *doc, const yaml_node_t *seq,
                                 se_page_template_t *pg) {
    if (!seq || seq->type != YAML_SEQUENCE_NODE) return SE_OK;
    size_t n = (size_t)(seq->data.sequence.items.top - seq->data.sequence.items.start);
    if (n == 0) return SE_OK;
    pg->anchors = calloc(n, sizeof(se_anchor_def_t));
    if (!pg->anchors) return SE_ERR_NOMEM;
    pg->anchor_count = n;
    for (size_t i = 0; i < n; ++i) {
        yaml_node_t *m = yaml_document_get_node(doc, seq->data.sequence.items.start[i]);
        copy_str(pg->anchors[i].id, sizeof(pg->anchors[i].id), node_str(map_get(doc, m, "id")));
        copy_str(pg->anchors[i].type, sizeof(pg->anchors[i].type), node_str(map_get(doc, m, "type")));
        parse_rect(doc, map_get(doc, m, "bbox"), &pg->anchors[i].bbox);
    }
    return SE_OK;
}

static se_question_type_t parse_qtype(const char *s) {
    if (s && strcmp(s, "multi_choice") == 0) return SE_QTYPE_MULTI_CHOICE;
    if (s && strcmp(s, "open_text") == 0) return SE_QTYPE_OPEN_TEXT;
    return SE_QTYPE_SINGLE_CHOICE;
}

static se_status_t parse_questions(yaml_document_t *doc, const yaml_node_t *seq,
                                   se_page_template_t *pg) {
    if (!seq || seq->type != YAML_SEQUENCE_NODE) return SE_OK;
    size_t n = (size_t)(seq->data.sequence.items.top - seq->data.sequence.items.start);
    if (n == 0) return SE_OK;
    pg->questions = calloc(n, sizeof(se_question_def_t));
    if (!pg->questions) return SE_ERR_NOMEM;
    pg->question_count = n;
    for (size_t i = 0; i < n; ++i) {
        yaml_node_t *qm = yaml_document_get_node(doc, seq->data.sequence.items.start[i]);
        se_question_def_t *q = &pg->questions[i];
        copy_str(q->id, sizeof(q->id), node_str(map_get(doc, qm, "id")));
        q->type = parse_qtype(node_str(map_get(doc, qm, "type")));
        copy_str(q->text, sizeof(q->text), node_str(map_get(doc, qm, "text")));
        parse_rect(doc, map_get(doc, qm, "text_region"), &q->text_region);
        parse_rect(doc, map_get(doc, qm, "region"), &q->open_region);
        yaml_node_t *opts = map_get(doc, qm, "options");
        if (opts && opts->type == YAML_SEQUENCE_NODE) {
            size_t no = (size_t)(opts->data.sequence.items.top - opts->data.sequence.items.start);
            q->options = calloc(no ? no : 1, sizeof(se_option_def_t));
            if (!q->options) return SE_ERR_NOMEM;
            q->option_count = no;
            for (size_t j = 0; j < no; ++j) {
                yaml_node_t *om = yaml_document_get_node(doc, opts->data.sequence.items.start[j]);
                copy_str(q->options[j].value, sizeof(q->options[j].value),
                         node_str(map_get(doc, om, "value")));
                copy_str(q->options[j].kind, sizeof(q->options[j].kind),
                         node_str(map_get(doc, om, "kind")));
                parse_rect(doc, map_get(doc, om, "region"), &q->options[j].region);
            }
        }
    }
    return SE_OK;
}

static se_status_t parse_grid_blocks(yaml_document_t *doc, const yaml_node_t *seq,
                                     se_page_template_t *pg) {
    if (!seq || seq->type != YAML_SEQUENCE_NODE || pg->question_count > 0) return SE_OK;
    size_t nb = (size_t)(seq->data.sequence.items.top - seq->data.sequence.items.start);
    size_t total_q = 0;
    for (size_t b = 0; b < nb; ++b) {
        yaml_node_t *bm = yaml_document_get_node(doc, seq->data.sequence.items.start[b]);
        int rows = node_int(map_get(doc, bm, "rows"), 0);
        if (rows > 0) total_q += (size_t)rows;
    }
    if (total_q == 0) return SE_OK;
    pg->questions = calloc(total_q, sizeof(se_question_def_t));
    if (!pg->questions) return SE_ERR_NOMEM;
    size_t qi = 0;
    for (size_t b = 0; b < nb; ++b) {
        yaml_node_t *bm = yaml_document_get_node(doc, seq->data.sequence.items.start[b]);
        const char *pfx = node_str(map_get(doc, bm, "question_prefix"));
        const char *ord = node_str(map_get(doc, bm, "row_order"));
        const char *rev = node_str(map_get(doc, bm, "reversed_scale"));
        int rows = node_int(map_get(doc, bm, "rows"), 0);
        int cols = node_int(map_get(doc, bm, "cols"), 0);
        yaml_node_t *orig = map_get(doc, bm, "origin"), *step = map_get(doc, bm, "step");
        yaml_node_t *csz = map_get(doc, bm, "cell_size");
        int ox = orig ? node_int(yaml_document_get_node(doc, orig->data.sequence.items.start[0]), 0) : 0;
        int oy = orig ? node_int(yaml_document_get_node(doc, orig->data.sequence.items.start[1]), 0) : 0;
        int sx = step ? node_int(yaml_document_get_node(doc, step->data.sequence.items.start[0]), 44) : 44;
        int sy = step ? node_int(yaml_document_get_node(doc, step->data.sequence.items.start[1]), 44) : 44;
        int cw = csz ? node_int(yaml_document_get_node(doc, csz->data.sequence.items.start[0]), 44) : 44;
        int ch = csz ? node_int(yaml_document_get_node(doc, csz->data.sequence.items.start[1]), 44) : 44;
        bool desc = ord && strcmp(ord, "descending") == 0;
        bool is_rev = rev && strcmp(rev, "true") == 0;
        for (int r = 0; r < rows; ++r) {
            se_question_def_t *q = &pg->questions[qi++];
            int num = desc ? (rows - r) : (r + 1);
            snprintf(q->id, sizeof(q->id), "%s%d", pfx ? pfx : "Q", num);
            q->type = SE_QTYPE_SINGLE_CHOICE;
            q->options = calloc((size_t)(cols > 0 ? cols : 1), sizeof(se_option_def_t));
            if (!q->options) return SE_ERR_NOMEM;
            q->option_count = (size_t)cols;
            for (int c = 0; c < cols; ++c) {
                snprintf(q->options[c].value, sizeof(q->options[c].value), "%d",
                         is_rev ? (cols - c) : (c + 1));
                copy_str(q->options[c].kind, sizeof(q->options[c].kind), "checkbox");
                q->options[c].region = (se_rect_t){ox + c * sx, oy + r * sy, cw, ch};
            }
        }
    }
    pg->question_count = qi;
    return SE_OK;
}

se_status_t se_template_load_yaml(const char *path, se_template_t *out) {
    FILE *fp = NULL;
    yaml_parser_t parser;
    yaml_document_t doc;
    se_status_t st = SE_ERR_PARSE;
    if (!path || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    fp = se_fopen_utf8(path, "rb");
    if (!fp) return SE_ERR_IO;
    if (!yaml_parser_initialize(&parser)) { fclose(fp); return SE_ERR_NOMEM; }
    yaml_parser_set_input_file(&parser, fp);
    if (!yaml_parser_load(&parser, &doc)) {
        yaml_parser_delete(&parser); fclose(fp); return SE_ERR_PARSE;
    }
    yaml_node_t *root = yaml_document_get_root_node(&doc);
    if (!root || root->type != YAML_MAPPING_NODE) goto done;
    copy_str(out->survey_id, sizeof(out->survey_id), node_str(map_get(&doc, root, "survey_id")));

    yaml_node_t *langs = map_get(&doc, root, "languages");
    if (langs && langs->type == YAML_SEQUENCE_NODE) {
        for (yaml_node_item_t *it = langs->data.sequence.items.start;
             it < langs->data.sequence.items.top; ++it) {
            const char *s = node_str(yaml_document_get_node(&doc, *it));
            if (!s) continue;
            size_t cur = strlen(out->languages);
            if (cur > 0 && cur + 1 < sizeof(out->languages)) out->languages[cur++] = '+';
            copy_str(out->languages + cur, sizeof(out->languages) - cur, s);
        }
    }

    yaml_node_t *pages = map_get(&doc, root, "pages");
    if (!pages || pages->type != YAML_SEQUENCE_NODE) goto done;
    size_t np = (size_t)(pages->data.sequence.items.top - pages->data.sequence.items.start);
    out->pages = calloc(np ? np : 1, sizeof(se_page_template_t));
    if (!out->pages) { st = SE_ERR_NOMEM; goto done; }
    out->page_count = np;
    for (size_t i = 0; i < np; ++i) {
        yaml_node_t *pm = yaml_document_get_node(&doc, pages->data.sequence.items.start[i]);
        se_page_template_t *pg = &out->pages[i];
        pg->index = node_int(map_get(&doc, pm, "index"), (int)i);
        yaml_node_t *sz = map_get(&doc, pm, "size");
        if (sz && sz->type == YAML_SEQUENCE_NODE &&
            (sz->data.sequence.items.top - sz->data.sequence.items.start) == 2) {
            pg->width = node_int(yaml_document_get_node(&doc, sz->data.sequence.items.start[0]), 0);
            pg->height = node_int(yaml_document_get_node(&doc, sz->data.sequence.items.start[1]), 0);
        }
        st = parse_anchors(&doc, map_get(&doc, pm, "anchors"), pg);
        if (st != SE_OK) goto done;
        st = parse_questions(&doc, map_get(&doc, pm, "questions"), pg);
        if (st != SE_OK) goto done;
        st = parse_grid_blocks(&doc, map_get(&doc, pm, "grid_blocks"), pg);
        if (st != SE_OK) goto done;
    }
    st = se_template_validate(out);
done:
    yaml_document_delete(&doc);
    yaml_parser_delete(&parser);
    fclose(fp);
    if (st != SE_OK) se_template_free(out);
    return st;
}
#else
se_status_t se_template_load_yaml(const char *path, se_template_t *out) {
    (void)path; (void)out;
    return SE_ERR_NOT_IMPLEMENTED;
}
#endif

se_status_t se_template_validate(const se_template_t *tpl) {
    if (!tpl || !tpl->survey_id[0] || tpl->page_count == 0) return SE_ERR_INVALID_ARG;
    for (size_t i = 0; i < tpl->page_count; ++i) {
        const se_page_template_t *pg = &tpl->pages[i];
        if (pg->width <= 0 || pg->height <= 0) return SE_ERR_INVALID_ARG;
        for (size_t j = 0; j < pg->question_count; ++j) {
            const se_question_def_t *q = &pg->questions[j];
            if (!q->id[0]) return SE_ERR_INVALID_ARG;
            if (q->type != SE_QTYPE_OPEN_TEXT && q->option_count == 0) return SE_ERR_INVALID_ARG;
            if (q->type == SE_QTYPE_OPEN_TEXT && (q->open_region.w <= 0 || q->open_region.h <= 0))
                return SE_ERR_INVALID_ARG;
        }
    }
    return SE_OK;
}

void se_template_free(se_template_t *tpl) {
    if (!tpl) return;
    for (size_t i = 0; i < tpl->page_count; ++i) {
        for (size_t j = 0; j < tpl->pages[i].question_count; ++j) {
            free(tpl->pages[i].questions[j].options);
        }
        free(tpl->pages[i].questions);
        free(tpl->pages[i].anchors);
    }
    free(tpl->pages);
    tpl->pages = NULL;
    tpl->page_count = 0;
}

se_status_t se_answer_validate(const se_answer_record_t *rec) {
    if (!rec || !rec->question_id[0] || !rec->raw[0] || !rec->provenance.method[0]) {
        return SE_ERR_INVALID_ARG;
    }
    if (rec->confidence < 0.0 || rec->confidence > 1.0) return SE_ERR_INVALID_ARG;
    return SE_OK;
}
