#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdlib.h>
#include <string.h>
#ifdef SE_HAS_LIBYAML
#include <yaml.h>
#endif

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0'; return;
    }
    size_t len = strlen(src);

    if (len >= cap)
        len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

#ifdef SE_HAS_LIBYAML
static const char *node_str(const yaml_node_t *node) {
    return (node && node->type == YAML_SCALAR_NODE) ? (const char *)node->data.scalar.value : NULL;
}

static int node_int(const yaml_node_t *node, int fallback) {
    const char *str = node_str(node);
    return str ? atoi(str) : fallback;
}

static yaml_node_t *map_get(yaml_document_t *doc, const yaml_node_t *map, const char *key) {
    if (!map || map->type != YAML_MAPPING_NODE) return NULL;
    for (yaml_node_pair_t *pair = map->data.mapping.pairs.start;
         pair < map->data.mapping.pairs.top; ++pair) {
        yaml_node_t *key_node = yaml_document_get_node(doc, pair->key);
        const char *key_str = node_str(key_node);
        if (key_str && strcmp(key_str, key) == 0)
            return yaml_document_get_node(doc, pair->value);
    }
    return NULL;
}

static bool parse_rect(yaml_document_t *doc, const yaml_node_t *seq, se_rect_t *rect) {
    if (!seq || seq->type != YAML_SEQUENCE_NODE)
        return false;
    ptrdiff_t count = seq->data.sequence.items.top - seq->data.sequence.items.start;
    if (count != 4)
        return false;
    rect->x = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[0]), 0);
    rect->y = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[1]), 0);
    rect->w = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[2]), 0);
    rect->h = node_int(yaml_document_get_node(doc, seq->data.sequence.items.start[3]), 0);
    return true;
}

static se_question_type_t parse_qtype(const char *str) {
    if (str && strcmp(str, "multi_choice") == 0) return SE_QTYPE_MULTI_CHOICE;
    if (str && strcmp(str, "open_text") == 0) return SE_QTYPE_OPEN_TEXT;
    return SE_QTYPE_SINGLE_CHOICE;
}

static se_status_t parse_questions(yaml_document_t *doc, const yaml_node_t *seq,
                                   se_page_template_t *page_tpl) {
    if (!seq || seq->type != YAML_SEQUENCE_NODE)
        return SE_OK;
    size_t num_questions = (size_t)(seq->data.sequence.items.top - seq->data.sequence.items.start);
    if (num_questions == 0) return SE_OK;
    page_tpl->questions = calloc(num_questions, sizeof(se_question_def_t));
    if (!page_tpl->questions) return SE_ERR_NOMEM;
    page_tpl->question_count = num_questions;
    for (size_t i = 0; i < num_questions; ++i) {
        yaml_node_t *question_map = yaml_document_get_node(doc, seq->data.sequence.items.start[i]);
        se_question_def_t *question = &page_tpl->questions[i];
        copy_str(question->id, sizeof(question->id), node_str(map_get(doc, question_map, "id")));
        question->type = parse_qtype(node_str(map_get(doc, question_map, "type")));
        copy_str(question->text, sizeof(question->text), node_str(map_get(doc, question_map, "text")));
        parse_rect(doc, map_get(doc, question_map, "text_region"), &question->text_region);
        parse_rect(doc, map_get(doc, question_map, "region"), &question->open_region);
        yaml_node_t *opts = map_get(doc, question_map, "options");
        if (opts && opts->type == YAML_SEQUENCE_NODE) {
            size_t num_opts = (size_t)(opts->data.sequence.items.top - opts->data.sequence.items.start);
            question->options = calloc(num_opts ? num_opts : 1, sizeof(se_option_def_t));
            if (!question->options) return SE_ERR_NOMEM;
            question->option_count = num_opts;
            for (size_t j = 0; j < num_opts; ++j) {
                yaml_node_t *opt_map = yaml_document_get_node(doc, opts->data.sequence.items.start[j]);
                copy_str(question->options[j].value, sizeof(question->options[j].value),
                         node_str(map_get(doc, opt_map, "value")));
                copy_str(question->options[j].kind, sizeof(question->options[j].kind),
                         node_str(map_get(doc, opt_map, "kind")));
                parse_rect(doc, map_get(doc, opt_map, "region"), &question->options[j].region);
            }
        }
    }
    return SE_OK;
}

