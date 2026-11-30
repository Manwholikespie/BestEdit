/*
** 2026 November 11
**
** This file implements the statistics window.
**
** The window shows how much was written, and how much time was spent
** writing, over the past week, month, or year.  The period is chosen
** with a control in the toolbar.  Below the toolbar are two panels, one
** for words and one for time.  Words and time get separate panels
** because they are measured in different units and so cannot share an
** axis.  Each panel shows:
**
**    *  The total for the period.
**    *  How that compares with the period before.
**    *  A sentence about the average day.
**    *  A bar chart with one bar per day, or per month for a year.
**
** While the mouse is over a bar, the other bars fade and the total
** gives way to the value and the date of that one bar.
**
** Each panel is an instance of BeChartView, a subclass of NSView that
** is created in chart.c at run time, and each panel draws all of its own
** content.  The only instance variable of BeChartView is a pointer to
** a Chart structure.  Shapes are drawn with CoreGraphics, which is a C
** API.
**
** The toolbar needs a delegate, and the period control needs a target.
** Both are the single instance of BeStatsController, another class
** created here.
*/
#include "chart.h"

/*
** The size of the content of the window and the layout of its parts.
*/
#define SW_WIDTH  600.0     /* Width of the content */
#define SW_MARGIN 28.0      /* Space to the left and right */
#define SW_PANEL  250.0     /* Height of each panel */
#define SW_GAP    30.0      /* Space between the panels */
#define SW_TOP    14.0      /* Space above the first panel */
#define SW_BOTTOM 22.0      /* Space below the second panel */
#define SW_HEIGHT (2 * SW_PANEL + SW_GAP + SW_TOP + SW_BOTTOM)

/*
** The name under which the selected period is saved in the user
** defaults, and the identifier of the period control in the toolbar.
*/
#define SW_PERIOD_KEY  CFSTR("StatsPeriod")
#define SW_PERIOD_ITEM S("BePeriod")

/*
** All global state of this module.
*/
static struct StatsWin {
  id pWin;                        /* The window, or NULL if never shown */
  id pCtrl;                       /* The BeStatsController */
  id pPeriod;                     /* The Week/Month/Year control */
  id aChart[2];                   /* The two panels */
  int ePeriod;                    /* The period currently selected */
  StatsReport report;             /* The report currently displayed */
} sw;

/*
** Implementation of -[BeStatsController statsPeriod:], the action of
** the Week/Month/Year control.
*/
static void ctrlPeriod(id self, SEL NotUsed, id pSender) {
  UNUSED_PARAMETER(self);
  UNUSED_PARAMETER(NotUsed);
  beStatsWinSetPeriod((int)msg0(long, pSender, "selectedSegment"));
}

/*
** Implementation of -[BeStatsController windowDidBecomeKey:].  Bring
** the statistics up to date whenever the window comes to the front.
*/
static void ctrlDidBecomeKey(id self, SEL NotUsed, id pNote) {
  UNUSED_PARAMETER(self);
  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(pNote);
  beStatsWinRefresh();
}

/*
** Implementation of the three methods of the toolbar delegate.  The
** toolbar holds a single item, which is the period control.
*/
static id ctrlToolbarItem(id self, SEL NotUsed, id pToolbar, id zIdent, BOOL bInsert) {
  id pItem;
  UNUSED_PARAMETER(self);
  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(pToolbar);
  UNUSED_PARAMETER(bInsert);
  pItem = msg0(id, cls("NSToolbarItem"), "alloc");
  pItem = msg1(id, pItem, "initWithItemIdentifier:", id, zIdent);
  msg1(void, pItem, "setView:", id, sw.pPeriod);
  msg1(void, pItem, "setLabel:", id, S("Period"));
  return msg0(id, pItem, "autorelease");
}
static id ctrlToolbarIdents(id self, SEL NotUsed, id pToolbar) {
  UNUSED_PARAMETER(self);
  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(pToolbar);
  return msg1(id, cls("NSArray"), "arrayWithObject:", id, SW_PERIOD_ITEM);
}

