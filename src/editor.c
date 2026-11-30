#include "editor.h"
#include <stdio.h>

/*
** The initial size of the text area of a new window, and the height of
** the status bar that runs along the bottom of each window.
*/
#define DOC_WIDTH      700.0
#define DOC_HEIGHT     780.0
#define DOC_BAR_HEIGHT 24.0

/*
** The space that separates the word count from the character count in
** the status bar.
*/
#define DOC_COUNT_GAP "    "

static id pPlayImage = 0;
static id pPauseImage = 0;

/*
** Feed the part of string zStr that lies in range r to word counter pWc.
*/
static void edCount(id zStr, NSRange r, WordCounter *pWc) {
  u16 aBuf[1024];                 /* A piece of the string */
  unsigned long i = r.location;   /* Index of the next piece */
  unsigned long iEnd = r.location + r.length;
  while ( i < iEnd ) {
    unsigned long n = iEnd - i;
    if ( n > (unsigned long)ArraySize(aBuf) ) n = ArraySize(aBuf);
    CFStringGetCharacters((CFStringRef)zStr, CFRangeMake(i, n), aBuf);
    beWordFeed(pWc, aBuf, (int)n);
    i += n;
  }
}

/*
** Recompute the word and character counts of the whole document.
*/
void edRecount(Editor *p) {
  id zStr = msg0(id, p->pText, "string");
  NSRange r;                      /* The whole string */
  WordCounter wc;                 /* The counter */
  r.location = 0;
  r.length = msg0(unsigned long, zStr, "length");
  beWordInit(&wc);
  edCount(zStr, r, &wc);
  p->nWord = wc.nWord;
  p->nChar = wc.nChar;
}

/*
** Update the word count shown in the status bar.  If bSelection is true
** and some text is selected, the count for the selection is shown as
** well.  Ex:
**
**     1,234 words    7,001 characters
**     12 of 1,234 words    64 of 7,001 characters
**
** The selection is clipped to the text, because in the midst of an
** edit the selection can briefly extend past the end of the text.
*/
void edShowCount(Editor *p, int bSelection) {
  id zStr = msg0(id, p->pText, "string");
  unsigned long nStr = msg0(unsigned long, zStr, "length");
  id aSel = bSelection ? msg0(id, p->pText, "selectedRanges") : 0;
  unsigned long nSel = msg0(unsigned long, aSel, "count");
  unsigned long i;                /* Loop counter */
  i64 nSelWord = 0;               /* Words in the selection */
  i64 nSelChar = 0;               /* Characters in the selection */
  int bSel = 0;                   /* True if the selection is not empty */
  char zW[32], zC[32];            /* Totals rendered as text */
  char zSW[32], zSC[32];          /* Selection counts rendered as text */
  char zMsg[200];                 /* The complete message */

  for ( i = 0; i < nSel; i++ ) {
    id pVal = msg1(id, aSel, "objectAtIndex:", unsigned long, i);
    NSRange r = msg0(NSRange, pVal, "rangeValue");
    WordCounter wc;
    if ( r.location >= nStr ) continue;
    if ( r.length > nStr - r.location ) r.length = nStr - r.location;
    if ( r.length == 0 ) continue;
    bSel = 1;
    beWordInit(&wc);
    edCount(zStr, r, &wc);
    nSelWord += wc.nWord;
    nSelChar += wc.nChar;
  }
  beFmtInt(p->nWord, zW);
  beFmtInt(p->nChar, zC);
  if ( bSel ) {
    snprintf(zMsg, sizeof(zMsg), "%s of %s %s" DOC_COUNT_GAP "%s of %s %s",
             beFmtInt(nSelWord, zSW), zW, p->nWord == 1 ? "word" : "words",
             beFmtInt(nSelChar, zSC), zC, p->nChar == 1 ? "character" : "characters");
  } else {
    snprintf(zMsg, sizeof(zMsg), "%s %s" DOC_COUNT_GAP "%s %s", zW,
             p->nWord == 1 ? "word" : "words", zC,
             p->nChar == 1 ? "character" : "characters");
  }
  beSetText(p->pCount, zMsg);
}

