#include "uieditor.h"
#include "bestedit.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static id pDoc = 0;               /* The untitled document */
static i64 nBaseWord = 0;         /* Words this week before the test */
/*
** Check that label pLabel shows the text zExpect.
*/
static void checkLabel(id pLabel, const char *zExpect, const char *zWhat) {
  const char *z = msg0(const char *, msg0(id, pLabel, "stringValue"), "UTF8String");
  if ( strcmp(z, zExpect) != 0 ) {
    printf("    got \"%s\", expected \"%s\"\n", z, zExpect);
  }
  uiCheck(strcmp(z, zExpect) == 0, zWhat);
}

/*
** Return the window of document pD.
*/
static id docWindow(id pD) {
  id aCtrl = msg0(id, pD, "windowControllers");
  return msg0(id, msg0(id, aCtrl, "firstObject"), "window");
}

/*
** Type string z into document pD, replacing the range (iStart,nLen) or,
** if iStart is negative, the current selection.
*/
static void typeText(id pD, const char *z, long iStart, long nLen) {
  NSRange r;
  if ( iStart < 0 ) {
    r.location = (unsigned long)0x7fffffffffffffffLL;    /* NSNotFound */
    r.length = 0;
  } else {
    r.location = (unsigned long)iStart;
    r.length = (unsigned long)nLen;
  }
  msg2(void, beTestDocText(pD), "insertText:replacementRange:", id, beStr(z), NSRange, r);
}

/*
** Return the net number of words recorded for the past week.
*/
static i64 weekWords(void) {
  StatsReport r;
  beStatsReport(BE_WEEK, &r);
  return r.nWord;
}

/*
** Open the file zName in the output directory and return the document.
*/
static id openFile(const char *zName) {
  id pCtrl = msg0(id, cls("NSDocumentController"), "sharedDocumentController");
  id pErr = 0;
  return msg3(id, pCtrl, "openDocumentWithContentsOfURL:display:error:", id,
              uiOutUrl(zName), BOOL, YES, id *, &pErr);
}

/*
** Read file zName from the test data directory into a new document,
** as if it had been opened, then save it, in memory, and read what was
** saved into a second new document.  Check that the text that comes
** back is zExpect, and that its second paragraph belongs to nList
** lists.
*/
static void checkRoundTrip(const char *zName, const char *zExpect, int nList) {
  const char *zDir = getenv("BESTEDIT_TESTDATA");
  char zPath[1200];
  id pData, pDoc1, pDoc2, pSaved, pBack, pStyle;
  id pErr = 0;
  char zWhat[200];
  NSRange r;

  snprintf(zPath, sizeof(zPath), "%s/%s", zDir ? zDir : "test/data", zName);
  pData = msg1(id, cls("NSData"), "dataWithContentsOfFile:", id, beStr(zPath));
  snprintf(zWhat, sizeof(zWhat), "%s: read", zName);
  uiCheck(pData != 0, zWhat);
  if ( pData == 0 ) return;
  pDoc1 = beNew("BeDocument");
  pDoc2 = beNew("BeDocument");
  msg1(void, pDoc1, "setFileType:", id, S("public.rtf"));
  msg1(void, pDoc2, "setFileType:", id, S("public.rtf"));
  msg3(BOOL, pDoc1, "readFromData:ofType:error:", id, pData, id, S("public.rtf"), id *,
       &pErr);
  msg0(void, pDoc1, "makeWindowControllers");
  snprintf(zWhat, sizeof(zWhat), "%s: text as displayed", zName);
  uiCheck(msg1(BOOL, msg0(id, beTestDocText(pDoc1), "string"), "isEqualToString:", id,
               beStr(zExpect)),
          zWhat);
  pSaved = msg2(id, pDoc1, "dataOfType:error:", id, S("public.rtf"), id *, &pErr);
  msg3(BOOL, pDoc2, "readFromData:ofType:error:", id, pSaved, id, S("public.rtf"), id *,
       &pErr);
  pBack = beTestDocLoaded(pDoc2);
  snprintf(zWhat, sizeof(zWhat), "%s: text after saving", zName);
  uiCheck(pBack && msg1(BOOL, msg0(id, pBack, "string"), "isEqualToString:", id,
                        beStr(zExpect)),
          zWhat);
  /* The Cocoa fixture also has its own 28-point tab stops. */
  if ( strcmp(zName, "cocoalist.rtf") == 0 ) {
    id firstStyle =
        msg3(id, pBack, "attribute:atIndex:effectiveRange:", id,
             NSParagraphStyleAttributeName, unsigned long, 0, NSRange *, (NSRange *)0);
    id firstTab = msg0(id, msg0(id, firstStyle, "tabStops"), "firstObject");
    uiCheck(msg0(double, firstTab, "location") == 28.0,
            "document tab stops survive reopening");
  }
  r.location = strchr(zExpect, '\n') - zExpect + 1;
  r.length = 0;
  pStyle = msg3(id, pBack, "attribute:atIndex:effectiveRange:", id,
                NSParagraphStyleAttributeName, unsigned long, r.location, NSRange *,
                (NSRange *)0);
  snprintf(zWhat, sizeof(zWhat), "%s: lists after saving", zName);
  uiCheck((int)msg0(unsigned long, msg0(id, pStyle, "textLists"), "count") == nList,
          zWhat);
  msg0(void, pDoc1, "close");
  msg0(void, pDoc1, "release");
  msg0(void, pDoc2, "release");
}

