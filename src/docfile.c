#include "editor.h"
#include <stdlib.h>

/*
** Return true if zType, a uniform type identifier, is rich text.
** Every other type that BestEdit can open is some kind of plain text.
*/
int docTypeIsRich(id zType) {
  return zType == 0 || msg1(BOOL, zType, "isEqualToString:", id, S("public.rtf"));
}

/*
** If ppErr is not NULL, store in *ppErr a new error object having the
** given code in the Cocoa error domain.
*/
void docSetError(id *ppErr, long iCode) {
  if ( ppErr ) {
    *ppErr = msg3(id, cls("NSError"), "errorWithDomain:code:userInfo:", id,
                  NSCocoaErrorDomain, long, iCode, id, (id)0);
  }
}

/*
** Decode the bytes of a plain text file.  UTF-8 is tried first.  If
** the bytes are not valid UTF-8, Cocoa is asked to guess the encoding.
** Return nil if the bytes cannot be decoded.
*/
static id docDecodeText(id pData) {
  id zStr;                        /* The decoded text */
  zStr = msg0(id, cls("NSString"), "alloc");
  zStr = msg2(id, zStr, "initWithData:encoding:", id, pData, unsigned long,
              NSUTF8StringEncoding);
  if ( zStr ) return msg0(id, zStr, "autorelease");
  msg4(unsigned long, cls("NSString"),
       "stringEncodingForData:encodingOptions:convertedString:"
       "usedLossyConversion:",
       id, pData, id, (id)0, id *, &zStr, BOOL *, (BOOL *)0);
  return zStr;
}

/*
** Remove list formatting from paragraphs of pText that Cocoa would
** corrupt when saving them as RTF.  Return the number of paragraphs
** that have this problem.  If bFix is false, just count them.  If bFix
** is true, pText must be mutable.
**
** In the Cocoa text system, a paragraph that belongs to a list begins
** with its marker (the bullet or the number) set off by tabs, as
** ordinary characters in the text.  When Cocoa writes RTF it puts the
** marker of each list paragraph into the file separately and omits the
** marker characters from the text.  The trouble comes when the text of
** a list paragraph does not begin with the marker that Cocoa expects.
** That is common: RTF written by Microsoft Word sets its markers off
** differently, and files in which a marker has been edited or deleted
** turn up even among those that Apple ships.  For such a paragraph
** Cocoa still writes the marker it expects, but omits nothing from the
** text, and so the paragraph gains a spurious marker each time the
** document is saved and reopened:
**
**       1. First            (tab) 1. (tab) 1. First
**       2. Second     =>    (tab) 2. (tab) 2. Second
**
** The cure is to take such paragraphs out of their lists.  They keep
** their text, marker included, and their indentation, so they look the
** same.  They merely stop being renumbered automatically.
*/
static int docFixLists(id pText, int bFix) {
  id zStr = msg0(id, pText, "string");
  unsigned long n = msg0(unsigned long, zStr, "length");
  unsigned long i = 0;            /* Start of the current paragraph */
  int nBad = 0;                   /* Number of paragraphs affected */

  while ( i < n ) {
    NSRange r;                    /* The current paragraph */
    id pStyle;                    /* Its paragraph style */
    id aList;                     /* The lists it belongs to */

    r.location = i;
    r.length = 0;
    r = msg1(NSRange, zStr, "paragraphRangeForRange:", NSRange, r);
    pStyle =
        msg3(id, pText, "attribute:atIndex:effectiveRange:", id,
             NSParagraphStyleAttributeName, unsigned long, i, NSRange *, (NSRange *)0);
    aList = msg0(id, pStyle, "textLists");
    if ( msg0(unsigned long, aList, "count") > 0 ) {
      id pList = msg0(id, aList, "lastObject");
      long iItem =
          msg2(long, pText, "itemNumberInTextList:atIndex:", id, pList, unsigned long, i);
      id zMark = msg1(id, pList, "markerForItemNumber:", long, iItem);
      id zWant = msg1(id, S("\t"), "stringByAppendingString:", id, zMark);
      NSRange rHead;              /* Where the marker ought to be */
      zWant = msg1(id, zWant, "stringByAppendingString:", id, S("\t"));
      rHead.location = r.location;
      rHead.length = msg0(unsigned long, zWant, "length");
      if ( rHead.length > r.length ||
           !msg1(BOOL, msg1(id, zStr, "substringWithRange:", NSRange, rHead),
                 "isEqualToString:", id, zWant) ) {
        nBad++;
        if ( bFix ) {
          id pNew = msg0(id, pStyle, "mutableCopy");
          msg1(void, pNew, "setTextLists:", id, msg0(id, cls("NSArray"), "array"));
          msg3(void, pText, "addAttribute:value:range:", id,
               NSParagraphStyleAttributeName, id, pNew, NSRange, r);
          msg0(void, pNew, "release");
        }
      }
    }
    if ( r.location + r.length <= i ) break;
    i = r.location + r.length;
  }
  return nBad;
}

