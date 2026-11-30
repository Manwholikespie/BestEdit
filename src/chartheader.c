#include "chart.h"
#include <stdio.h>

/*
** UTF-8 for a proper minus sign and for arrows.
*/
#define MINUS    "\xe2\x88\x92"
#define ARROW_UP "\xe2\x86\x91"
#define ARROW_DN "\xe2\x86\x93"

/*
** Render n, a count of words or of seconds according to eUnit, as
** text.  A negative count of words gets a proper minus sign.
*/
char *chartFormat(int eUnit, i64 n, char *zBuf) {
  char zNum[32];
  if ( eUnit == CHART_TIME ) return beFmtDuration(n, zBuf);
  if ( n < 0 ) {
    snprintf(zBuf, 40, MINUS "%s", beFmtInt(-n, zNum));
    return zBuf;
  }
  return beFmtInt(n, zBuf);
}

/*
** Return the font for the large number at the top of a panel: the
** system font in its rounded design, which is what the system itself
** uses for the numbers in its own charts.
*/
static id chartBigFont(void) {
  id pFont = beFont(30.0, NSFontWeightSemibold, 0);
  id pDesc = msg1(id, msg0(id, pFont, "fontDescriptor"), "fontDescriptorWithDesign:", id,
                  NSFontDescriptorSystemDesignRounded);
  id pRound =
      pDesc ? msg2(id, cls("NSFont"), "fontWithDescriptor:size:", id, pDesc, double, 30.0)
            : (id)0;
  return pRound ? pRound : pFont;
}

/*
** Return a dictionary of text attributes: font pFont in the system
** color named zColor.
*/
id chartAttr(id pFont, const char *zColor) {
  return beDict(NSFontAttributeName, pFont, NSForegroundColorAttributeName,
                beColor(zColor));
}

/*
** Draw string z using attributes pAttr.  The text is positioned
** relative to point (x,y) according to eAlign.  Return the width of
** the text.
*/
double chartText(const char *z, double x, double y, int eAlign, id pAttr) {
  id zStr = beStr(z);
  NSSize sz = msg1(NSSize, zStr, "sizeWithAttributes:", id, pAttr);
  NSPoint pt;
  if ( eAlign == NSTextAlignmentCenter ) x -= sz.width / 2.0;
  if ( eAlign == NSTextAlignmentRight ) x -= sz.width;
  pt.x = x;
  pt.y = y;
  msg2(void, zStr, "drawAtPoint:withAttributes:", NSPoint, pt, id, pAttr);
  return sz.width;
}

/*
** Write into zBuf a phrase that compares nNow, the total for the
** current period, against nPrev, the total for the period before.
** Ex: "(up arrow) 12% from last week".  The result is an empty string
** if there is nothing to compare against.
*/
static void chartCompare(i64 nNow, i64 nPrev, int ePeriod, char *zBuf, int nBuf) {
  static const char *azSince[] = {"last week", "the 30 days before",
                                  "the 12 months before"};
  char zPct[32];                  /* The percentage */
  i64 nPct;                       /* Change, in percent */

  zBuf[0] = 0;
  if ( nPrev <= 0 || nNow < 0 ) return;
  nPct = ((nNow - nPrev) * 100 + (nNow >= nPrev ? nPrev / 2 : -(nPrev / 2))) / nPrev;
  if ( nPct == 0 ) {
    snprintf(zBuf, nBuf, "Same as %s", azSince[ePeriod]);
  } else {
    snprintf(zBuf, nBuf, "%s %s%% from %s", nPct > 0 ? ARROW_UP : ARROW_DN,
             beFmtInt(nPct > 0 ? nPct : -nPct, zPct), azSince[ePeriod]);
  }
}

/*
** Draw the text at the top of the panel of chart p: a caption, a large
** number, a comparison with the previous period, and a sentence about
** the average day.  b is the bounds of the panel.
**
** If the mouse is over a bar, the caption is the date of that bar, the
** number is its value, and the rest is omitted.
*/
void chartHeader(Chart *p, NSRect b) {
  const StatsReport *pRep = p->pReport;
  id pBig = chartBigFont();       /* Font of the large number */
  id pUnit = beFont(15.0, NSFontWeightMedium, 0);
  id pSmall = beFont(12.0, NSFontWeightRegular, 1);
  double yTop = b.size.height;    /* Top of the panel */
  double yBig = yTop - 58.0;      /* Where the large number goes */
  double x;                       /* Right edge of the large number */
  i64 n;                          /* The number to show */
  const char *zCaption;           /* The caption */
  char zNum[40];                  /* The number as text */
  char zLine[160];                /* A line of small text */
  char zAvg[40];                  /* An average as text */

  if ( p->iHover >= 0 ) {
    const StatsBucket *pB = &pRep->a[p->iHover];
    zCaption = pB->zLong;
    n = p->eUnit == CHART_TIME ? pB->nSec : pB->nWord;
  } else {
    zCaption = p->eUnit == CHART_TIME ? "Time writing" : "Words written";
    n = p->eUnit == CHART_TIME ? pRep->nSec : pRep->nWord;
  }
  chartText(zCaption, 0.0, yTop - 18.0, NSTextAlignmentLeft,
            chartAttr(beFont(13.0, NSFontWeightMedium, 0), "secondaryLabelColor"));
  x = chartText(chartFormat(p->eUnit, n, zNum), 0.0, yBig, NSTextAlignmentLeft,
                chartAttr(pBig, "labelColor"));
  if ( p->eUnit == CHART_WORDS ) {
    /* The unit follows the number in smaller type on the same baseline */
    double rDrop = msg0(double, pUnit, "descender") - msg0(double, pBig, "descender");
    chartText(n == 1 ? "word" : "words", x + 6.0, yBig + rDrop, NSTextAlignmentLeft,
              chartAttr(pUnit, "secondaryLabelColor"));
  }
  if ( p->iHover >= 0 ) return;

  if ( p->eUnit == CHART_TIME ) {
    chartCompare(pRep->nSec, pRep->nPrevSec, pRep->ePeriod, zLine, sizeof(zLine));
  } else {
    chartCompare(pRep->nWord, pRep->nPrevWord, pRep->ePeriod, zLine, sizeof(zLine));
  }
  chartText(zLine, b.size.width, yBig + 8.0, NSTextAlignmentRight,
            chartAttr(pSmall, "secondaryLabelColor"));

  zLine[0] = 0;
  if ( pRep->nActive > 0 && p->eUnit == CHART_WORDS ) {
    if ( pRep->nWord > 0 ) {
      beFmtInt((pRep->nWord + pRep->nActive / 2) / pRep->nActive, zAvg);
      snprintf(zLine, sizeof(zLine), "You wrote on %d of %d days, averaging %s words.",
               pRep->nActive, pRep->nDay, zAvg);
    } else {
      snprintf(zLine, sizeof(zLine), "You wrote on %d of %d days.", pRep->nActive,
               pRep->nDay);
    }
  } else if ( pRep->nActive > 0 && pRep->nSec > 0 ) {
    snprintf(zLine, sizeof(zLine), "About %s on each day you wrote.",
             beFmtDuration(pRep->nSec / pRep->nActive, zAvg));
  }
  chartText(zLine, 0.0, yBig - 20.0, NSTextAlignmentLeft,
            chartAttr(pSmall, "secondaryLabelColor"));
}
