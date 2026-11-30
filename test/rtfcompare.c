#include "rtfcompare.h"
#include <stdio.h>
#include <string.h>

/*
** Return the description of object p as a C string, with newlines
** turned into spaces.
*/
const char *describe(id p) {
  id z;
  if ( p == 0 ) return "(none)";
  z = msg0(id, p, "description");
  z = msg2(id, z, "stringByReplacingOccurrencesOfString:withString:", id, S("\n"), id,
           S(" "));
  return msg0(const char *, z, "UTF8String");
}

/*
** Add the name of object pKey to set p.  Return true if it was not
** already there.
*/
static int setAdd(StrSet *p, id pKey) {
  const char *z = describe(pKey);
  int i;
  for ( i = 0; i < p->n; i++ ) {
    if ( strcmp(p->az[i], z) == 0 ) return 0;
  }
  if ( p->n < ArraySize(p->az) ) {
    snprintf(p->az[p->n++], sizeof(p->az[0]), "%s", z);
  }
  return 1;
}

/*
** Print the content of set p, or "-" if it is empty.
*/
void setPrint(StrSet *p) {
  int i;
  if ( p->n == 0 ) printf("-");
  for ( i = 0; i < p->n; i++ )
    printf("%s%s", i ? "," : "", p->az[i]);
}

/*
** Return true if pA and pB are colors that look the same.  The same
** color can be recorded in more than one color space, so the colors
** are compared after converting both to sRGB.
*/
static int sameColor(id pA, id pB) {
  id pSpace = msg0(id, cls("NSColorSpace"), "sRGBColorSpace");
  double a[4], b[4];
  int i;
  if ( !msg1(BOOL, pA, "isKindOfClass:", id, cls("NSColor")) ) return 0;
  if ( !msg1(BOOL, pB, "isKindOfClass:", id, cls("NSColor")) ) return 0;
  pA = msg1(id, pA, "colorUsingColorSpace:", id, pSpace);
  pB = msg1(id, pB, "colorUsingColorSpace:", id, pSpace);
  if ( pA == 0 || pB == 0 ) return 0;
  msg4(void, pA, "getRed:green:blue:alpha:", double *, &a[0], double *, &a[1], double *,
       &a[2], double *, &a[3]);
  msg4(void, pB, "getRed:green:blue:alpha:", double *, &b[0], double *, &b[1], double *,
       &b[2], double *, &b[3]);
  for ( i = 0; i < 4; i++ ) {
    double d = a[i] - b[i];
    if ( d > 0.004 || d < -0.004 ) return 0;
  }
  return 1;
}

/*
** Return true if the paragraph of attributed string pText that
** contains index i holds any Hebrew or Arabic text.
*/
static int isRtl(id pText, unsigned long i) {
  id zStr = msg0(id, pText, "string");
  NSRange r;
  unsigned long k;
  r.location = i;
  r.length = 0;
  r = msg1(NSRange, zStr, "paragraphRangeForRange:", NSRange, r);
  for ( k = r.location; k < r.location + r.length; k++ ) {
    unsigned int c = msg1(u16, zStr, "characterAtIndex:", unsigned long, k);
    if ( (c >= 0x0590 && c <= 0x08ff) || (c >= 0xfb1d && c <= 0xfdff) ||
         (c >= 0xfe70 && c <= 0xfeff) ) {
      return 1;
    }
  }
  return 0;
}

/*
** Record in pSet that attribute zKey changed.  bHidden is true if the
** change cannot be seen.  If the attribute was not already in the set
** and the output is verbose, print zDetail.
*/
void noteDiff(StrSet *pSet, const char *zKey, int bHidden, const char *zDetail) {
  char z[80];
  snprintf(z, sizeof(z), "%s%s", zKey, bHidden ? "~" : "");
  if ( setAdd(pSet, beStr(z)) && rtfVerbose ) {
    printf("    %s: %s\n", z, zDetail);
  }
}

static int invisibleColor(const char *key, id value, id attrs, id other) {
  if ( strcmp(key, "NSUnderlineColor") == 0 ) {
    id fg = msg1(id, attrs, "objectForKey:", id, NSForegroundColorAttributeName);
    if ( !fg ) fg = msg0(id, cls("NSColor"), "blackColor");
    return sameColor(value, fg) ||
           msg1(id, attrs, "objectForKey:", id, S("NSLink")) != 0 ||
           msg0(long, msg1(id, attrs, "objectForKey:", id, S("NSUnderline")),
                "integerValue") == 0;
  }
  return strcmp(key, "NSStrokeColor") == 0 &&
         !msg1(id, attrs, "objectForKey:", id, S("NSStrokeWidth")) &&
         !msg1(id, other, "objectForKey:", id, S("NSStrokeWidth"));
}