/* Inspect the paragraph that actually received the first keystroke. */
static void checkDefaultRuler(void) {
  id text = beTestDocText(pDoc);
  id style =
      msg3(id, msg0(id, text, "textStorage"), "attribute:atIndex:effectiveRange:", id,
           NSParagraphStyleAttributeName, unsigned long, 0, NSRange *, (NSRange *)0);
  id tabs = msg0(id, style, "tabStops");
  id units = msg1(id, msg0(id, cls("NSUserDefaults"), "standardUserDefaults"),
                  "stringForKey:", id, S("AppleMeasurementUnits"));
  double step = msg1(BOOL, units, "isEqual:", id, S("Centimeters")) ? 72.0 / 2.54 : 36.0;
  uiCheck(msg0(unsigned long, tabs, "count") == 12, "twelve ruler markers");
  uiCheck(fabs(msg0(double, msg0(id, tabs, "firstObject"), "location") - step) < 0.01 &&
              fabs(msg0(double, msg0(id, tabs, "lastObject"), "location") - 12 * step) <
                  0.01,
          "TextEdit tab spacing");
  uiCheck(msg0(NSSize, text, "textContainerInset").width == 0, "TextEdit ruler origin");
}

void uiTestInitialEdits(void) {
  NSRange r;
  /* An untitled rich text document opens at launch */
  id aDoc = msg0(id, msg0(id, cls("NSDocumentController"), "sharedDocumentController"),
                 "documents");
  pDoc = msg0(id, aDoc, "firstObject");
  uiCheck(pDoc != 0, "untitled document exists");
  if ( pDoc == 0 ) exit(1);
  nBaseWord = weekWords();
  checkLabel(beTestDocCount(pDoc), "0 words    0 characters", "empty count");
  uiCheck(!beTimerIsRunning(), "timer idle at launch");

  /* Typing updates the count, the statistics, and starts the timer */
  typeText(pDoc, "The quick brown fox jumps over the lazy dog. ", -1, 0);
  checkDefaultRuler();
  checkLabel(beTestDocCount(pDoc), "9 words    45 characters", "count after typing");
  uiCheck(weekWords() == nBaseWord + 9, "nine words recorded");
  uiCheck(beTimerIsRunning(), "typing starts the timer");
  typeText(pDoc,
           "\nSecond paragraph, in which nothing much happens "
           "\xe2\x80\x94 at least not yet.\n",
           -1, 0);
  checkLabel(beTestDocCount(pDoc), "20 words    112 characters", "count, two paragraphs");

  /* Make it rich: a bold word and a large first line */
  r.location = 4;
  r.length = 5;
  msg2(void, msg0(id, beTestDocText(pDoc), "textStorage"),
       "applyFontTraits:range:", unsigned long, NSBoldFontMask, NSRange, r);
  r.length = 11;
  msg1(void, beTestDocText(pDoc), "setSelectedRange:", NSRange, r);
  checkLabel(beTestDocCount(pDoc), "2 of 20 words    11 of 112 characters",
             "count of selection");
}

void uiCaptureEditor(void) { uiSnapshot(docWindow(pDoc), "editor.png"); }

