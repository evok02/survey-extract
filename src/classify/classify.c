#include "survey_extract/pipeline.h"
#include <ctype.h>
#include <string.h>

static bool ends_with_ci(const char *str, const char *suffix) {
    if (!str || !suffix)
        return false;
    size_t str_len = strlen(str), suffix_len = strlen(suffix);
    if (str_len < suffix_len)
        return false;
    const char *tail = str + str_len - suffix_len;
    for (size_t i = 0; i < suffix_len; ++i) {
        if (tolower((unsigned char)tail[i]) != tolower((unsigned char)suffix[i]))
            return false;
    }
    return true;
}

se_doc_kind_t se_classify_document(const char *path, const se_doc_info_t *info) {
    if (!path || !info) return SE_DOC_UNKNOWN;
    if (ends_with_ci(path, ".pdf")) {
        if (info->has_text_layer || info->has_acroform) return SE_DOC_BORN_DIGITAL;
        return SE_DOC_SCANNED_PDF;
    }
    if (ends_with_ci(path, ".png") || ends_with_ci(path, ".jpg") ||
        ends_with_ci(path, ".jpeg") || ends_with_ci(path, ".bmp") ||
        ends_with_ci(path, ".tif") || ends_with_ci(path, ".tiff")) {
        return SE_DOC_PHOTO_IMAGE;
    }
    return SE_DOC_UNKNOWN;
}

const char *se_doc_kind_str(se_doc_kind_t kind) {
    switch (kind) {
    case SE_DOC_BORN_DIGITAL: return "born_digital";
    case SE_DOC_SCANNED_PDF: return "scanned_pdf";
    case SE_DOC_PHOTO_IMAGE: return "photo_image";
    default: return "unknown";
    }
}
