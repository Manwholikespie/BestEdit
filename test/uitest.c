/*
** 2026 November 11
**
** A test of the user interface of BestEdit.
**
** This file is compiled only into the test build of the application
** ("make uitest").  If the environment variable BESTEDIT_UITEST names a
** directory, then shortly after launch the application starts to drive
** itself: it types into the untitled document, checks the word count
** and the statistics, saves and reopens the document, opens the
** statistics window, and so forth.  A picture of each window is written
** into the directory as a PNG file, and one line is printed for each
** check.  The exit code is zero if every check passes.  Setting
** BESTEDIT_APPEARANCE to "light" or "dark" forces that appearance.
**
** The steps are run from a timer, a fraction of a second apart, so
** that the event loop gets to run between one step and the next just
** as it would if a person were at the keyboard.
*/
#include "uieditor.h"
#include "bestedit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *zOutDir = 0;   /* Directory that receives the output */
static int iStep = 0;             /* The next step to run */
static int nErr = 0;              /* Number of checks that failed */
/*
** Record the result of one check.
*/
void uiCheck(int bOk, const char *zWhat) {
  printf("%s: %s\n", bOk ? "ok" : "FAILED", zWhat);
  if ( !bOk ) nErr++;
  fflush(stdout);
}

/*
** Return an NSURL for file zName in the output directory.
*/
id uiOutUrl(const char *zName) {
  char zPath[1200];
  snprintf(zPath, sizeof(zPath), "%s/%s", zOutDir, zName);
  return msg1(id, cls("NSURL"), "fileURLWithPath:", id, beStr(zPath));
}

/*
** Write a picture of window pWin, title bar included, to file zName in
** the output directory.
*/
void uiSnapshot(id pWin, const char *zName) {
  id pView = msg0(id, msg0(id, pWin, "contentView"), "superview");
  NSRect b = msgRect(pView, "bounds");
  id pRep = msg1(id, pView, "bitmapImageRepForCachingDisplayInRect:", NSRect, b);
  id pData;
  msg2(void, pView, "cacheDisplayInRect:toBitmapImageRep:", NSRect, b, id, pRep);
  pData = msg2(id, pRep, "representationUsingType:properties:", unsigned long,
               NSBitmapImageFileTypePNG, id, msg0(id, cls("NSDictionary"), "dictionary"));
  uiCheck(msg2(BOOL, pData, "writeToURL:atomically:", id, uiOutUrl(zName), BOOL, YES),
          zName);
}

static void checkAboutPanel(void) {
  id pApp = msg0(id, cls("NSApplication"), "sharedApplication");
  /* The About panel is the only panel that is open */
  id aWin = msg0(id, pApp, "windows");
  id pAbout = 0;
  unsigned long i, n = msg0(unsigned long, aWin, "count");
  for ( i = 0; i < n; i++ ) {
    id pWin = msg1(id, aWin, "objectAtIndex:", unsigned long, i);
    if ( msg0(BOOL, pWin, "isVisible") &&
         msg1(BOOL, pWin, "isKindOfClass:", id, cls("NSPanel")) ) {
      pAbout = pWin;
    }
  }
  uiCheck(pAbout != 0, "About panel opens");
  if ( pAbout ) {
    uiSnapshot(pAbout, "about.png");
    msg0(void, pAbout, "close");
  }
}

static void checkTimer(void) {
  StatsReport rep;
  /* By now the timer has run for a few seconds.  Pausing it writes
      ** the time to the database. */
  uiCheck(beTimerIsRunning(), "timer still running");
  uiCheck(beTimerSession() >= 2, "session time accumulates");
  beTimerToggle();
  uiCheck(!beTimerIsRunning(), "timer pauses");
  beStatsReport(BE_WEEK, &rep);
  uiCheck(rep.a[6].nSec >= 2 && rep.a[6].nSec <= 30, "time recorded");
  beTimerReset();
  uiCheck(beTimerSession() == 0, "timer resets");
}

static void finishTest(CFRunLoopTimerRef pTimer) {
  /* Close everything without saving and quit */
  id aDoc =
      msg0(id,
           msg0(id, msg0(id, cls("NSDocumentController"), "sharedDocumentController"),
                "documents"),
           "copy");
  unsigned long i, n = msg0(unsigned long, aDoc, "count");
  for ( i = 0; i < n; i++ ) {
    msg0(void, msg1(id, aDoc, "objectAtIndex:", unsigned long, i), "close");
  }
  msg0(void, aDoc, "release");
  CFRunLoopTimerInvalidate(pTimer);
  printf("%d errors\n", nErr);
  fflush(stdout);
  beTimerShutdown();
  beStatsClose();
  exit(nErr != 0);
}

/* Each step gets a turn of the event loop before the next one runs. */
static void testStep(CFRunLoopTimerRef pTimer, void *NotUsed) {
  id pPool = beNew("NSAutoreleasePool");
  UNUSED_PARAMETER(NotUsed);
  switch ( iStep++ ) {
  case 0:
    uiTestInitialEdits();
    break;
  case 1:
    uiCaptureEditor();
    break;
  case 2:
    uiTestUndoAndSave();
    break;
  case 3:
    uiTestOpenFiles();
    break;
  case 4:
    uiTestPlainSave();
    break;
  case 5:
    uiTestListFiles();
    break;
  case 6: {
    uiSnapshot(beTestStatsWindow(), "stats-week.png");
    beStatsWinSetPeriod(BE_MONTH);
    break;
  }
  case 7: {
    uiSnapshot(beTestStatsWindow(), "stats-month.png");
    beStatsWinSetPeriod(BE_YEAR);
    break;
  }
  case 8: {
    /* With the mouse over a bar, the panel shows that bar alone */
    uiSnapshot(beTestStatsWindow(), "stats-year.png");
    beStatsWinSetPeriod(BE_WEEK);
    beTestStatsHover(0, 6);
    break;
  }
  case 9: {
    uiSnapshot(beTestStatsWindow(), "stats-hover.png");
    beTestStatsHover(0, -1);
    msg1(void, msg0(id, cls("NSApplication"), "sharedApplication"),
         "orderFrontStandardAboutPanel:", id, (id)0);
    break;
  }
  case 10:
    checkAboutPanel();
    checkTimer();
    break;
  default:
    finishTest(pTimer);
  }
  msg0(void, pPool, "drain");
}

/*
** Start the test, if BESTEDIT_UITEST is set.
*/
void beUiTestStart(void) {
  CFRunLoopTimerRef pTimer;
  const char *zLook = getenv("BESTEDIT_APPEARANCE");
  zOutDir = getenv("BESTEDIT_UITEST");
  if ( zOutDir == 0 || zOutDir[0] == 0 ) return;
  if ( zLook ) {
    /* Force the light or the dark appearance, whatever the system
    ** setting, so that both can be inspected. */
    id zName = strcmp(zLook, "dark") == 0 ? S("NSAppearanceNameDarkAqua")
                                          : S("NSAppearanceNameAqua");
    msg1(void, msg0(id, cls("NSApplication"), "sharedApplication"), "setAppearance:", id,
         msg1(id, cls("NSAppearance"), "appearanceNamed:", id, zName));
  }
  pTimer =
      CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + 1.5, 0.7, 0, 0, testStep, 0);
  CFRunLoopAddTimer(CFRunLoopGetMain(), pTimer, kCFRunLoopCommonModes);
}