se_status_t se_template_load_yaml(const char *path, se_template_t *out) {
    FILE *file = NULL;
    yaml_parser_t parser;
    yaml_document_t doc;
    se_status_t status = SE_ERR_PARSE;
    if (!path || !out) return SE_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    file = se_fopen_utf8(path, "rb");
    if (!file) return SE_ERR_IO;
    if (!yaml_parser_initialize(&parser)) { fclose(file); return SE_ERR_NOMEM; }
    yaml_parser_set_input_file(&parser, file);
    if (!yaml_parser_load(&parser, &doc)) {
        yaml_parser_delete(&parser); fclose(file); return SE_ERR_PARSE;
    }
    yaml_node_t *root = yaml_document_get_root_node(&doc);
    if (!root || root->type != YAML_MAPPING_NODE) goto done;
    copy_str(out->survey_id, sizeof(out->survey_id), node_str(map_get(&doc, root, "survey_id")));

    yaml_node_t *langs = map_get(&doc, root, "languages");
    if (langs && langs->type == YAML_SEQUENCE_NODE) {
        for (yaml_node_item_t *item = langs->data.sequence.items.start;
             item < langs->data.sequence.items.top; ++item) {
            const char *lang_str = node_str(yaml_document_get_node(&doc, *item));
            if (!lang_str) continue;
            size_t cur = strlen(out->languages);
            if (cur > 0 && cur + 1 < sizeof(out->languages)) out->languages[cur++] = '+';
            copy_str(out->languages + cur, sizeof(out->languages) - cur, lang_str);
        }
    }

    yaml_node_t *pages = map_get(&doc, root, "pages");
    if (!pages || pages->type != YAML_SEQUENCE_NODE) goto done;
    size_t num_pages = (size_t)(pages->data.sequence.items.top - pages->data.sequence.items.start);
    out->pages = calloc(num_pages ? num_pages : 1, sizeof(se_page_template_t));
    if (!out->pages) { status = SE_ERR_NOMEM; goto done; }
    out->page_count = num_pages;
    for (size_t i = 0; i < num_pages; ++i) {
        yaml_node_t *page_map = yaml_document_get_node(&doc, pages->data.sequence.items.start[i]);
        se_page_template_t *page_tpl = &out->pages[i];
        page_tpl->index = node_int(map_get(&doc, page_map, "index"), (int)i);
        yaml_node_t *size_seq = map_get(&doc, page_map, "size");
        if (size_seq && size_seq->type == YAML_SEQUENCE_NODE &&
            (size_seq->data.sequence.items.top - size_seq->data.sequence.items.start) == 2) {
            page_tpl->width = node_int(yaml_document_get_node(&doc, size_seq->data.sequence.items.start[0]), 0);
            page_tpl->height = node_int(yaml_document_get_node(&doc, size_seq->data.sequence.items.start[1]), 0);
        }
        status = parse_questions(&doc, map_get(&doc, page_map, "questions"), page_tpl);
        if (status != SE_OK) goto done;
    }
    status = se_template_validate(out);
done:
    yaml_document_delete(&doc);
    yaml_parser_delete(&parser);
    fclose(file);
    if (status != SE_OK) se_template_free(out);
    return status;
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
        const se_page_template_t *page_tpl = &tpl->pages[i];
        if (page_tpl->width <= 0 || page_tpl->height <= 0) return SE_ERR_INVALID_ARG;
        for (size_t j = 0; j < page_tpl->question_count; ++j) {
            const se_question_def_t *question = &page_tpl->questions[j];
            if (!question->id[0]) return SE_ERR_INVALID_ARG;
            if (question->type != SE_QTYPE_OPEN_TEXT && question->option_count == 0) return SE_ERR_INVALID_ARG;
            if (question->type == SE_QTYPE_OPEN_TEXT &&
                (question->open_region.w <= 0 || question->open_region.h <= 0))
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
