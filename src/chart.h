#ifndef BE_CHART_H
#define BE_CHART_H
#include "bestedit.h"
#include "cocoa.h"
/*
** The layout of a panel.  The plot is the rectangle that the bars
** stand in.  To its right is a gutter for the labels of the grid
** lines, and below it is a strip for the labels of the bars.
*/
#define CHART_GUTTER 46.0      /* Width of the gutter */
#define CHART_BOTTOM 22.0      /* Height of the strip of labels */
#define CHART_HEAD   92.0      /* Height of the text above the plot */

/*
** What a chart measures.
*/
#define CHART_WORDS 0
#define CHART_TIME  1

/*
** Each panel is described by an instance of the following structure.
*/
typedef struct Chart Chart;
struct Chart {
  int eUnit;                      /* CHART_WORDS or CHART_TIME */
  int iHover;                     /* Bar under the mouse, or -1 for none */
  const StatsReport *pReport;     /* The data to display */
};

void chartRegister(void);
id chartNew(NSRect, int, const StatsReport *);
Chart *chartState(id);
void chartHeader(Chart *, NSRect);
id chartAttr(id, const char *);
double chartText(const char *, double, double, int, id);
char *chartFormat(int, i64, char *);
#endif