/*
** Implementation of -[BeDocument readFromData:ofType:error:].
**
** Convert the content of a file into text.  This is called when a
** document is opened, in which case the window does not exist yet and
** the text is saved for later.  It is also called when a document that
** is already open reverts to an earlier version, in which case the new
** text is displayed immediately.
**
** An RTF file holds more than text.  It also records properties of the
** document as a whole, such as the paper size, the margins, and the
** title and author.  BestEdit has no way to edit these, but it holds
** on to them so that they can be written back out when the document is
** saved.
*/
BOOL docRead(id self, SEL NotUsed, id pData, id zType, id *ppErr) {
  Editor *p = docEditor(self);
  id pAttr = 0;                   /* The text of the document */
  id pDocAttr = 0;                /* Attributes of the document as a whole */

  UNUSED_PARAMETER(NotUsed);
  p->bRich = docTypeIsRich(zType);
  if ( msg0(unsigned long, pData, "length") == 0 ) {
    pAttr = beNew("NSAttributedString");
  } else if ( p->bRich ) {
    /* docFixLists examines the literal marker and tabs at the start of each
    ** item. Newer AppKit readers otherwise omit these from the string. */
    id pOpt = beDict(NSDocumentTypeDocumentAttribute, NSRTFTextDocumentType,
                     S("TextKit1ListMarkerFormat"), (id)kCFBooleanTrue);
    i64 nFixed = 0;               /* Size of the repaired RTF */
    char *zFixed;                 /* The RTF with raw UTF-8 escaped */
    zFixed = beRtfRepair(msg0(const char *, pData, "bytes"),
                         (i64)msg0(unsigned long, pData, "length"), &nFixed);
    if ( zFixed ) {
      pData = msg3(id, cls("NSData"), "dataWithBytesNoCopy:length:freeWhenDone:", void *,
                   zFixed, unsigned long, (unsigned long)nFixed, BOOL, YES);
    }
    pAttr = msg0(id, cls("NSMutableAttributedString"), "alloc");
    pAttr = msg4(id, pAttr, "initWithData:options:documentAttributes:error:", id, pData,
                 id, pOpt, id *, &pDocAttr, id *, ppErr);
    if ( pAttr ) docFixLists(pAttr, 1);
  } else {
    id zStr = docDecodeText(pData);
    if ( zStr ) {
      pAttr = msg0(id, cls("NSAttributedString"), "alloc");
      pAttr = msg1(id, pAttr, "initWithString:", id, zStr);
    } else {
      docSetError(ppErr, NSFileReadCorruptFileError);
    }
  }
  if ( pAttr == 0 ) return NO;
  msg0(void, p->pLoaded, "release");
  p->pLoaded = pAttr;
  msg0(id, pDocAttr, "retain");
  msg0(void, p->pDocAttr, "release");
  p->pDocAttr = pDocAttr;
  if ( p->pText ) edInstall(p);
  return YES;
}

/*
** Implementation of -[BeDocument dataOfType:error:].
**
** Convert the text of the document into the content of a file.
*/
id docData(id self, SEL NotUsed, id zType, id *ppErr) {
  Editor *p = docEditor(self);
  id pStore;                      /* The text to be saved */
  id pData;                       /* The text as bytes */

  UNUSED_PARAMETER(NotUsed);
  if ( p->pText ) {
    msg0(void, p->pText, "breakUndoCoalescing");
    pStore = msg0(id, p->pText, "textStorage");
  } else {
    pStore = p->pLoaded;
  }
  if ( pStore == 0 ) {
    return msg0(id, cls("NSData"), "data");
  }
  if ( docTypeIsRich(zType) ) {
    id pAttr;                     /* Attributes of the document as a whole */
    NSRange r;                    /* The whole text */
    pAttr = msg0(id, cls("NSMutableDictionary"), "dictionary");
    if ( p->pDocAttr ) {
      msg1(void, pAttr, "addEntriesFromDictionary:", id, p->pDocAttr);
    }
    msg2(void, pAttr, "setObject:forKey:", id, NSRTFTextDocumentType, id,
         NSDocumentTypeDocumentAttribute);
    if ( docFixLists(pStore, 0) ) {
      /* Editing has left a list paragraph in a state that would not
      ** survive being saved.  Save a corrected copy of the text. */
      pStore = msg0(id, cls("NSMutableAttributedString"), "alloc");
      pStore = msg1(id, pStore, "initWithAttributedString:", id,
                    p->pText ? msg0(id, p->pText, "textStorage") : p->pLoaded);
      msg0(id, pStore, "autorelease");
      docFixLists(pStore, 1);
    }
    r.location = 0;
    r.length = msg0(unsigned long, pStore, "length");
    pData = msg2(id, pStore, "RTFFromRange:documentAttributes:", NSRange, r, id, pAttr);
  } else {
    pData = msg1(id, msg0(id, pStore, "string"), "dataUsingEncoding:", unsigned long,
                 NSUTF8StringEncoding);
  }
  if ( pData == 0 ) docSetError(ppErr, NSFileWriteUnknownError);
  return pData;
}

/*
** Implementation of -[BeDocument writableTypesForSaveOperation:].
**
** A document is always saved as the type it already has.  Otherwise the
** save panel would offer to save rich text as plain text, which would
** silently discard the formatting.
*/
id docWritableTypes(id self, SEL NotUsed, unsigned long NotUsed2) {
  id zType = msg0(id, self, "fileType");
  UNUSED_PARAMETER(NotUsed);
  UNUSED_PARAMETER(NotUsed2);
  if ( zType == 0 ) zType = S("public.rtf");
  return msg1(id, cls("NSArray"), "arrayWithObject:", id, zType);
}
