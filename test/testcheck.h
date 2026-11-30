#ifndef BE_TESTCHECK_H
#define BE_TESTCHECK_H
#include "bestedit.h"
#define EXPECT_INT(X, Y) expectInt(__FILE__, __LINE__, #X, (i64)(X), (i64)(Y))
#define EXPECT_STR(X, Y) expectStr(__FILE__, __LINE__, #X, (X), (Y))
void expectInt(const char *, int, const char *, i64, i64);
void expectStr(const char *, int, const char *, const char *, const char *);
void testStats(const char *);
#endif
