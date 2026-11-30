#include "chart.h"
#include <stdlib.h>

/*
** The instance variable of BeChartView that holds the Chart pointer.
*/
static Ivar chartIvar;
#define chartOf(pView) (*(Chart **)((char *)(pView) + ivar_getOffset(chartIvar)))

/*
** Return the value of the i-th bar of chart p.  The words chart shows
** net words written.  A day on which more was deleted than was written
** has no bar, since a bar cannot have a negative height.
*/
static double chartValue(const Chart *p, int i) {
  const StatsBucket *pB = &p->pReport->a[i];
  if ( p->eUnit == CHART_TIME ) return (double)pB->nSec;
  return pB->nWord > 0 ? (double)pB->nWord : 0.0;
}

/*
** Return a round number, no less than rMax, for the top of the value
** axis.  Half of the result is also a round number, so that a grid
** line can be drawn there.
*/
static double chartTop(double rMax, int eUnit) {
  static const double aTime[] = {60,    120,   240,   600,   1200,  1800,
                                 2400,  3600,  7200,  10800, 14400, 21600,
                                 28800, 36000, 43200, 57600, 72000};
  double r;                       /* A power of ten */
  int i;                          /* Loop counter */

  if ( eUnit == CHART_TIME ) {
    for ( i = 0; i < ArraySize(aTime); i++ ) {
      if ( rMax <= aTime[i] ) return aTime[i];
    }
    r = 36000.0;                  /* Ten hours */
  } else {
    r = 10.0;
  }
  for ( ;; ) {
    if ( rMax <= r ) return r;
    if ( rMax <= r * 2.0 ) return r * 2.0;
    if ( rMax <= r * 4.0 ) return r * 4.0;
    r *= 10.0;
  }
}

/*
** Fill a bar that stands on the baseline and has a rounded top.
*/
static void chartBar(CGContextRef c, double x, double y, double w, double h) {
  double r = w / 2.0 < 4.0 ? w / 2.0 : 4.0;      /* Corner radius */
  if ( r > h ) r = h;
  CGContextBeginPath(c);
  CGContextMoveToPoint(c, x, y);
  CGContextAddLineToPoint(c, x, y + h - r);
  CGContextAddArcToPoint(c, x, y + h, x + r, y + h, r);
  CGContextAddLineToPoint(c, x + w - r, y + h);
  CGContextAddArcToPoint(c, x + w, y + h, x + w, y + h - r, r);
  CGContextAddLineToPoint(c, x + w, y);
  CGContextClosePath(c);
  CGContextFillPath(c);
}

/*
** Stroke a horizontal line one point thick from x0 to x1 at height y
** in the system color named zColor.  The line is dashed if bDash.
*/
static void chartLine(CGContextRef c, double x0, double x1, double y, const char *zColor,
                      int bDash) {
  static const CGFloat aDash[2] = {2.0, 3.0};
  CGContextSetStrokeColorWithColor(c, msg0(CGColorRef, beColor(zColor), "CGColor"));
  CGContextSetLineWidth(c, 1.0);
  CGContextSetLineDash(c, 0.0, aDash, bDash ? 2 : 0);
  CGContextBeginPath(c);
  CGContextMoveToPoint(c, x0, y);
  CGContextAddLineToPoint(c, x1, y);
  CGContextStrokePath(c);
  CGContextSetLineDash(c, 0.0, 0, 0);
}

static void drawBars(CGContextRef c, const Chart *p, double rSlot, double h,
                     double rTop) {
  double rBar;
  int i;
  /* The bars.  If the mouse is over one, the others fade. */
  rBar = rSlot * 0.62;
  if ( rBar > 28.0 ) rBar = 28.0;
  if ( rBar > rSlot - 2.0 ) rBar = rSlot - 2.0;
  CGContextSetFillColorWithColor(
      c, msg0(CGColorRef, beColor("controlAccentColor"), "CGColor"));
  for ( i = 0; i < p->pReport->nBucket; i++ ) {
    double r = chartValue(p, i);
    double rHeight = h * r / rTop;
    if ( r <= 0.0 ) continue;
    if ( rHeight < 2.0 ) rHeight = 2.0;
    CGContextSetAlpha(c, p->iHover >= 0 && p->iHover != i ? 0.3 : 1.0);
    chartBar(c, rSlot * (i + 0.5) - rBar / 2.0, CHART_BOTTOM, rBar, rHeight);
  }
  CGContextSetAlpha(c, 1.0);
}

