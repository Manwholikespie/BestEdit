#ifndef BE_EDITOR_H
#define BE_EDITOR_H
#include "bestedit.h"
#include "cocoa.h"
/*
** Each open document is represented by an instance of the following
** structure.
*/
typedef struct Editor Editor;
struct Editor {
  id pText;               /* The NSTextView.  NULL until the window exists */
  id pCount;              /* Label showing the word count */
  id pClock;              /* Label showing the session timer */
  id pButton;             /* Button that starts and pauses the timer */
  id pLoaded;             /* Text read from a file but not yet displayed */
  id pDocAttr;            /* Document-wide attributes read from the file */
  int bRich;              /* True for rich text.  False for plain text */
  int bLoading;           /* True while text from a file is being installed */
  i64 nWord;              /* Number of words in the document */
  i64 nChar;              /* Number of characters in the document */
  Editor *pNext;          /* Next in the list of all editors */
};

Editor *docEditor(id document);

void docMakeWindow(id, SEL);
void edInstall(Editor *);
void edShowCount(Editor *, int showSelection);
void edRecount(Editor *);
void edShowTime(Editor *, id label, int running);

int docTypeIsRich(id type);
BOOL docRead(id, SEL, id data, id type, id *error);
id docData(id, SEL, id type, id *error);
id docWritableTypes(id, SEL, unsigned long operation);
void docSetError(id *error, long code);
#endif
