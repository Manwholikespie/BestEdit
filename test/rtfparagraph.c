#include "rtfcompare.h"
#include <stdio.h>
#include <string.h>

/*
** Return true if arrays aA and aB of NSTextList or NSTextBlock objects
** describe the same lists or the same table cells.
*/
static int sameBlocks(id aA, id aB) {
  unsigned long n = msg0(unsigned long, aA, "count");
  unsigned long i;
  if ( n != msg0(unsigned long, aB, "count") ) return 0;
  for ( i = 0; i < n; i++ ) {
    id x = msg1(id, aA, "objectAtIndex:", unsigned long, i);
    id y = msg1(id, aB, "objectAtIndex:", unsigned long, i);
    if ( msg0(id, x, "class") != msg0(id, y, "class") ) return 0;
    if ( msg1(BOOL, x, "isKindOfClass:", id, cls("NSTextList")) ) {
      if ( !msg1(BOOL, msg0(id, x, "markerFormat"), "isEqual:", id,
                 msg0(id, y, "markerFormat")) )
        return 0;
      if ( msg0(long, x, "startingItemNumber") != msg0(long, y, "startingItemNumber") )
        return 0;
    } else if ( msg1(BOOL, x, "isKindOfClass:", id, cls("NSTextTableBlock")) ) {
      static const char *azProp[] = {"startingRow", "rowSpan", "startingColumn",
                                     "columnSpan"};
      int k;
      for ( k = 0; k < ArraySize(azProp); k++ ) {
        if ( msg0(long, x, azProp[k]) != msg0(long, y, azProp[k]) ) return 0;
      }
      if ( msg0(unsigned long, msg0(id, x, "table"), "numberOfColumns") !=
           msg0(unsigned long, msg0(id, y, "table"), "numberOfColumns") ) {
        return 0;
      }
    }
  }
  return 1;
}

/*
** Return true if arrays aA and aB of tab stops are the same except
** that natural alignment (4) has become left alignment (0).
*/
static int sameTabsButNatural(id aA, id aB) {
  unsigned long n = msg0(unsigned long, aA, "count");
  unsigned long i;
  if ( n != msg0(unsigned long, aB, "count") ) return 0;
  for ( i = 0; i < n; i++ ) {
    id x = msg1(id, aA, "objectAtIndex:", unsigned long, i);
    id y = msg1(id, aB, "objectAtIndex:", unsigned long, i);
    double d = msg0(double, x, "location") - msg0(double, y, "location");
    long eX = msg0(long, x, "alignment");
    long eY = msg0(long, y, "alignment");
    if ( d > 0.01 || d < -0.01 ) return 0;
    if ( eX != eY && !(eX == 4 && eY == 0) ) return 0;
  }
  return 1;
}

static void compareArray(id x, id y, const char *name, int rtl, StrSet *set) {
  char key[80], value[200];
  int hidden = 0;
  if ( x == y || msg1(BOOL, x, "isEqual:", id, y) ) return;
  if ( msg0(unsigned long, x, "count") == 0 && msg0(unsigned long, y, "count") == 0 )
    return;
  if ( strcmp(name, "tabStops") == 0 )
    hidden = !rtl && sameTabsButNatural(x, y);
  else if ( sameBlocks(x, y) )
    return;
  snprintf(key, sizeof(key), "para.%s", name);
  snprintf(value, sizeof(value), "%.90s -> %.90s", describe(x), describe(y));
  noteDiff(set, key, hidden, value);
}

static const struct {
  const char *zName;            /* Name of the property */
  char eType;                   /* d: double, f: float, l: long, @: id */
} properties[] = {
    {"alignment", 'l'},
    {"lineSpacing", 'd'},
    {"paragraphSpacing", 'd'},
    {"paragraphSpacingBefore", 'd'},
    {"headIndent", 'd'},
    {"tailIndent", 'd'},
    {"firstLineHeadIndent", 'd'},
    {"minimumLineHeight", 'd'},
    {"maximumLineHeight", 'd'},
    {"lineHeightMultiple", 'd'},
    {"lineBreakMode", 'l'},
    {"defaultTabInterval", 'd'},
    {"baseWritingDirection", 'l'},
    {"hyphenationFactor", 'f'},
    {"tighteningFactorForTruncation", 'f'},
    {"allowsDefaultTighteningForTruncation", 'b'},
    {"headerLevel", 'l'},
    {"tabStops", '@'},
    {"textBlocks", '@'},
    {"textLists", '@'},
};

/*
** pA and pB are paragraph styles that are not equal.  Add to pSet the
** name of each property on which they differ.  bRtl is true if the
** paragraph holds right-to-left text.
*/
void paraDiff(id pA, id pB, int bRtl, StrSet *pSet) {
  int i;
  for ( i = 0; i < ArraySize(properties); i++ ) {
    int bDiff = 0;
    int bHidden = 0;
    char zKey[80];
    char zVal[200];
    zVal[0] = 0;
    switch ( properties[i].eType ) {
    case 'd': {
      double x = msg0(double, pA, properties[i].zName);
      double y = msg0(double, pB, properties[i].zName);
      bDiff = x - y > 0.01 || y - x > 0.01;
      snprintf(zVal, sizeof(zVal), "%g -> %g", x, y);
      break;
    }
    case 'f': {
      float x = msg0(float, pA, properties[i].zName);
      float y = msg0(float, pB, properties[i].zName);
      bDiff = x - y > 0.001 || y - x > 0.001;
      bHidden = 1;
      snprintf(zVal, sizeof(zVal), "%g -> %g", x, y);
      break;
    }
    case 'b': {
      int x = msg0(BOOL, pA, properties[i].zName);
      int y = msg0(BOOL, pB, properties[i].zName);
      bDiff = x != y;
      bHidden = 1;
      snprintf(zVal, sizeof(zVal), "%d -> %d", x, y);
      break;
    }
    case 'l': {
      long x = msg0(long, pA, properties[i].zName);
      long y = msg0(long, pB, properties[i].zName);
      bDiff = x != y;
      if ( i == 0 ) bHidden = (x == 4 && y == 0 && !bRtl);
      snprintf(zVal, sizeof(zVal), "%ld -> %ld", x, y);
      break;
    }
    default:
      compareArray(msg0(id, pA, properties[i].zName), msg0(id, pB, properties[i].zName),
                   properties[i].zName, bRtl, pSet);
      continue;
    }
    if ( bDiff ) {
      snprintf(zKey, sizeof(zKey), "para.%s", properties[i].zName);
      noteDiff(pSet, zKey, bHidden, zVal);
    }
  }
}