static void drawBarLabels(const StatsReport *pRep, double w, double rSlot, id pAxisAttr) {
  double xPrev;
  int i;
  /* Labels under the bars.  Work from right to left so that the most
  ** recent bar always gets a label, and skip any label that would run
  ** into the one before. */
  xPrev = w + 100.0;
  for ( i = pRep->nBucket - 1; i >= 0; i-- ) {
    const char *z = pRep->a[i].zLabel;
    double xMid = rSlot * (i + 0.5);
    NSSize sz = msg1(NSSize, beStr(z), "sizeWithAttributes:", id, pAxisAttr);
    if ( xMid + sz.width / 2.0 > w ) xMid = w - sz.width / 2.0;
    if ( xMid + sz.width / 2.0 > xPrev - 12.0 ) continue;
    if ( xMid - sz.width / 2.0 < 0.0 ) continue;
    chartText(z, xMid, 3.0, NSTextAlignmentCenter, pAxisAttr);
    xPrev = xMid - sz.width / 2.0;
  }
}

static void drawGrid(CGContextRef c, int unit, double w, double h, double rTop,
                     double yAvg, id pAxisAttr) {
  int i;
  char zBuf[40];
  /* Grid lines at the half-way point and at the top, labeled in the
  ** gutter.  A label that would collide with "avg" is left out. */
  for ( i = 1; i <= 2; i++ ) {
    double y = CHART_BOTTOM + h * i / 2.0;
    chartLine(c, 0.0, w, y + 0.5, "separatorColor", 1);
    if ( y - yAvg < 12.0 && yAvg - y < 12.0 ) continue;
    chartText(chartFormat(unit, (i64)(rTop * i / 2.0), zBuf), w + 8.0, y - 6.0,
              NSTextAlignmentLeft, pAxisAttr);
  }
}

/*
** Implementation of -[BeChartView drawRect:].
*/
static void chartDraw(id self, SEL NotUsed, NSRect NotUsed2) {
  Chart *p = chartOf(self);
  const StatsReport *pRep = p->pReport;
  NSRect b = msgRect(self, "bounds");
  CGContextRef c;                 /* The drawing context */
  id pAxisAttr;                   /* Text attributes of axis labels */
  id pAvgAttr;                    /* Text attributes of the "avg" label */
  double x0 = 0.0;                /* Left edge of the plot */
  double y0 = CHART_BOTTOM;       /* Bottom edge of the plot */
  double w = b.size.width - CHART_GUTTER;
  double h = b.size.height - CHART_HEAD - CHART_BOTTOM;
  double rSlot = w / pRep->nBucket; /* Width allotted to each bar */
  double rMax = 0.0;              /* Largest value */
  double rSum = 0.0;              /* Sum of the values */
  double rTop;                    /* Value at the top of the axis */
  double yAvg = -100.0;           /* Height of the average line */
  int nBar = 0;                   /* Number of bars that are not zero */
  int i;                          /* Loop counter */

  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(NotUsed2);
  c = msg0(CGContextRef, msg0(id, cls("NSGraphicsContext"), "currentContext"),
           "CGContext");
  pAxisAttr = chartAttr(beFont(10.0, NSFontWeightRegular, 1), "tertiaryLabelColor");
  pAvgAttr = chartAttr(beFont(10.0, NSFontWeightMedium, 1), "controlAccentColor");
  chartHeader(p, b);

  for ( i = 0; i < pRep->nBucket; i++ ) {
    double r = chartValue(p, i);
    if ( r > rMax ) rMax = r;
    if ( r > 0.0 ) {
      rSum += r;
      nBar++;
    }
  }
  if ( rMax <= 0.0 ) {
    /* Nothing to chart.  Say what will make something appear. */
    chartLine(c, x0, x0 + w, y0 + 0.5, "separatorColor", 0);
    chartText(p->eUnit == CHART_TIME ? "Time appears here once the timer has run."
                                     : "Words appear here as you write.",
              x0 + w / 2.0, y0 + h / 2.0 - 8.0, NSTextAlignmentCenter,
              chartAttr(beFont(12.0, NSFontWeightRegular, 0), "tertiaryLabelColor"));
    return;
  }
  rTop = chartTop(rMax, p->eUnit);

  /* A dashed line marks the average of the days that have a bar.  It
  ** is labeled in the gutter. */
  if ( nBar >= 2 ) {
    yAvg = y0 + h * (rSum / nBar) / rTop;
  }

  drawGrid(c, p->eUnit, w, h, rTop, yAvg, pAxisAttr);
  drawBars(c, p, rSlot, h, rTop);

  /* The baseline and the average, drawn over the bars */
  chartLine(c, x0, x0 + w, y0 + 0.5, "separatorColor", 0);
  if ( yAvg > 0.0 ) {
    chartLine(c, x0, x0 + w, yAvg + 0.5, "controlAccentColor", 1);
    chartText("avg", x0 + w + 8.0, yAvg - 6.0, NSTextAlignmentLeft, pAvgAttr);
  }

  drawBarLabels(pRep, w, rSlot, pAxisAttr);
}