/*
** Create the BeChartView and BeStatsController classes.
*/
void beStatsWinRegister(void) {
  Class pClass;                   /* The new class */

  chartRegister();

  pClass = objc_allocateClassPair(objc_getClass("NSObject"), "BeStatsController", 0);
  class_addMethod(pClass, sel_registerName("statsPeriod:"), (IMP)ctrlPeriod, "v@:@");
  class_addMethod(pClass, sel_registerName("windowDidBecomeKey:"), (IMP)ctrlDidBecomeKey,
                  "v@:@");
  class_addMethod(pClass,
                  sel_registerName("toolbar:itemForItemIdentifier:"
                                   "willBeInsertedIntoToolbar:"),
                  (IMP)ctrlToolbarItem, "@@:@@" BE_BOOL);
  class_addMethod(pClass, sel_registerName("toolbarDefaultItemIdentifiers:"),
                  (IMP)ctrlToolbarIdents, "@@:@");
  class_addMethod(pClass, sel_registerName("toolbarAllowedItemIdentifiers:"),
                  (IMP)ctrlToolbarIdents, "@@:@");
  objc_registerClassPair(pClass);
}

/*
** Create the Week/Month/Year control and select the period that was
** showing the last time the window was used.
*/
static void statsWinBuildPeriod(void) {
  id aTitle[3];                   /* Titles of the segments */
  CFPropertyListRef pSaved;       /* The saved period */
  int i;                          /* Loop counter */

  pSaved = CFPreferencesCopyAppValue(SW_PERIOD_KEY, kCFPreferencesCurrentApplication);
  if ( pSaved ) {
    if ( CFGetTypeID(pSaved) == CFNumberGetTypeID() ) {
      CFNumberGetValue((CFNumberRef)pSaved, kCFNumberIntType, &sw.ePeriod);
    }
    CFRelease(pSaved);
  }
  if ( sw.ePeriod < BE_WEEK || sw.ePeriod > BE_YEAR ) sw.ePeriod = BE_WEEK;
  aTitle[0] = S("Week");
  aTitle[1] = S("Month");
  aTitle[2] = S("Year");
  sw.pPeriod = msg4(
      id, cls("NSSegmentedControl"),
      "segmentedControlWithLabels:trackingMode:target:action:", id,
      msg2(id, cls("NSArray"), "arrayWithObjects:count:", id *, aTitle, unsigned long, 3),
      unsigned long, 0, id, sw.pCtrl, SEL, sel_registerName("statsPeriod:"));
  msg0(id, sw.pPeriod, "retain");
  for ( i = 0; i < 3; i++ ) {
    msg2(void, sw.pPeriod, "setWidth:forSegment:", double, 72.0, long, i);
  }
  msg1(void, sw.pPeriod, "setSelectedSegment:", long, sw.ePeriod);
}

