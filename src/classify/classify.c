#include "survey_extract/pipeline.h"
#include <ctype.h>
#include <string.h>

static bool ends_with_ci(const char *s, const char *suffix) {
    if (!s || !suffix)
        return false;
    size_t ls = strlen(s), lf = strlen(suffix);
    if (ls < lf)
        return false;
    const char *p = s + ls - lf;
    for (size_t i = 0; i < lf; ++i) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i]))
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
