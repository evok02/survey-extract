#include "survey_extract/pipeline.h"
#include "survey_extract/platform.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *data;
    size_t len, cap;
} sbuf_t;

static bool sb_append(sbuf_t *sb, const char *s, size_t n) {
    if (sb->len + n + 1 > sb->cap) {
        size_t ncap = sb->cap ? sb->cap * 2 : 1024;
        while (ncap < sb->len + n + 1) ncap *= 2;
        char *tmp = realloc(sb->data, ncap);
        if (!tmp) return false;
        sb->data = tmp;
        sb->cap = ncap;
    }
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
    return true;
}

static bool sb_str(sbuf_t *sb, const char *s) { return sb_append(sb, s, strlen(s)); }

static bool sb_xml_esc(sbuf_t *sb, const char *s) {
    for (const char *p = s ? s : ""; *p; ++p) {
        if (*p == '&' && !sb_str(sb, "&amp;")) return false;
        else if (*p == '<' && !sb_str(sb, "&lt;")) return false;
        else if (*p == '>' && !sb_str(sb, "&gt;")) return false;
        else if (*p == '"' && !sb_str(sb, "&quot;")) return false;
        else if (*p != '&' && *p != '<' && *p != '>' && *p != '"' && !sb_append(sb, p, 1)) return false;
    }
    return true;
}

static uint32_t crc32_calc(const uint8_t *buf, size_t len) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c ^= buf[i];
        for (int b = 0; b < 8; ++b) c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int)(c & 1u)));
    }
    return ~c;
}

static void put16(FILE *fp, uint16_t v) {
    uint8_t b[2] = {(uint8_t)(v & 0xFFu), (uint8_t)(v >> 8)};
    fwrite(b, 1, 2, fp);
}

static void put32(FILE *fp, uint32_t v) {
    uint8_t b[4] = {(uint8_t)(v & 0xFFu), (uint8_t)((v >> 8) & 0xFFu),
                    (uint8_t)((v >> 16) & 0xFFu), (uint8_t)((v >> 24) & 0xFFu)};
    fwrite(b, 1, 4, fp);
}

typedef struct {
    const char *name;
    const uint8_t *data;
    uint32_t len, crc, offset;
} zip_entry_t;

static se_status_t write_zip(const char *path, zip_entry_t *entries, int count) {
    FILE *fp = se_fopen_utf8(path, "wb");
    if (!fp) return SE_ERR_IO;
    for (int i = 0; i < count; ++i) {
        uint16_t nlen = (uint16_t)strlen(entries[i].name);
        entries[i].crc = crc32_calc(entries[i].data, entries[i].len);
        entries[i].offset = (uint32_t)ftell(fp);
        put32(fp, 0x04034B50u); put16(fp, 20); put16(fp, 0); put16(fp, 0);
        put16(fp, 0); put16(fp, 0); put32(fp, entries[i].crc);
        put32(fp, entries[i].len); put32(fp, entries[i].len);
        put16(fp, nlen); put16(fp, 0);
        fwrite(entries[i].name, 1, nlen, fp);
        fwrite(entries[i].data, 1, entries[i].len, fp);
    }
    uint32_t cd_off = (uint32_t)ftell(fp);
    for (int i = 0; i < count; ++i) {
        uint16_t nlen = (uint16_t)strlen(entries[i].name);
        put32(fp, 0x02014B50u); put16(fp, 20); put16(fp, 20); put16(fp, 0); put16(fp, 0);
        put16(fp, 0); put16(fp, 0); put32(fp, entries[i].crc);
        put32(fp, entries[i].len); put32(fp, entries[i].len);
        put16(fp, nlen); put16(fp, 0); put16(fp, 0); put16(fp, 0); put16(fp, 0);
        put32(fp, 0); put32(fp, entries[i].offset);
        fwrite(entries[i].name, 1, nlen, fp);
    }
    uint32_t cd_sz = (uint32_t)ftell(fp) - cd_off;
    put32(fp, 0x06054B50u); put16(fp, 0); put16(fp, 0);
    put16(fp, (uint16_t)count); put16(fp, (uint16_t)count);
    put32(fp, cd_sz); put32(fp, cd_off); put16(fp, 0);
    fclose(fp);
    return SE_OK;
}

se_status_t se_export_xlsx(const char *path, const se_form_result_t *forms, size_t n) {
    if (!path || (!forms && n > 0)) return SE_ERR_INVALID_ARG;
    const char *qids[256];
    size_t nq = 0;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < forms[i].answer_count && nq < 256; ++j) {
            bool seen = false;
            for (size_t k = 0; k < nq; ++k)
                if (strcmp(qids[k], forms[i].answers[j].question_id) == 0) { seen = true; break; }
            if (!seen) qids[nq++] = forms[i].answers[j].question_id;
        }
    }

    sbuf_t sh = {0};
    sb_str(&sh, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
                "<sheetData><row r=\"1\"><c t=\"inlineStr\"><is><t>respondent_id</t></is></c>");
    for (size_t k = 0; k < nq; ++k) {
        sb_str(&sh, "<c t=\"inlineStr\"><is><t>");
        sb_xml_esc(&sh, qids[k]);
        sb_str(&sh, "</t></is></c>");
    }
    sb_str(&sh, "</row>");
    for (size_t i = 0; i < n; ++i) {
        char rb[64];
        snprintf(rb, sizeof(rb), "<row r=\"%zu\"><c t=\"inlineStr\"><is><t>", i + 2);
        sb_str(&sh, rb); sb_xml_esc(&sh, forms[i].respondent_id); sb_str(&sh, "</t></is></c>");
        for (size_t k = 0; k < nq; ++k) {
            const char *val = "";
            for (size_t j = 0; j < forms[i].answer_count; ++j) {
                if (strcmp(forms[i].answers[j].question_id, qids[k]) == 0) {
                    val = forms[i].answers[j].value;
                    break;
                }
            }
            sb_str(&sh, "<c t=\"inlineStr\"><is><t>");
            sb_xml_esc(&sh, val);
            sb_str(&sh, "</t></is></c>");
        }
        sb_str(&sh, "</row>");
    }
    sb_str(&sh, "</sheetData></worksheet>");

    static const char k_ct[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/></Types>";
    static const char k_rels[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>";
    static const char k_wb[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"Survey\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";
    static const char k_wbrels[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>";

    zip_entry_t entries[5] = {
        {"[Content_Types].xml", (const uint8_t *)k_ct, (uint32_t)(sizeof(k_ct) - 1), 0, 0},
        {"_rels/.rels", (const uint8_t *)k_rels, (uint32_t)(sizeof(k_rels) - 1), 0, 0},
        {"xl/workbook.xml", (const uint8_t *)k_wb, (uint32_t)(sizeof(k_wb) - 1), 0, 0},
        {"xl/_rels/workbook.xml.rels", (const uint8_t *)k_wbrels, (uint32_t)(sizeof(k_wbrels) - 1), 0, 0},
        {"xl/worksheets/sheet1.xml", (const uint8_t *)sh.data, (uint32_t)sh.len, 0, 0}
    };
    se_status_t st = write_zip(path, entries, 5);
    free(sh.data);
    return st;
}