/*
** Return the font used for text that has no font of its own: all of
** the text of a plain text document, and whatever is typed first into
** an empty rich text document.
*/
static id edDefaultFont(Editor *p) {
  id pFont;
  if ( p->bRich ) {
    pFont =
        msg2(id, cls("NSFont"), "fontWithName:size:", id, S("Helvetica"), double, 12.0);
    if ( pFont == 0 ) {
      pFont = msg1(id, cls("NSFont"), "userFontOfSize:", double, 12.0);
    }
  } else {
    pFont = msg1(id, cls("NSFont"), "userFixedPitchFontOfSize:", double, 0.0);
  }
  return pFont;
}

/*
** TextEdit starts a rich document with twelve ruler markers, spaced one
** centimeter or half an inch apart according to the user's ruler units.
*/
static id edRichParagraphStyle(void) {
  id pDefaults = msg0(id, cls("NSUserDefaults"), "standardUserDefaults");
  id zUnits = msg1(id, pDefaults, "stringForKey:", id, S("AppleMeasurementUnits"));
  double step = msg1(BOOL, zUnits, "isEqual:", id, S("Centimeters")) ? 72.0 / 2.54 : 36.0;
  long dir = msg1(long, cls("NSParagraphStyle"),
                  "defaultWritingDirectionForLanguage:", id, (id)0);
  long align = dir == 1 ? NSTextAlignmentRight : NSTextAlignmentLeft;
  id pStyle = beNew("NSMutableParagraphStyle");
  msg1(void, pStyle, "setTabStops:", id, msg0(id, cls("NSArray"), "array"));
  for ( int i = 1; i <= 12; i++ ) {
    id pTab = msg0(id, cls("NSTextTab"), "alloc");
    pTab = msg3(id, pTab, "initWithTextAlignment:location:options:", long, align, double,
                step *i, id, msg0(id, cls("NSDictionary"), "dictionary"));
    msg1(void, pStyle, "addTabStop:", id, pTab);
    msg0(void, pTab, "release");
  }
  return msg0(id, pStyle, "autorelease");
}

/*
** Display the text that was read from the file, if any, and bring the
** word count up to date.
**
** Changes made here are not edits by the user, so they are neither
** undoable nor counted in the writing statistics.
*/
void edInstall(Editor *p) {
  id pStore = msg0(id, p->pText, "textStorage");
  NSRange r;                      /* Where to put the insertion point */
  p->bLoading = 1;
  if ( p->pLoaded ) {
    msg1(void, pStore, "setAttributedString:", id, p->pLoaded);
    msg0(void, p->pLoaded, "release");
    p->pLoaded = 0;
  }
  if ( !p->bRich || msg0(unsigned long, pStore, "length") == 0 ) {
    msg1(void, p->pText, "setFont:", id, edDefaultFont(p));
  }
  r.location = 0;
  r.length = 0;
  msg1(void, p->pText, "setSelectedRange:", NSRange, r);
  if ( p->bRich && msg0(unsigned long, pStore, "length") == 0 ) {
    id pAttr = msg0(id, msg0(id, p->pText, "typingAttributes"), "mutableCopy");
    msg2(void, pAttr, "setObject:forKey:", id,
         msg0(id, p->pText, "defaultParagraphStyle"), id, NSParagraphStyleAttributeName);
    msg1(void, p->pText, "setTypingAttributes:", id, pAttr);
    msg0(void, pAttr, "release");
  }
  p->bLoading = 0;
  edRecount(p);
  edShowCount(p, 1);
}

/*
** Configure the text view of editor p for the kind of document that it
** holds.  The view must already be inside of its scroll view.
*/
static void edConfigure(Editor *p) {
  id pT = p->pText;               /* The text view */
  id pSpell = cls("NSSpellChecker");
  BOOL bRich = p->bRich != 0;
  if ( bRich ) msg1(void, pT, "setDefaultParagraphStyle:", id, edRichParagraphStyle());

  msg1(void, pT, "setRichText:", BOOL, bRich);
  msg1(void, pT, "setImportsGraphics:", BOOL, NO);
  msg1(void, pT, "setAllowsUndo:", BOOL, YES);
  msg1(void, pT, "setUsesFindBar:", BOOL, YES);
  msg1(void, pT, "setIncrementalSearchingEnabled:", BOOL, YES);
  msg1(void, pT, "setUsesFontPanel:", BOOL, bRich);
  msg1(void, pT, "setUsesRuler:", BOOL, bRich);
  msg1(void, pT, "setUsesInspectorBar:", BOOL, bRich);
  msg1(void, pT, "setRulerVisible:", BOOL, bRich);
  msg1(void, pT, "setUsesAdaptiveColorMappingForDarkAppearance:", BOOL, YES);
  msg1(void, pT, "setContinuousSpellCheckingEnabled:", BOOL, YES);
  msg1(void, pT, "setAutomaticSpellingCorrectionEnabled:", BOOL,
       msg0(BOOL, pSpell, "isAutomaticSpellingCorrectionEnabled"));
  msg1(void, pT, "setAutomaticTextReplacementEnabled:", BOOL,
       msg0(BOOL, pSpell, "isAutomaticTextReplacementEnabled"));
  msg1(void, pT, "setAutomaticQuoteSubstitutionEnabled:", BOOL,
       bRich &&msg0(BOOL, pSpell, "isAutomaticQuoteSubstitutionEnabled"));
  msg1(void, pT, "setAutomaticDashSubstitutionEnabled:", BOOL,
       bRich &&msg0(BOOL, pSpell, "isAutomaticDashSubstitutionEnabled"));
  /* The native line fragment padding is also the rich-text ruler's origin. */
  if ( !bRich ) msg1(void, pT, "setTextContainerInset:", NSSize, CGSizeMake(8.0, 10.0));
}

