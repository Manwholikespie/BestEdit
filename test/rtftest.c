/*
** 2026 November 11
**
** A test that runs a collection of RTF files through the editor.
**
** This file is compiled only into the test build of the application.
** If the environment variable BESTEDIT_RTFTEST names a file holding a
** list of RTF files, one per line, then at startup each file on the
** list is put through everything that happens to a document when it is
** opened in BestEdit, edited, and saved:
**
**    1.  The file is read by a new document.
**    2.  The document builds its window and displays the text.  (The
**        window is never put on screen.)
**    3.  The document is asked for the bytes it would save.
**    4.  Those bytes are read by a second document.
**    5.  The second document is asked for the bytes it would save.
**
** The files themselves are only ever read.  Nothing is written back.
**
** One line is written to standard output for each file, as
** tab-separated fields:
**
**     status     "ok", or the step that failed
**     nUnit      Length of the text in UTF-16 code units
**     nWord      Word count
**     nChar      Character count
**     nAttach    Number of attachments (pictures and the like)
**     shown      1 if the text displayed matches the text read
**     text       1 if the text survives saving and reading back
**     fixed      Attributes that changed when the text was displayed
**     lost       Attributes that changed when saved and read back
**     doc        Document attributes that changed likewise
**     stable     1 if saving a second time gives the same bytes
**     path       Name of the file
**
** Attributes are compared by meaning rather than bit for bit: colors
** are compared after conversion to a common color space, and lists
** and tables by their properties.  A change to an attribute is
** reported under the name of the attribute.  The name ends in "~" if
** the change is one that cannot be seen, which comes about in these
** ways:
**
**    *  Text was aligned "naturally", meaning left for scripts written
**       left to right, and is now aligned left, and the paragraph
**       holds no right-to-left text.  Likewise for tab stops.
**    *  An underline had no color of its own and now has a color that
**       is the same as the color of the text, or the text is a link.
**       Links are always drawn underlined in the link color.
**    *  Text that is not underlined acquired an underline color.
**    *  An outline color was dropped from text that is not outlined.
**    *  A setting that only matters when a line is truncated changed.
**       The editor wraps lines and never truncates them.
**
** If BESTEDIT_RTFDUMP names a directory, the text of the N-th file as
** displayed is also written there as N.txt, for comparison against
** other RTF readers.
**
** If BESTEDIT_RTFVERBOSE is set, each line of output is followed by
** lines that show the first place where the text changed and, for each
** attribute that changed, the first old and new values.  If both are
** set, the bytes that would be saved for the N-th file are written to
** the dump directory as N.rtf.
*/
#include "rtfcompare.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int rtfVerbose = 0;          /* True to explain each difference */

/*
** Show the first place at which strings zA and zB differ.
*/
static void textDiff(id zA, id zB) {
  unsigned long nA = msg0(unsigned long, zA, "length");
  unsigned long nB = msg0(unsigned long, zB, "length");
  unsigned long i = 0;
  unsigned long k;
  while ( i < nA && i < nB &&
          msg1(u16, zA, "characterAtIndex:", unsigned long, i) ==
              msg1(u16, zB, "characterAtIndex:", unsigned long, i) ) {
    i++;
  }
  printf("    text differs at %lu of %lu/%lu:\n      before:", i, nA, nB);
  for ( k = (i > 6 ? i - 6 : 0); k < i + 14 && k < nA; k++ ) {
    printf(" %04x", msg1(u16, zA, "characterAtIndex:", unsigned long, k));
  }
  printf("\n      after: ");
  for ( k = (i > 6 ? i - 6 : 0); k < i + 14 && k < nB; k++ ) {
    printf(" %04x", msg1(u16, zB, "characterAtIndex:", unsigned long, k));
  }
  printf("\n");
}

/*
** Return the number of attachment characters in string zStr.
*/
static long countAttachments(id zStr) {
  unsigned long n = msg0(unsigned long, zStr, "length");
  unsigned long i;
  long nAttach = 0;
  u16 aBuf[1024];
  for ( i = 0; i < n; i += ArraySize(aBuf) ) {
    unsigned long k, m = n - i;
    if ( m > (unsigned long)ArraySize(aBuf) ) m = ArraySize(aBuf);
    CFStringGetCharacters((CFStringRef)zStr, CFRangeMake(i, m), aBuf);
    for ( k = 0; k < m; k++ )
      if ( aBuf[k] == 0xfffc ) nAttach++;
  }
  return nAttach;
}

/*
** Create a new, empty rich text document.
*/
static id newDoc(void) {
  id pDoc = beNew("BeDocument");
  msg1(void, pDoc, "setFileType:", id, S("public.rtf"));
  return pDoc;
}

typedef struct RoundTrip {
  id source, reopened;
  StrSet fixed, lost, properties;
  i64 words, characters;
  unsigned long units;
  long attachments;
  int shown, text, stable;
} RoundTrip;

static id displayDocument(RoundTrip *r) {
  id original = msg0(id, msg0(id, beTestDocLoaded(r->source), "copy"), "autorelease");
  msg0(void, r->source, "makeWindowControllers");
  id shown = msg0(id, beTestDocText(r->source), "textStorage");
  id text = msg0(id, shown, "string");
  r->units = msg0(unsigned long, text, "length");
  r->words = beTestDocWords(r->source, &r->characters);
  r->attachments = countAttachments(text);
  r->shown = msg1(BOOL, msg0(id, original, "string"), "isEqualToString:", id, text);
  attrDiff(original, shown, &r->fixed);
  return shown;
}

