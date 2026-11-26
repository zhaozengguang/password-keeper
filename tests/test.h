#ifndef PK_TEST_H
#define PK_TEST_H
#include <stdio.h>

static int pk_test_total = 0;
static int pk_test_failed = 0;

#define CHECK(cond) do { \
    ++pk_test_total; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++pk_test_failed; \
    } \
} while (0)

#define CHECK_EQ(a, b) do { \
    long long va_ = (long long)(a), vb_ = (long long)(b); \
    ++pk_test_total; \
    if (va_ != vb_) { \
        fprintf(stderr, "FAIL %s:%d: %s == %s (%lld != %lld)\n", \
                __FILE__, __LINE__, #a, #b, va_, vb_); \
        ++pk_test_failed; \
    } \
} while (0)

#define TEST_DONE() do { \
    printf("%s: %d/%d checks passed\n", __FILE__, \
           pk_test_total - pk_test_failed, pk_test_total); \
    return pk_test_failed ? 1 : 0; \
} while (0)

#endif
