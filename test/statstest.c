#include "testcheck.h"
#include <string.h>
#include <stdio.h>

/*
** A settable clock for the statistics tests.
*/
static time_t tFake;
static time_t fakeNow(void) { return tFake; }

/*
** Set the fake clock to noon, local time, on the given date.
*/
static void setDate(int Y, int M, int D) {
  struct tm s;
  memset(&s, 0, sizeof(s));
  s.tm_year = Y - 1900;
  s.tm_mon = M - 1;
  s.tm_mday = D;
  s.tm_hour = 12;
  s.tm_isdst = -1;
  tFake = mktime(&s);
}

static void seedStats(void) {

  /* Something written long ago: outside the year */
  setDate(2025, 11, 30);
  beStatsAddWords(9999, 0);

  /* 2025-12-01 is the first day covered by the year report */
  setDate(2025, 12, 1);
  beStatsAddWords(1000, 0);
  beStatsAddSeconds(3600);

  /* 31 days ago: outside the month, inside the year */
  setDate(2026, 10, 11);
  beStatsAddWords(400, 100);

  /* 29 days ago: the first day of the month report */
  setDate(2026, 10, 13);
  beStatsAddWords(200, 0);
  beStatsAddSeconds(600);

  /* 6 days ago: the first day of the week report */
  setDate(2026, 11, 5);
  beStatsAddWords(50, 0);
  beStatsAddWords(0, 20);
  beStatsAddSeconds(300);

  /* A day with time but no words */
  setDate(2026, 11, 9);
  beStatsAddSeconds(120);

  /* Today */
  setDate(2026, 11, 11);
  beStatsAddWords(500, 0);
  beStatsAddWords(0, 40);
  beStatsAddSeconds(1500);
  beStatsAddWords(0, 0);
  beStatsAddSeconds(0);
}

static void checkWeek(void) {
  StatsReport r;
  /* The week */
  EXPECT_INT(beStatsReport(BE_WEEK, &r), 0);
  EXPECT_INT(r.nBucket, 7);
  EXPECT_INT(r.nDay, 7);
  EXPECT_STR(r.a[0].zKey, "2026-11-05");
  EXPECT_STR(r.a[0].zLabel, "Thu");
  EXPECT_STR(r.a[0].zLong, "Thu, Nov 5");
  EXPECT_STR(r.a[6].zKey, "2026-11-11");
  EXPECT_STR(r.a[6].zLabel, "Wed");
  EXPECT_INT(r.a[0].nWord, 30);
  EXPECT_INT(r.a[0].nSec, 300);
  EXPECT_INT(r.a[1].nWord, 0);
  EXPECT_INT(r.a[4].nSec, 120);
  EXPECT_INT(r.a[6].nWord, 460);
  EXPECT_INT(r.a[6].nSec, 1500);
  EXPECT_INT(r.nAdded, 550);
  EXPECT_INT(r.nDeleted, 60);
  EXPECT_INT(r.nWord, 490);
  EXPECT_INT(r.nSec, 1920);
  EXPECT_INT(r.nActive, 3);
  EXPECT_INT(r.nPrevWord, 0);
  EXPECT_INT(r.nPrevSec, 0);
}

static void checkMonth(void) {
  StatsReport r;
  /* The month */
  EXPECT_INT(beStatsReport(BE_MONTH, &r), 0);
  EXPECT_INT(r.nBucket, 30);
  EXPECT_INT(r.nDay, 30);
  EXPECT_STR(r.a[0].zKey, "2026-10-13");
  EXPECT_STR(r.a[0].zLabel, "Oct 13");
  EXPECT_STR(r.a[29].zKey, "2026-11-11");
  EXPECT_INT(r.a[0].nWord, 200);
  EXPECT_INT(r.a[23].nWord, 30);
  EXPECT_INT(r.nWord, 690);
  EXPECT_INT(r.nSec, 2520);
  EXPECT_INT(r.nActive, 4);
  EXPECT_INT(r.nPrevWord, 300);
  EXPECT_INT(r.nPrevSec, 0);
}

static void checkYear(void) {
  StatsReport r;
  /* The year */
  EXPECT_INT(beStatsReport(BE_YEAR, &r), 0);
  EXPECT_INT(r.nBucket, 12);
  EXPECT_INT(r.nDay, 346);
  EXPECT_STR(r.a[0].zKey, "2025-12");
  EXPECT_STR(r.a[0].zLabel, "Dec");
  EXPECT_STR(r.a[0].zLong, "December 2025");
  EXPECT_STR(r.a[11].zKey, "2026-11");
  EXPECT_INT(r.a[0].nWord, 1000);
  EXPECT_INT(r.a[0].nSec, 3600);
  EXPECT_INT(r.a[10].nWord, 500);
  EXPECT_INT(r.a[11].nWord, 490);
  EXPECT_INT(r.a[11].nSec, 1920);
  EXPECT_INT(r.nWord, 1990);
  EXPECT_INT(r.nSec, 6120);
  EXPECT_INT(r.nActive, 6);
  EXPECT_INT(r.nPrevWord, 9999);
  EXPECT_INT(r.nPrevSec, 0);
}

static void checkPeriodBoundaries(void) {
  StatsReport r;
  /* The week that ended on 2026-10-19 follows one with 300 net words */
  setDate(2026, 10, 19);
  EXPECT_INT(beStatsReport(BE_WEEK, &r), 0);
  EXPECT_INT(r.nWord, 200);
  EXPECT_INT(r.nPrevWord, 300);
  EXPECT_INT(r.nPrevSec, 0);
  setDate(2026, 11, 11);

  /* Month arithmetic at the end of a long month, and in January */
  setDate(2026, 3, 31);
  EXPECT_INT(beStatsReport(BE_YEAR, &r), 0);
  EXPECT_STR(r.a[0].zKey, "2025-04");
  EXPECT_STR(r.a[10].zKey, "2026-02");
  EXPECT_STR(r.a[11].zKey, "2026-03");
  EXPECT_INT(r.nDay, 365);
  setDate(2026, 1, 1);
  EXPECT_INT(beStatsReport(BE_WEEK, &r), 0);
  EXPECT_STR(r.a[0].zKey, "2025-12-26");
}

/*
** Tests of the statistics database.
*/
void testStats(const char *zFile) {
  StatsReport r;                  /* A report */

  remove(zFile);
  beStatsSetClock(fakeNow);

  /* Reports are well-formed even with no database */
  setDate(2026, 11, 11);
  EXPECT_INT(beStatsAddWords(5, 0), 0);
  EXPECT_INT(beStatsReport(BE_WEEK, &r), 0);
  EXPECT_INT(r.nBucket, 7);
  EXPECT_INT(r.nWord, 0);
  EXPECT_STR(r.a[6].zKey, "2026-11-11");

  EXPECT_INT(beStatsOpen(zFile), 0);

  seedStats();
  checkWeek();
  checkMonth();
  checkYear();
  checkPeriodBoundaries();
  /* The data survives closing and reopening the database */
  beStatsClose();
  EXPECT_INT(beStatsOpen(zFile), 0);
  setDate(2026, 11, 11);
  EXPECT_INT(beStatsReport(BE_WEEK, &r), 0);
  EXPECT_INT(r.nWord, 490);
  beStatsClose();
  beStatsSetClock(0);
}
