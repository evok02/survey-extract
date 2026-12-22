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

static bool sb_append(sbuf_t *sbuf, const char *str, size_t len) {
    if (sbuf->len + len + 1 > sbuf->cap) {
        size_t new_cap = sbuf->cap ? sbuf->cap * 2 : 1024;
        while (new_cap < sbuf->len + len + 1) new_cap *= 2;
        char *tmp = realloc(sbuf->data, new_cap);
        if (!tmp) return false;
        sbuf->data = tmp;
        sbuf->cap = new_cap;
    }
    memcpy(sbuf->data + sbuf->len, str, len);
    sbuf->len += len;
    sbuf->data[sbuf->len] = '\0';
    return true;
}

static bool sb_str(sbuf_t *sbuf, const char *str) { return sb_append(sbuf, str, strlen(str)); }

static bool sb_xml_esc(sbuf_t *sbuf, const char *str) {
    for (const char *cursor = str ? str : ""; *cursor; ++cursor) {
        if (*cursor == '&' && !sb_str(sbuf, "&amp;")) return false;
        else if (*cursor == '<' && !sb_str(sbuf, "&lt;")) return false;
        else if (*cursor == '>' && !sb_str(sbuf, "&gt;")) return false;
        else if (*cursor == '"' && !sb_str(sbuf, "&quot;")) return false;
        else if (*cursor != '&' && *cursor != '<' && *cursor != '>' && *cursor != '"' && !sb_append(sbuf, cursor, 1)) return false;
    }
    return true;
}

static uint32_t crc32_calc(const uint8_t *buf, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= buf[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int)(crc & 1u)));
    }
    return ~crc;
}

static void put16(FILE *file, uint16_t val) {
    uint8_t bytes[2] = {(uint8_t)(val & 0xFFu), (uint8_t)(val >> 8)};
    fwrite(bytes, 1, 2, file);
}

static void put32(FILE *file, uint32_t val) {
    uint8_t bytes[4] = {(uint8_t)(val & 0xFFu), (uint8_t)((val >> 8) & 0xFFu),
                        (uint8_t)((val >> 16) & 0xFFu), (uint8_t)((val >> 24) & 0xFFu)};
    fwrite(bytes, 1, 4, file);
}

typedef struct {
    const char *name;
    const uint8_t *data;
    uint32_t len, crc, offset;
} zip_entry_t;

static se_status_t write_zip(const char *path, zip_entry_t *entries, int count) {
    FILE *file = se_fopen_utf8(path, "wb");
    if (!file) return SE_ERR_IO;
    for (int i = 0; i < count; ++i) {
        uint16_t nlen = (uint16_t)strlen(entries[i].name);
        entries[i].crc = crc32_calc(entries[i].data, entries[i].len);
        entries[i].offset = (uint32_t)ftell(file);
        put32(file, 0x04034B50u); put16(file, 20); put16(file, 0); put16(file, 0);
        put16(file, 0); put16(file, 0); put32(file, entries[i].crc);
        put32(file, entries[i].len); put32(file, entries[i].len);
        put16(file, nlen); put16(file, 0);
        fwrite(entries[i].name, 1, nlen, file);
        fwrite(entries[i].data, 1, entries[i].len, file);
    }
    uint32_t cd_off = (uint32_t)ftell(file);
    for (int i = 0; i < count; ++i) {
        uint16_t nlen = (uint16_t)strlen(entries[i].name);
        put32(file, 0x02014B50u); put16(file, 20); put16(file, 20); put16(file, 0); put16(file, 0);
        put16(file, 0); put16(file, 0); put32(file, entries[i].crc);
        put32(file, entries[i].len); put32(file, entries[i].len);
        put16(file, nlen); put16(file, 0); put16(file, 0); put16(file, 0); put16(file, 0);
        put32(file, 0); put32(file, entries[i].offset);
        fwrite(entries[i].name, 1, nlen, file);
    }
    uint32_t cd_sz = (uint32_t)ftell(file) - cd_off;
    put32(file, 0x06054B50u); put16(file, 0); put16(file, 0);
    put16(file, (uint16_t)count); put16(file, (uint16_t)count);
    put32(file, cd_sz); put32(file, cd_off); put16(file, 0);
    fclose(file);
    return SE_OK;
}

se_status_t se_export_xlsx(const char *path, const se_form_result_t *forms, size_t form_count) {
    if (!path || (!forms && form_count > 0)) return SE_ERR_INVALID_ARG;
    const char *qids[256];
    size_t qid_count = 0;
    for (size_t i = 0; i < form_count; ++i) {
        for (size_t j = 0; j < forms[i].answer_count && qid_count < 256; ++j) {
            bool seen = false;
            for (size_t k = 0; k < qid_count; ++k)
                if (strcmp(qids[k], forms[i].answers[j].question_id) == 0) { seen = true; break; }
            if (!seen) qids[qid_count++] = forms[i].answers[j].question_id;
        }
    }

    sbuf_t sheet = {0};
    sb_str(&sheet, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                   "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
                   "<sheetData><row r=\"1\"><c t=\"inlineStr\"><is><t>respondent_id</t></is></c>");
    for (size_t k = 0; k < qid_count; ++k) {
        sb_str(&sheet, "<c t=\"inlineStr\"><is><t>");
        sb_xml_esc(&sheet, qids[k]);
        sb_str(&sheet, "</t></is></c>");
    }
    sb_str(&sheet, "</row>");
    for (size_t i = 0; i < form_count; ++i) {
        char row_buf[64];
        snprintf(row_buf, sizeof(row_buf), "<row r=\"%zu\"><c t=\"inlineStr\"><is><t>", i + 2);
        sb_str(&sheet, row_buf); sb_xml_esc(&sheet, forms[i].respondent_id); sb_str(&sheet, "</t></is></c>");
        for (size_t k = 0; k < qid_count; ++k) {
            const char *val = "";
            for (size_t j = 0; j < forms[i].answer_count; ++j) {
                if (strcmp(forms[i].answers[j].question_id, qids[k]) == 0) {
                    val = forms[i].answers[j].value;
                    break;
                }
            }
            sb_str(&sheet, "<c t=\"inlineStr\"><is><t>");
            sb_xml_esc(&sheet, val);
            sb_str(&sheet, "</t></is></c>");
        }
        sb_str(&sheet, "</row>");
    }
    sb_str(&sheet, "</sheetData></worksheet>");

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
        {"xl/worksheets/sheet1.xml", (const uint8_t *)sheet.data, (uint32_t)sheet.len, 0, 0}
    };
    se_status_t status = write_zip(path, entries, 5);
    free(sheet.data);
    return status;
}