/*
** Build the statistics window.
*/
static void statsWinBuild(void) {
  id pRoot;                       /* The content view of the window */
  id pBar;                        /* The toolbar */
  int i;                          /* Loop counter */

  sw.pCtrl = beNew("BeStatsController");
  statsWinBuildPeriod();

  sw.pWin = msg0(id, cls("NSWindow"), "alloc");
  sw.pWin = msg4(id, sw.pWin, "initWithContentRect:styleMask:backing:defer:", NSRect,
                 CGRectMake(0.0, 0.0, SW_WIDTH, SW_HEIGHT), unsigned long,
                 NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                     NSWindowStyleMaskMiniaturizable,
                 unsigned long, NSBackingStoreBuffered, BOOL, YES);
  msg1(void, sw.pWin, "setReleasedWhenClosed:", BOOL, NO);
  msg1(void, sw.pWin, "setTitle:", id, S("Writing Statistics"));
  msg1(void, sw.pWin, "setDelegate:", id, sw.pCtrl);

  /* The period control sits in the middle of the toolbar, where the
  ** title of the window would otherwise be. */
  pBar = msg0(id, cls("NSToolbar"), "alloc");
  pBar = msg1(id, pBar, "initWithIdentifier:", id, S("BeStatistics"));
  msg1(void, pBar, "setDelegate:", id, sw.pCtrl);
  msg1(void, pBar, "setDisplayMode:", unsigned long, NSToolbarDisplayModeIconOnly);
  msg1(void, pBar, "setAllowsUserCustomization:", BOOL, NO);
  if ( msg1(BOOL, pBar, "respondsToSelector:", SEL,
            sel_registerName("setCenteredItemIdentifiers:")) ) {
    msg1(void, pBar, "setCenteredItemIdentifiers:", id,
         msg1(id, cls("NSSet"), "setWithObject:", id, SW_PERIOD_ITEM));
  } else {
    msg1(void, pBar, "setCenteredItemIdentifier:", id, SW_PERIOD_ITEM);
  }
  msg1(void, sw.pWin, "setTitleVisibility:", long, NSWindowTitleHidden);
  msg1(void, sw.pWin, "setToolbarStyle:", long, NSWindowToolbarStyleUnified);
  msg1(void, sw.pWin, "setToolbar:", id, pBar);
  msg0(void, pBar, "release");

  /* Adding a toolbar changes how much of the window is left for the
  ** content, so set the size of the content again. */
  msg1(void, sw.pWin, "setContentSize:", NSSize, CGSizeMake(SW_WIDTH, SW_HEIGHT));
  msg0(void, sw.pWin, "center");
  msg1(BOOL, sw.pWin, "setFrameAutosaveName:", id, S("BeStatsWindow"));

  /* The two panels: words above, time below */
  pRoot = msg0(id, sw.pWin, "contentView");
  for ( i = 0; i < 2; i++ ) {
    NSRect r = CGRectMake(SW_MARGIN, SW_BOTTOM + (1 - i) * (SW_PANEL + SW_GAP),
                          SW_WIDTH - 2.0 * SW_MARGIN, SW_PANEL);
    sw.aChart[i] = chartNew(r, i == 0 ? CHART_WORDS : CHART_TIME, &sw.report);
    msg1(void, pRoot, "addSubview:", id, sw.aChart[i]);
    msg0(void, sw.aChart[i], "release");
  }
}

/*
** Reload the statistics from the database and redisplay them.  This is
** a no-op if the statistics window is not on screen.
*/
void beStatsWinRefresh(void) {
  int i;                          /* Loop counter */
  if ( sw.pWin == 0 || !msg0(BOOL, sw.pWin, "isVisible") ) return;
  beStatsReport(sw.ePeriod, &sw.report);
  for ( i = 0; i < 2; i++ ) {
    Chart *p = chartState(sw.aChart[i]);
    if ( p->iHover >= sw.report.nBucket ) p->iHover = -1;
    msg1(void, sw.aChart[i], "setNeedsDisplay:", BOOL, YES);
  }
}

/*
** Change the period that the statistics window displays to ePeriod,
** which must be one of BE_WEEK, BE_MONTH, or BE_YEAR.  The choice is
** remembered for next time.
*/
void beStatsWinSetPeriod(int ePeriod) {
  CFNumberRef pNum;               /* The period as a CFNumber */
  int i;                          /* Loop counter */

  if ( ePeriod < BE_WEEK || ePeriod > BE_YEAR ) return;
  sw.ePeriod = ePeriod;
  msg1(void, sw.pPeriod, "setSelectedSegment:", long, ePeriod);
  for ( i = 0; i < 2; i++ ) {
    if ( sw.aChart[i] ) chartState(sw.aChart[i])->iHover = -1;
  }
  pNum = CFNumberCreate(0, kCFNumberIntType, &ePeriod);
  if ( pNum ) {
    CFPreferencesSetAppValue(SW_PERIOD_KEY, pNum, kCFPreferencesCurrentApplication);
    CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
    CFRelease(pNum);
  }
  beStatsWinRefresh();
}

/*
** Show the statistics window, creating it first if this is the first
** time it has been shown.
*/
void beStatsWinShow(void) {
  if ( sw.pWin == 0 ) statsWinBuild();
  msg1(void, sw.pWin, "makeKeyAndOrderFront:", id, (id)0);
  beStatsWinRefresh();
}

/*
** Test interfaces: return the statistics window, and act as if the
** mouse were over bar iBar of panel iChart.
*/
#ifdef BE_TEST
void *beTestStatsWindow(void) { return sw.pWin; }
void beTestStatsHover(int iChart, int iBar) {
  chartState(sw.aChart[iChart])->iHover = iBar;
  msg1(void, sw.aChart[iChart], "setNeedsDisplay:", BOOL, YES);
}
#endif
