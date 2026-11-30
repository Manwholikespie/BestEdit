/*
** 2026 November 11
**
** This file implements the BeDocument lifecycle and editing delegates.
** editor.c builds its window, and docfile.c reads and writes its files.
**
** BestEdit is built on the Cocoa document architecture.  A subclass of
** NSDocument named BeDocument is created here at run time.  Cocoa makes
** one instance for each open document and takes care of the open and
** save panels, autosaving, versions, the recent documents list, the
** "edited" marker in the title bar, and restoring windows at launch.
** All that is left for BeDocument to do is:
**
**    *  Convert the text to and from the bytes of a file.
**    *  Build the window that displays the text.
**    *  Keep the word count in that window up to date, and report
**       changes in it to the writing statistics.
**
** Two kinds of documents are understood.  Rich text is stored as RTF
** and is the default.  Plain text is stored as UTF-8 and is edited in a
** window that has no formatting controls.
**
** The state of each document is held in an Editor structure.  The only
** instance variable of BeDocument is a pointer to that structure.
*/
#include "editor.h"
#include <stdlib.h>

static Ivar docIvar;
static Editor *pEditorList = 0;
/*
** Access the Editor of a BeDocument.
*/
#define docEditorSlot(pDoc) (*(Editor **)((char *)(pDoc) + ivar_getOffset(docIvar)))

Editor *docEditor(id doc) { return docEditorSlot(doc); }

/*
** Implementation of -[BeDocument init].
*/
static id docInit(id self, SEL cmd) {
  struct objc_super sSuper;       /* For sending a message to super */
  Editor *p;                      /* The new editor */

  sSuper.receiver = self;
  sSuper.super_class = objc_getClass("NSDocument");
  self = ((id (*)(struct objc_super *, SEL))objc_msgSendSuper)(&sSuper, cmd);
  if ( self == 0 ) return 0;
  p = calloc(1, sizeof(*p));
  if ( p == 0 ) {
    msg0(void, self, "release");
    return 0;
  }
  p->bRich = 1;
  p->pNext = pEditorList;
  pEditorList = p;
  docEditorSlot(self) = p;
  return self;
}

/*
** Implementation of -[BeDocument dealloc].
*/
static void docDealloc(id self, SEL cmd) {
  struct objc_super sSuper;       /* For sending a message to super */
  Editor *p = docEditor(self);    /* The editor to be destroyed */
  Editor **pp;                    /* For unlinking p from the list */

  if ( p ) {
    for ( pp = &pEditorList; *pp; pp = &(*pp)->pNext ) {
      if ( *pp == p ) {
        *pp = p->pNext;
        break;
      }
    }
    if ( p->pText ) {
      msg1(void, msg0(id, p->pText, "textStorage"), "setDelegate:", id, (id)0);
      msg1(void, p->pText, "setDelegate:", id, (id)0);
    }
    msg0(void, p->pText, "release");
    msg0(void, p->pCount, "release");
    msg0(void, p->pClock, "release");
    msg0(void, p->pButton, "release");
    msg0(void, p->pLoaded, "release");
    msg0(void, p->pDocAttr, "release");
    free(p);
    docEditorSlot(self) = 0;
  }
  sSuper.receiver = self;
  sSuper.super_class = objc_getClass("NSDocument");
  ((void (*)(struct objc_super *, SEL))objc_msgSendSuper)(&sSuper, cmd);
}

/*
** Implementation of +[BeDocument autosavesInPlace].  Returning YES asks
** Cocoa to save changes continuously as the user works, the way
** TextEdit does, rather than waiting to be told to save.
*/
static BOOL docAutosavesInPlace(id self, SEL NotUsed) {
  UNUSED_PARAMETER(self);
  UNUSED_PARAMETER(NotUsed);
  return YES;
}

/*
** Implementation of
** -[BeDocument textStorage:didProcessEditing:range:changeInLength:].
**
** The text storage calls this after every change to the text, whatever
** the cause: typing, pasting, deleting, undo and redo, find and
** replace, or spelling correction.  Any change in the number of words
** is added to the writing statistics.
**
** This is used in preference to the textDidChange: notification of the
** text view, which is not sent for every kind of change.  Undo, for
** one, changes the text without sending it.
*/
static void
docDidProcessEditing(id self,                        /* The BeDocument */
                     SEL NotUsed,                    /* The selector */
                     id pStore,                      /* The text storage that changed */
                     unsigned long mEdited, /* What changed: 1 attributes, 2 text */
                     NSRange rEdited, /* Where the change was made */
                     long nDelta /* Change in the length of the text */
) {
  Editor *p = docEditor(self);
  i64 nPrior = p->nWord; /* Word count before the change */

  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(pStore);
  UNUSED_PARAMETER(rEdited);
  UNUSED_PARAMETER(nDelta);
  if ( p->bLoading || p->pCount == 0 || (mEdited & 2) == 0 ) return;
  edRecount(p);
  if ( p->nWord > nPrior ) {
    beStatsAddWords(p->nWord - nPrior, 0);
  } else if ( p->nWord < nPrior ) {
    beStatsAddWords(0, nPrior - p->nWord);
  }
  edShowCount(p, 0);
  beTimerActivity();
}

/*
** Implementation of -[BeDocument textDidChange:] and of
** -[BeDocument textViewDidChangeSelection:].
**
** The word count itself is maintained by docDidProcessEditing().  All
** that needs doing here is to redisplay it, because the display also
** depends on what is selected.
*/
static void docSelectionDidChange(id self, SEL NotUsed, id pNote) {
  Editor *p = docEditor(self);
  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(pNote);
  if ( p->pCount ) edShowCount(p, 1);
}

