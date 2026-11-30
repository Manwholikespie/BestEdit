#ifndef BE_UIEDITOR_H
#define BE_UIEDITOR_H
#include "cocoa.h"
void uiCheck(int, const char *);
void uiSnapshot(id, const char *);
id uiOutUrl(const char *);
void uiTestInitialEdits(void);
void uiCaptureEditor(void);
void uiTestUndoAndSave(void);
void uiTestOpenFiles(void);
void uiTestPlainSave(void);
void uiTestListFiles(void);
#endif
