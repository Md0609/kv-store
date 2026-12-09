#ifndef TEST_H
#define TEST_H
#include <stdio.h>
#include <string.h>

static int test_ok = 0, test_mal = 0;

#define CHECK(cond) do { \
        if (cond) test_ok++; \
        else { test_mal++; fprintf(stderr, "FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

#define CHECK_STR(a, b) do { \
        const char *a_ = (a), *b_ = (b); \
        if (a_ && b_ && strcmp(a_, b_) == 0) test_ok++; \
        else { test_mal++; fprintf(stderr, "FALLA %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, \
                                   a_ ? a_ : "(NULL)", b_ ? b_ : "(NULL)"); } \
    } while (0)

#define TEST_RESUMEN() (printf("%d/%d tests OK\n", test_ok, test_ok + test_mal), test_mal != 0)
#endif
