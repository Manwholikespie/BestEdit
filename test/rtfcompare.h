#ifndef BE_RTFCOMPARE_H
#define BE_RTFCOMPARE_H
#include "cocoa.h"
#include "bestedit.h"
/*
** A small set of strings.
*/
typedef struct StrSet StrSet;
struct StrSet {
  int n;                          /* Number of strings in the set */
  char az[24][64];                /* The strings */
};

extern int rtfVerbose;
const char *describe(id);
void setPrint(StrSet *);
void noteDiff(StrSet *, const char *, int, const char *);
void paraDiff(id, id, int, StrSet *);
void dictDiff(id, id, id, unsigned long, StrSet *);
void attrDiff(id, id, StrSet *);
#endif