/*
** Create a small borderless button that shows only an image.
*/
static id edIconButton(NSRect r, id pImage, const char *zAction, const char *zTip) {
  id pBtn = msg3(id, cls("NSButton"), "buttonWithImage:target:action:", id, pImage, id,
                 beDelegate, SEL, sel_registerName(zAction));
  msg1(void, pBtn, "setBordered:", BOOL, NO);
  msg1(void, pBtn, "setImagePosition:", unsigned long, NSImageOnly);
  msg1(void, pBtn, "setContentTintColor:", id, beColor("secondaryLabelColor"));
  msg1(void, pBtn, "setToolTip:", id, beStr(zTip));
  msg1(void, pBtn, "setFrame:", NSRect, r);
  msg1(void, pBtn, "setAutoresizingMask:", unsigned long, NSViewMinXMargin);
  return pBtn;
}

/*
** Build the status bar that runs along the bottom of the window of
** editor p.  The bar is rWidth points wide.  From left to right it
** holds the word count, the session timer, the button that starts and
** pauses the timer, and a button that opens the statistics window.
*/
static id edBuildStatusBar(Editor *p, double rWidth) {
  id pBar;                        /* The status bar */
  id pLine;                       /* Hairline along the top of the bar */
  id pStats;                      /* The statistics button */
  double x = rWidth - 8.0;        /* Right edge of the next item */

  pBar = msg0(id, cls("NSView"), "alloc");
  pBar = msg1(id, pBar, "initWithFrame:", NSRect,
              CGRectMake(0.0, 0.0, rWidth, DOC_BAR_HEIGHT));
  msg1(void, pBar, "setAutoresizingMask:", unsigned long,
       NSViewWidthSizable | NSViewMaxYMargin);

  pLine = msg0(id, cls("NSBox"), "alloc");
  pLine = msg1(id, pLine, "initWithFrame:", NSRect,
               CGRectMake(0.0, DOC_BAR_HEIGHT - 1.0, rWidth, 1.0));
  msg1(void, pLine, "setBoxType:", unsigned long, NSBoxSeparator);
  msg1(void, pLine, "setAutoresizingMask:", unsigned long, NSViewWidthSizable);
  msg1(void, pBar, "addSubview:", id, pLine);
  msg0(void, pLine, "release");

  x -= 22.0;
  pStats = edIconButton(CGRectMake(x, 2.0, 22.0, 20.0),
                        beSymbol("chart.bar.xaxis", "Statistics"),
                        "showStats:", "Show writing statistics");
  msg1(void, pBar, "addSubview:", id, pStats);

  x -= 24.0;
  p->pButton = edIconButton(CGRectMake(x, 2.0, 22.0, 20.0), pPlayImage,
                            "toggleTimer:", "Start the timer");
  msg0(id, p->pButton, "retain");
  msg1(void, pBar, "addSubview:", id, p->pButton);

  x -= 66.0;
  p->pClock = beLabel(CGRectMake(x, 4.0, 64.0, 16.0), 11.0, NSFontWeightRegular,
                      "secondaryLabelColor", 1);
  msg0(id, p->pClock, "retain");
  msg1(void, p->pClock, "setAlignment:", unsigned long, NSTextAlignmentRight);
  msg1(void, p->pClock, "setAutoresizingMask:", unsigned long, NSViewMinXMargin);
  msg1(void, p->pClock, "setToolTip:", id, S("Time spent writing this session"));
  msg1(void, pBar, "addSubview:", id, p->pClock);

  p->pCount = beLabel(CGRectMake(10.0, 4.0, x - 14.0, 16.0), 11.0, NSFontWeightRegular,
                      "secondaryLabelColor", 1);
  msg0(id, p->pCount, "retain");
  msg1(void, p->pCount, "setAutoresizingMask:", unsigned long, NSViewWidthSizable);
  msg1(void, pBar, "addSubview:", id, p->pCount);

  return msg0(id, pBar, "autorelease");
}