/*
** Implementation of -[BeDocument printOperationWithSettings:error:].
**
** The document is printed from a separate text view that is as wide as
** the printable area of the page, so that the lines of the printout
** break to suit the paper rather than to suit the window.
*/
static id docPrint(id self, SEL NotUsed, id pSettings, id *ppErr) {
  Editor *p = docEditor(self);
  id pInfo; /* Paper size, margins, and so forth */
  id pView; /* The text view that gets printed */
  id pOp; /* The print operation */
  NSSize sz; /* Size of the paper */
  NSRect r; /* Printable area of one page */

  UNUSED_PARAMETER(NotUsed);
  if ( p->pText == 0 ) {
    docSetError(ppErr, NSFileWriteUnknownError);
    return 0;
  }
  pInfo = msg0(id, msg0(id, self, "printInfo"), "copy");
  if ( pSettings ) {
    msg1(void, msg0(id, pInfo, "dictionary"), "addEntriesFromDictionary:", id, pSettings);
  }
  msg1(void, pInfo, "setVerticallyCentered:", BOOL, NO);
  sz = msg0(NSSize, pInfo, "paperSize");
  r.origin.x = 0.0;
  r.origin.y = 0.0;
  r.size.width =
      sz.width - msg0(double, pInfo, "leftMargin") - msg0(double, pInfo, "rightMargin");
  r.size.height =
      sz.height - msg0(double, pInfo, "topMargin") - msg0(double, pInfo, "bottomMargin");

  pView = msg0(id, cls("NSTextView"), "alloc");
  pView = msg1(id, pView, "initWithFrame:", NSRect, r);
  msg1(void, pView, "setAppearance:", id,
       msg1(id, cls("NSAppearance"), "appearanceNamed:", id, NSAppearanceNameAqua));
  msg1(void, msg0(id, pView, "textStorage"), "setAttributedString:", id,
       msg0(id, p->pText, "textStorage"));
  pOp = msg2(id, cls("NSPrintOperation"), "printOperationWithView:printInfo:", id, pView,
             id, pInfo);
  msg0(void, pView, "release");
  msg0(void, pInfo, "release");
  return pOp;
}

/*
** Create the BeDocument class.  This must be done before the
** application starts to run, because Cocoa looks the class up by the
** name given in Info.plist as soon as a document is opened.
*/
void beDocRegister(void) {
  Class pClass; /* The new class */
  pClass = objc_allocateClassPair(objc_getClass("NSDocument"), "BeDocument", 0);
  class_addIvar(pClass, "pEditor", sizeof(Editor *), 3, "^v");
  class_addMethod(pClass, sel_registerName("init"), (IMP)docInit, "@@:");
  class_addMethod(pClass, sel_registerName("dealloc"), (IMP)docDealloc, "v@:");
  class_addMethod(pClass, sel_registerName("readFromData:ofType:error:"), (IMP)docRead,
                  BE_BOOL "@:@@^@");
  class_addMethod(pClass, sel_registerName("dataOfType:error:"), (IMP)docData, "@@:@^@");
  class_addMethod(pClass, sel_registerName("writableTypesForSaveOperation:"),
                  (IMP)docWritableTypes, "@@:Q");
  class_addMethod(pClass, sel_registerName("makeWindowControllers"), (IMP)docMakeWindow,
                  "v@:");
  class_addMethod(pClass,
                  sel_registerName("textStorage:didProcessEditing:range:changeInLength:"),
                  (IMP)docDidProcessEditing, "v@:@Q{_NSRange=QQ}q");
  class_addMethod(pClass, sel_registerName("textDidChange:"), (IMP)docSelectionDidChange,
                  "v@:@");
  class_addMethod(pClass, sel_registerName("textViewDidChangeSelection:"),
                  (IMP)docSelectionDidChange, "v@:@");
  class_addMethod(pClass, sel_registerName("printOperationWithSettings:error:"),
                  (IMP)docPrint, "@@:@^@");
  class_addMethod(object_getClass((id)pClass), sel_registerName("autosavesInPlace"),
                  (IMP)docAutosavesInPlace, BE_BOOL "@:");
  objc_registerClassPair(pClass);
  docIvar = class_getInstanceVariable(pClass, "pEditor");
}

/*
** Bring the timer display in the status bar of every window up to date.
*/
void beDocTimerChanged(void) {
  Editor *p; /* For looping over all editors */
  char zClock[32]; /* The session time as text */
  id zText; /* The same, as an NSString */
  int bRun = beTimerIsRunning();

  if ( pEditorList == 0 ) return;
  zText = beStr(beFmtClock(beTimerSession(), zClock));
  for ( p = pEditorList; p; p = p->pNext ) {
    edShowTime(p, zText, bRun);
  }
}

/*
** Test interfaces: return the text view, the word count label, the
** text that is waiting to be displayed, the document attributes, and
** the word count of a document.
*/
#ifdef BE_TEST
void *beTestDocText(void *pDoc) { return docEditor(pDoc)->pText; }
void *beTestDocCount(void *pDoc) { return docEditor(pDoc)->pCount; }
void *beTestDocLoaded(void *pDoc) { return docEditor(pDoc)->pLoaded; }
void *beTestDocAttr(void *pDoc) { return docEditor(pDoc)->pDocAttr; }
i64 beTestDocWords(void *pDoc, i64 *pnChar) {
  *pnChar = docEditor(pDoc)->nChar;
  return docEditor(pDoc)->nWord;
}
#endif
