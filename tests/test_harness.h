#ifndef SURVEY_EXTRACT_TEST_HARNESS_H
#define SURVEY_EXTRACT_TEST_HARNESS_H

#include "survey_extract/status.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SE_TEST_PASS 0
#define SE_TEST_FAIL 1
#define SE_TEST_SKIP 77

typedef int (*se_test_fn)(void);

typedef struct {
    const char *name;
    se_test_fn fn;
} se_test_case_t;

#define SE_ASSERT(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return SE_TEST_FAIL; \
    } \
} while (0)

#define SE_ASSERT_EQ_INT(a, b) do { \
    long long _va = (long long)(a), _vb = (long long)(b); \
    if (_va != _vb) { \
        fprintf(stderr, "  FAIL %s:%d: %s (%lld) != %s (%lld)\n", \
                __FILE__, __LINE__, #a, _va, #b, _vb); \
        return SE_TEST_FAIL; \
    } \
} while (0)

#define SE_ASSERT_EQ_DBL(a, b, eps) do { \
    double _va = (double)(a), _vb = (double)(b); \
    if (fabs(_va - _vb) > (double)(eps)) { \
        fprintf(stderr, "  FAIL %s:%d: %s (%.6f) != %s (%.6f)\n", \
                __FILE__, __LINE__, #a, _va, #b, _vb); \
        return SE_TEST_FAIL; \
    } \
} while (0)

#define SE_ASSERT_EQ_STR(a, b) do { \
    const char *_sa = (a), *_sb = (b); \
    if (!_sa || !_sb || strcmp(_sa, _sb) != 0) { \
        fprintf(stderr, "  FAIL %s:%d: \"%s\" != \"%s\"\n", \
                __FILE__, __LINE__, _sa ? _sa : "(null)", _sb ? _sb : "(null)"); \
        return SE_TEST_FAIL; \
    } \
} while (0)

#define SE_SKIP(reason) do { \
    fprintf(stderr, "  SKIP/XFAIL: %s\n", (reason)); \
    return SE_TEST_SKIP; \
} while (0)

#define SE_XFAIL_IF_NOT_IMPL(st, label) do { \
    if ((st) == SE_ERR_NOT_IMPLEMENTED) { \
        SE_SKIP(label " not yet implemented"); \
    } \
} while (0)

static inline int se_run_suite(const char *suite, const se_test_case_t *cases, size_t n) {
    size_t passed = 0, failed = 0, skipped = 0;
    printf("[SUITE] %s (%zu tests)\n", suite, n);
    for (size_t i = 0; i < n; ++i) {
        int rc = cases[i].fn();
        if (rc == SE_TEST_PASS) {
            printf("  PASS %s\n", cases[i].name);
            passed++;
        } else if (rc == SE_TEST_SKIP) {
            printf("  XFAIL/SKIP %s\n", cases[i].name);
            skipped++;
        } else {
            printf("  FAIL %s\n", cases[i].name);
            failed++;
        }
    }
    printf("[SUMMARY] %s: %zu passed, %zu skipped/xfail, %zu failed\n",
           suite, passed, skipped, failed);
    if (failed > 0) return SE_TEST_FAIL;
    if (skipped > 0) return SE_TEST_SKIP;
    return SE_TEST_PASS;
}

#endif