/*
** Implementation of -[BeDocument makeWindowControllers].
**
** Build the window for a document.  The content of the window is a
** scrolling text view with a status bar underneath.
*/
void docMakeWindow(id self, SEL NotUsed) {
  Editor *p = docEditor(self);
  id pWin;                        /* The new window */
  id pCtrl;                       /* The window controller */
  id pRoot;                       /* The content view of the window */
  id pScroll;                     /* The scroll view */
  NSRect r;                       /* Assorted rectangles */

  UNUSED_PARAMETER(NotUsed);
  if ( p->pText ) return;
  if ( pPlayImage == 0 ) {
    pPlayImage = msg0(id, beSymbol("play.fill", "Start"), "retain");
    pPauseImage = msg0(id, beSymbol("pause.fill", "Pause"), "retain");
  }
  if ( p->pLoaded == 0 ) {
    p->bRich = docTypeIsRich(msg0(id, self, "fileType"));
  }

  r = CGRectMake(0.0, 0.0, DOC_WIDTH, DOC_HEIGHT + DOC_BAR_HEIGHT);
  pWin = msg0(id, cls("NSWindow"), "alloc");
  pWin = msg4(id, pWin, "initWithContentRect:styleMask:backing:defer:", NSRect, r,
              unsigned long,
              NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable,
              unsigned long, NSBackingStoreBuffered, BOOL, YES);
  msg1(void, pWin, "setReleasedWhenClosed:", BOOL, NO);
  msg1(void, pWin, "setContentMinSize:", NSSize, CGSizeMake(380.0, 220.0));
  msg0(void, pWin, "center");
  pRoot = msg0(id, pWin, "contentView");

  r = CGRectMake(0.0, DOC_BAR_HEIGHT, DOC_WIDTH, DOC_HEIGHT);
  pScroll = msg0(id, cls("NSTextView"), "scrollableTextView");
  msg1(void, pScroll, "setFrame:", NSRect, r);
  msg1(void, pScroll, "setAutoresizingMask:", unsigned long,
       NSViewWidthSizable | NSViewHeightSizable);
  msg1(void, pScroll, "setBorderType:", unsigned long, 0);
  msg1(void, pRoot, "addSubview:", id, pScroll);
  msg1(void, pRoot, "addSubview:", id, edBuildStatusBar(p, DOC_WIDTH));

  p->pText = msg0(id, msg0(id, pScroll, "documentView"), "retain");
  edConfigure(p);
  edInstall(p);
  msg1(void, p->pText, "setDelegate:", id, self);
  msg1(void, msg0(id, p->pText, "textStorage"), "setDelegate:", id, self);

  pCtrl = msg0(id, cls("NSWindowController"), "alloc");
  pCtrl = msg1(id, pCtrl, "initWithWindow:", id, pWin);
  msg1(void, pCtrl, "setWindowFrameAutosaveName:", id, S("BeDocument"));
  msg1(void, self, "addWindowController:", id, pCtrl);
  msg1(BOOL, pWin, "makeFirstResponder:", id, p->pText);
  msg0(void, pCtrl, "release");
  msg0(void, pWin, "release");
  beDocTimerChanged();
}

void edShowTime(Editor *p, id zText, int bRun) {
  if ( p->pClock == 0 ) return;
  msg1(void, p->pClock, "setStringValue:", id, zText);
  msg1(void, p->pClock, "setTextColor:", id,
       beColor(bRun ? "labelColor" : "secondaryLabelColor"));
  msg1(void, p->pButton, "setImage:", id, bRun ? pPauseImage : pPlayImage);
  msg1(void, p->pButton, "setToolTip:", id,
       bRun ? S("Pause the timer") : S("Start the timer"));
}