static void compareSaveBytes(id pSave1, id pSave2) {
  const char *z1 = msg0(const char *, pSave1, "bytes");
  const char *z2 = msg0(const char *, pSave2, "bytes");
  unsigned long n1 = msg0(unsigned long, pSave1, "length");
  unsigned long n2 = msg0(unsigned long, pSave2, "length");
  unsigned long k = 0;
  while ( k < n1 && k < n2 && z1[k] == z2[k] )
    k++;
  printf("    second save differs at byte %lu of %lu/%lu:\n", k, n1, n2);
  printf("      first : %.*s\n", (int)(n1 - k > 90 ? 90 : n1 - k), z1 + k);
  printf("      second: %.*s\n", (int)(n2 - k > 90 ? 90 : n2 - k), z2 + k);
}

static const char *roundTripFile(RoundTrip *r, const char *zPath, int iFile,
                                 const char *zDump) {
  id pErr = 0;
  id data = msg1(id, cls("NSData"), "dataWithContentsOfFile:", id, beStr(zPath));
  if ( !data ) return "unreadable";
  r->source = newDoc();
  if ( !msg3(BOOL, r->source, "readFromData:ofType:error:", id, data, id, S("public.rtf"),
             id *, &pErr) )
    return "read-failed";
  id pShown = displayDocument(r);
  id zText = msg0(id, pShown, "string");
  if ( zDump ) {
    char zFile[1200];
    snprintf(zFile, sizeof(zFile), "%s/%d.txt", zDump, iFile);
    msg4(BOOL, zText, "writeToFile:atomically:encoding:error:", id, beStr(zFile), BOOL,
         NO, unsigned long, NSUTF8StringEncoding, id *, &pErr);
  }

  id pSave1 = msg2(id, r->source, "dataOfType:error:", id, S("public.rtf"), id *, &pErr);
  if ( !pSave1 ) return "save-failed";
  if ( zDump && rtfVerbose ) {
    char zFile[1200];
    snprintf(zFile, sizeof(zFile), "%s/%d.rtf", zDump, iFile);
    msg2(BOOL, pSave1, "writeToFile:atomically:", id, beStr(zFile), BOOL, NO);
  }
  r->reopened = newDoc();
  if ( !msg3(BOOL, r->reopened, "readFromData:ofType:error:", id, pSave1, id,
             S("public.rtf"), id *, &pErr) ) {
    return "reread-failed";
  }
  id pBack = beTestDocLoaded(r->reopened);
  r->text = msg1(BOOL, msg0(id, pBack, "string"), "isEqualToString:", id, zText);
  if ( rtfVerbose ) printf("# %s\n", zPath);
  if ( rtfVerbose && !r->text ) textDiff(zText, msg0(id, pBack, "string"));
  attrDiff(pShown, pBack, &r->lost);
  dictDiff(beTestDocAttr(r->source), beTestDocAttr(r->reopened), 0, 0, &r->properties);
  id pSave2 =
      msg2(id, r->reopened, "dataOfType:error:", id, S("public.rtf"), id *, &pErr);
  r->stable = pSave2 && msg1(BOOL, pSave1, "isEqualToData:", id, pSave2);
  if ( rtfVerbose && pSave2 && !r->stable ) compareSaveBytes(pSave1, pSave2);
  return "ok";
}

static void testFile(const char *zPath, int iFile, const char *zDump) {
  RoundTrip r = {0};
  const char *zStatus = roundTripFile(&r, zPath, iFile, zDump);
  printf("%s\t%lu\t%lld\t%lld\t%ld\t%d\t%d\t", zStatus, r.units, r.words, r.characters,
         r.attachments, r.shown, r.text);
  setPrint(&r.fixed);
  printf("\t");
  setPrint(&r.lost);
  printf("\t");
  setPrint(&r.properties);
  printf("\t%d\t%s\n", r.stable, zPath);
  if ( r.source ) {
    msg0(void, r.source, "close");
    msg0(void, r.source, "release");
  }
  if ( r.reopened ) {
    msg0(void, r.reopened, "close");
    msg0(void, r.reopened, "release");
  }
}

/*
** Run the test, if BESTEDIT_RTFTEST is set, and then exit.
*/
void beRtfTest(void) {
  const char *zList = getenv("BESTEDIT_RTFTEST");
  const char *zDump = getenv("BESTEDIT_RTFDUMP");
  FILE *pIn;                      /* The list of files */
  char zLine[2048];               /* One line of the list */
  int iFile = 0;                  /* Number of files seen */

  if ( zList == 0 || zList[0] == 0 ) return;
  if ( zDump && zDump[0] == 0 ) zDump = 0;
  rtfVerbose = getenv("BESTEDIT_RTFVERBOSE") != 0;
  pIn = fopen(zList, "r");
  if ( pIn == 0 ) {
    fprintf(stderr, "cannot open %s\n", zList);
    exit(1);
  }
  while ( fgets(zLine, sizeof(zLine), pIn) ) {
    size_t n = strlen(zLine);
    id pPool;
    while ( n > 0 && (zLine[n - 1] == '\n' || zLine[n - 1] == '\r') )
      zLine[--n] = 0;
    if ( n == 0 ) continue;
    pPool = beNew("NSAutoreleasePool");
    testFile(zLine, iFile++, zDump);
    msg0(void, pPool, "drain");
  }
  fclose(pIn);
  fflush(stdout);
  exit(0);
}