static int compareParagraph(id old, id newValue, const char *name, id text,
                            unsigned long index, StrSet *set) {
  if ( !text ) return 0;
  if ( old && newValue ) {
    if ( !msg1(BOOL, old, "isKindOfClass:", id, cls("NSParagraphStyle")) ) return 0;
  } else {
    if ( strcmp(name, "NSParagraphStyle") != 0 ) return 0;
    id fallback = msg0(id, cls("NSParagraphStyle"), "defaultParagraphStyle");
    if ( !old ) old = fallback;
    if ( !newValue ) newValue = fallback;
  }
  if ( !msg1(BOOL, old, "isEqual:", id, newValue) )
    paraDiff(old, newValue, isRtl(text, index), set);
  return 1;
}

static void compareKey(id key, id before, id after, id text, unsigned long index,
                       StrSet *set) {
  id old = msg1(id, before, "objectForKey:", id, key);
  id newValue = msg1(id, after, "objectForKey:", id, key);
  if ( msg1(BOOL, old, "isEqual:", id, newValue) ) return;
  if ( old && newValue && sameColor(old, newValue) ) return;
  const char *name = describe(key);
  if ( compareParagraph(old, newValue, name, text, index, set) ) return;
  int hidden = 0;
  if ( text && (!old || !newValue) ) {
    hidden = invisibleColor(name, old ? old : newValue, old ? before : after,
                            old ? after : before);
  }
  char detail[700];
  snprintf(detail, sizeof(detail), "%.300s -> %.300s", describe(old), describe(newValue));
  noteDiff(set, name, hidden, detail);
  if ( rtfVerbose && text && !hidden ) {
    printf("      at %lu, where the attributes were: %.150s\n", index,
           describe(msg0(id, before, "allKeys")));
    printf("      and are now: %.150s\n", describe(msg0(id, after, "allKeys")));
  }
}

/*
** Add to pSet the key of every entry that differs between dictionaries
** pA and pB.  Either may be nil.
**
** If pText is not NULL then pA and pB are the attributes of text at
** index i of pText before and after it was saved, and the differences
** are examined to see whether they are visible.  Otherwise pA and pB
** are document attributes and any difference counts.
*/
void dictDiff(id pA, id pB, id pText, unsigned long i, StrSet *pSet) {
  int k;
  for ( k = 0; k < 2; k++ ) {
    id pX = k ? pB : pA;
    id aKey = msg0(id, pX, "allKeys");
    unsigned long j, n = msg0(unsigned long, aKey, "count");
    for ( j = 0; j < n; j++ ) {
      id pKey = msg1(id, aKey, "objectAtIndex:", unsigned long, j);
      if ( k && msg1(id, pA, "objectForKey:", id, pKey) ) continue;
      compareKey(pKey, pA, pB, pText, i, pSet);
    }
  }
}

/*
** Add to pSet the name of every attribute that differs anywhere
** between attributed strings pA and pB.
*/
void attrDiff(id pA, id pB, StrSet *pSet) {
  unsigned long nA = msg0(unsigned long, pA, "length");
  unsigned long nB = msg0(unsigned long, pB, "length");
  unsigned long n = nA < nB ? nA : nB;
  unsigned long i = 0;
  while ( i < n ) {
    NSRange rA, rB;
    unsigned long iEndA, iEndB;
    id pDA = msg2(id, pA, "attributesAtIndex:effectiveRange:", unsigned long, i,
                  NSRange *, &rA);
    id pDB = msg2(id, pB, "attributesAtIndex:effectiveRange:", unsigned long, i,
                  NSRange *, &rB);
    if ( !msg1(BOOL, pDA, "isEqualToDictionary:", id, pDB) ) {
      dictDiff(pDA, pDB, pA, i, pSet);
    }
    iEndA = rA.location + rA.length;
    iEndB = rB.location + rB.length;
    i = iEndA < iEndB ? iEndA : iEndB;
  }
}