/*
** The mouse is at point pt, in the coordinates of chart view pView.
** Work out which bar it is over, if any, and redraw if that changed.
*/
static void chartHoverAt(id pView, NSPoint pt) {
  Chart *p = chartOf(pView);
  NSRect b = msgRect(pView, "bounds");
  double w = b.size.width - CHART_GUTTER;
  double yTop = b.size.height - CHART_HEAD + 6.0;
  int iHover = -1;                /* The bar under the mouse */

  if ( pt.x >= 0.0 && pt.x < w && pt.y >= 0.0 && pt.y < yTop ) {
    iHover = (int)(pt.x * p->pReport->nBucket / w);
    if ( iHover >= p->pReport->nBucket ) iHover = p->pReport->nBucket - 1;
  }
  if ( iHover != p->iHover ) {
    p->iHover = iHover;
    msg1(void, pView, "setNeedsDisplay:", BOOL, YES);
  }
}

/*
** Implementation of -[BeChartView mouseMoved:].
*/
static void chartMouseMoved(id self, SEL NotUsed, id pEvent) {
  NSPoint pt = msg0(NSPoint, pEvent, "locationInWindow");
  UNUSED_PARAMETER(NotUsed);
  pt = msg2(NSPoint, self, "convertPoint:fromView:", NSPoint, pt, id, (id)0);
  chartHoverAt(self, pt);
}

/*
** Implementation of -[BeChartView mouseExited:].
*/
static void chartMouseExited(id self, SEL NotUsed, id pEvent) {
  NSPoint pt;
  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(pEvent);
  pt.x = -1.0;
  pt.y = -1.0;
  chartHoverAt(self, pt);
}

/*
** Implementation of -[BeChartView dealloc].
*/
static void chartDealloc(id self, SEL cmd) {
  struct objc_super sSuper;       /* For sending a message to super */
  free(chartOf(self));
  chartOf(self) = 0;
  sSuper.receiver = self;
  sSuper.super_class = objc_getClass("NSView");
  ((void (*)(struct objc_super *, SEL))objc_msgSendSuper)(&sSuper, cmd);
}

/*
** Create a chart view with frame r that displays the current report in
** units of eUnit.  The view asks to be told when the mouse moves over
** it.  The caller owns the result.
*/
id chartNew(NSRect r, int eUnit, const StatsReport *report) {
  id pView;                       /* The new view */
  id pArea;                       /* Its mouse tracking area */
  Chart *p;                       /* Its chart */

  p = calloc(1, sizeof(*p));
  if ( p == 0 ) return 0;
  p->eUnit = eUnit;
  p->iHover = -1;
  p->pReport = report;
  pView = msg0(id, cls("BeChartView"), "alloc");
  pView = msg1(id, pView, "initWithFrame:", NSRect, r);
  if ( pView == 0 ) {
    free(p);
    return 0;
  }
  chartOf(pView) = p;
  pArea = msg0(id, cls("NSTrackingArea"), "alloc");
  pArea = msg4(id, pArea, "initWithRect:options:owner:userInfo:", NSRect, CGRectZero,
               unsigned long,
               NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                   NSTrackingActiveAlways | NSTrackingInVisibleRect,
               id, pView, id, (id)0);
  msg1(void, pView, "addTrackingArea:", id, pArea);
  msg0(void, pArea, "release");
  return pView;
}

Chart *chartState(id view) { return chartOf(view); }

void chartRegister(void) {
  Class pClass;
  pClass = objc_allocateClassPair(objc_getClass("NSView"), "BeChartView", 0);
  class_addIvar(pClass, "pChart", sizeof(Chart *), 3, "^v");
  class_addMethod(pClass, sel_registerName("drawRect:"), (IMP)chartDraw, "v@:" BE_RECT);
  class_addMethod(pClass, sel_registerName("mouseMoved:"), (IMP)chartMouseMoved, "v@:@");
  class_addMethod(pClass, sel_registerName("mouseExited:"), (IMP)chartMouseExited,
                  "v@:@");
  class_addMethod(pClass, sel_registerName("dealloc"), (IMP)chartDealloc, "v@:");
  objc_registerClassPair(pClass);
  chartIvar = class_getInstanceVariable(pClass, "pChart");
}