void uiTestUndoAndSave(void) {
  NSRange r;
  id pErr = 0;
  i64 nWord, nChar;             /* Counts after the undo */
  char zW[32], zC[32];          /* The same, as text */
  char zExpect[100];            /* What the status bar should say */
      /* Deleting a word is recorded as a deletion */
  typeText(pDoc, "", 0, 4);
  r.location = 0;
  r.length = 0;
  msg1(void, beTestDocText(pDoc), "setSelectedRange:", NSRange, r);
  checkLabel(beTestDocCount(pDoc), "19 words    108 characters", "count after delete");

  /* Undo changes the text without the text view announcing it.
      ** The count and the statistics must follow anyway.  How much is
      ** undone depends on how the typing was grouped, which depends on
      ** timing: either just the deletion, or all of the typing. */
  msg0(void, msg0(id, pDoc, "undoManager"), "undo");
  nWord = beTestDocWords(pDoc, &nChar);
  uiCheck(nWord == 20 || nWord == 0, "undo changes the text");
  snprintf(zExpect, sizeof(zExpect), "%s words    %s characters", beFmtInt(nWord, zW),
           beFmtInt(nChar, zC));
  checkLabel(beTestDocCount(pDoc), zExpect, "count after undo");
  uiCheck(weekWords() == nBaseWord + nWord, "net words after undo");

  /* Redo puts things back as they were before the undo */
  msg0(void, msg0(id, pDoc, "undoManager"), "redo");
  checkLabel(beTestDocCount(pDoc), "19 words    108 characters", "count after redo");
  uiCheck(weekWords() == nBaseWord + 19, "net words after redo");

  /* Save as RTF, and write a plain text file to open */
  uiCheck(msg3(BOOL, pDoc, "writeToURL:ofType:error:", id, uiOutUrl("saved.rtf"), id,
               S("public.rtf"), id *, &pErr),
          "write RTF");
  uiCheck(msg4(BOOL, S("plain text\nna\xc3\xafve caf\xc3\xa9\n"),
               "writeToURL:atomically:encoding:error:", id, uiOutUrl("plain.txt"), BOOL,
               YES, unsigned long, NSUTF8StringEncoding, id *, &pErr),
          "write text file");
}

void uiTestOpenFiles(void) {
  /* Reopening the RTF gives back the same text, and opening a file
      ** does not count as writing */
  id pRtf = openFile("saved.rtf");
  id pTxt;
  id pFont;
  uiCheck(pRtf != 0, "open RTF");
  if ( pRtf ) {
    NSRange rEff;
    id pStore = msg0(id, beTestDocText(pRtf), "textStorage");
    checkLabel(beTestDocCount(pRtf), "19 words    108 characters", "count of RTF");
    if ( msg0(unsigned long, pStore, "length") < 10 ) exit(1);
    pFont = msg3(id, pStore, "attribute:atIndex:effectiveRange:", id, NSFontAttributeName,
                 unsigned long, 2, NSRange *, &rEff);
    uiCheck(strstr(msg0(const char *, msg0(id, pFont, "fontName"), "UTF8String"),
                   "Bold") != 0 &&
                rEff.location == 0 && rEff.length == 5,
            "bold survives the round trip");
    uiCheck(msg0(BOOL, beTestDocText(pRtf), "isRichText"), "RTF is rich");
  }
  pTxt = openFile("plain.txt");
  uiCheck(pTxt != 0, "open text file");
  if ( pTxt ) {
    checkLabel(beTestDocCount(pTxt), "4 words    20 characters", "count of text file");
    uiCheck(!msg0(BOOL, beTestDocText(pTxt), "isRichText"), "text file is plain");
    typeText(pTxt, "more ", 0, 0);
    uiCheck(weekWords() == nBaseWord + 20, "typing in text file is recorded");
  }
  uiCheck(weekWords() == nBaseWord + 20, "opening files is not recorded");
}

void uiTestPlainSave(void) {
  id aDoc = msg0(id, msg0(id, cls("NSDocumentController"), "sharedDocumentController"),
                 "documents");
  id pTxt = msg0(id, aDoc, "lastObject");
  id pErr = 0;
  id zBack;
  uiSnapshot(docWindow(pTxt), "plain.png");
  uiCheck(msg3(BOOL, pTxt, "writeToURL:ofType:error:", id, uiOutUrl("plain2.txt"), id,
               S("public.plain-text"), id *, &pErr),
          "write text");
  zBack = msg3(id, cls("NSString"), "stringWithContentsOfURL:encoding:error:", id,
               uiOutUrl("plain2.txt"), unsigned long, NSUTF8StringEncoding, id *, &pErr);
  uiCheck(zBack && msg1(BOOL, zBack, "isEqualToString:", id,
                        S("more plain text\nna\xc3\xafve caf\xc3\xa9\n")),
          "text file round trip");
}

void uiTestListFiles(void) {
  /* A list written by Microsoft Word sets off its markers in a
      ** way that Cocoa garbles when it saves.  Such paragraphs are
      ** taken out of their list, and keep their text.  A list in the
      ** form that Cocoa expects is left alone. */
  checkRoundTrip("wordlist.rtf", "Steps:\n1.\tFirst\n2.\tSecond\nDone.\n", 0);
  checkRoundTrip("cocoalist.rtf",
                 "Shopping:\n\t\xe2\x80\xa2\tApples\n"
                 "\t\xe2\x80\xa2\tPears\n",
                 1);
  beStatsWinShow();
  beStatsWinSetPeriod(BE_WEEK);
}
