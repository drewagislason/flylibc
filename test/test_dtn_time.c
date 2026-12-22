/*!************************************************************************************************
  @file test_dtn_time.c

  @brief  Unit tests for FlyDtnTime module
  @copyright 2026 Drew Gislason
  @ingroup test
*///***********************************************************************************************
#include "FlyTest.h"
#include "FlyDtnTime.h"

/*!------------------------------------------------------------------------------------------------
  Test leap-second table lookups across historical boundaries (1972..2026) and pre-1972.
*///-----------------------------------------------------------------------------------------------
void TcDtnLeapSeconds(void)
{
  FlyTestBegin();

  // Pre-1972 (1970-01-01 00:00:00 UTC) -> 10
  if(FlyDtnTimeLeapSeconds(0LL) != 10)
    FlyTestFailed();
  // Negative Unix time (1969-12-31 23:59:59.500 UTC) -> 10
  if(FlyDtnTimeLeapSeconds(-500LL) != 10)
    FlyTestFailed();

  // 1972-01-01 00:00:00 UTC -> 10
  if(FlyDtnTimeLeapSeconds(63072000000LL) != 10)
    FlyTestFailed();
  // 1999-01-01 00:00:00 UTC -> 32
  if(FlyDtnTimeLeapSeconds(915148800000LL) != 32)
    FlyTestFailed();
  // 2000-01-01 00:00:00 UTC (DTN epoch) -> 32
  if(FlyDtnTimeLeapSeconds(946684800000LL) != 32)
    FlyTestFailed();

  // 2006-01-01 boundary (32 -> 33)
  if(FlyDtnTimeLeapSeconds(1136073599999LL) != 32)
    FlyTestFailed();
  if(FlyDtnTimeLeapSeconds(1136073600000LL) != 33)
    FlyTestFailed();

  // 2009-01-01 boundary (33 -> 34)
  if(FlyDtnTimeLeapSeconds(1230767999999LL) != 33)
    FlyTestFailed();
  if(FlyDtnTimeLeapSeconds(1230768000000LL) != 34)
    FlyTestFailed();

  // 2012-07-01 boundary (34 -> 35)
  if(FlyDtnTimeLeapSeconds(1341100799999LL) != 34)
    FlyTestFailed();
  if(FlyDtnTimeLeapSeconds(1341100800000LL) != 35)
    FlyTestFailed();

  // 2015-07-01 boundary (35 -> 36)
  if(FlyDtnTimeLeapSeconds(1435708799999LL) != 35)
    FlyTestFailed();
  if(FlyDtnTimeLeapSeconds(1435708800000LL) != 36)
    FlyTestFailed();

  // 2017-01-01 boundary (36 -> 37)
  if(FlyDtnTimeLeapSeconds(1483228799999LL) != 36)
    FlyTestFailed();
  if(FlyDtnTimeLeapSeconds(1483228800000LL) != 37)
    FlyTestFailed();

  // 2026-12-18T19:49:04.123Z -> 37
  if(FlyDtnTimeLeapSeconds(1797623344123LL) != 37)
    FlyTestFailed();

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test exact conversion between Unix epoch milliseconds and DTN milliseconds, including negative
  (pre-2000), far past, far future, and leap-second boundaries.
*///-----------------------------------------------------------------------------------------------
void TcDtnEpochRoundTrip(void)
{
  static const int64_t aEpochs[] =
  {
    -62135596800000LL,  // 0001-01-01 00:00:00 UTC (far past)
    -1000000000000LL,   // ~1938
    -1LL,               // 1969-12-31 23:59:59.999 UTC
    0LL,                // 1970-01-01 00:00:00.000 UTC
    63072000000LL,      // 1972-01-01 00:00:00.000 UTC
    788918400000LL,     // 1995-01-01 00:00:00.000 UTC
    946684799999LL,     // 1999-12-31 23:59:59.999 UTC
    946684800000LL,     // 2000-01-01 00:00:00.000 UTC (DTN epoch)
    946684800001LL,     // 2000-01-01 00:00:00.001 UTC
    1136073599999LL,    // 1 ms before 2006 leap second
    1136073600000LL,    // 2006-01-01 00:00:00.000 UTC
    1483228799999LL,    // 1 ms before 2017 leap second
    1483228800000LL,    // 2017-01-01 00:00:00.000 UTC
    1797623344123LL,    // 2026-12-18T19:49:04.123Z
    4102444800000LL,    // 2100-01-01 00:00:00.000 UTC
    32503680000000LL    // 3000-01-01 00:00:00.000 UTC (far future)
  };
  unsigned      i;
  flydtntime_t  dtn;
  int64_t       back;

  FlyTestBegin();

  // DTN epoch itself maps to 0
  if(FlyDtnTimeFromEpoch(FLY_DTN_TIME_EPOCH_UNIX_MS) != 0)
    FlyTestFailed();

  // Known vector: 2026-12-18T19:49:04.123Z -> 850938549123
  dtn = FlyDtnTimeFromEpoch(1797623344123LL);
  if(dtn != 850938549123LL)
    FlyTestFailed();

  // Across the 2017-01-01 leap second, real elapsed DTN time is 1001 ms (not 1 ms)
  {
    flydtntime_t before = FlyDtnTimeFromEpoch(1483228799999LL);
    flydtntime_t after  = FlyDtnTimeFromEpoch(1483228800000LL);
    if(FlyDtnTimeDiff(after, before) != 1001LL)
      FlyTestFailed();

    // Every millisecond inside the inserted leap second clamps monotonically to 1483228799999
    if(FlyDtnTimeToEpoch(before + 1) != 1483228799999LL)
      FlyTestFailed();
    if(FlyDtnTimeToEpoch(before + 500) != 1483228799999LL)
      FlyTestFailed();
    if(FlyDtnTimeToEpoch(before + 1000) != 1483228799999LL)
      FlyTestFailed();
    if(FlyDtnTimeToEpoch(after) != 1483228800000LL)
      FlyTestFailed();
  }

  for(i = 0; i < NumElements(aEpochs); ++i)
  {
    dtn  = FlyDtnTimeFromEpoch(aEpochs[i]);
    back = FlyDtnTimeToEpoch(dtn);
    if(back != aEpochs[i])
    {
      FlyLogPrintf("Epoch round-trip failed at idx %u: in=%lld dtn=%lld back=%lld\n",
        i, (long long)aEpochs[i], (long long)dtn, (long long)back);
      FlyTestFailed();
    }
  }

  FlyTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Test FlyDtnTimeGet(), FlyDtnTimeDiff(), FlyDtnTimeDiffNow(), FlyDtnTimeMsSleep(), and StrIso.
*///-----------------------------------------------------------------------------------------------
void TcDtnNowDiffSleepIso(void)
{
  flydtntime_t  t1;
  flydtntime_t  t2;
  flydtntime_t  diff;
  char          szIso[FLY_DTN_TIME_ISO_SIZE];

  FlyTestBegin();

  // Current time must be after 2020-01-01 (about 631e9 ms since 2000-01-01)
  t1 = FlyDtnTimeGet();
  if(t1 <= 631152000000LL)
    FlyTestFailed();

  // Non-positive sleep must return cleanly without error
  FlyDtnTimeMsSleep(0);
  FlyDtnTimeMsSleep(-10);

  // Short sleep and diff
  FlyDtnTimeMsSleep(25);
  t2 = FlyDtnTimeGet();
  diff = FlyDtnTimeDiff(t2, t1);
  if((diff < 20) || (diff > 5000))
    FlyTestFailed();

  // Reverse diff is negative
  if(FlyDtnTimeDiff(t1, t2) != -diff)
    FlyTestFailed();

  // DiffNow should be >= 0
  if(FlyDtnTimeDiffNow(t1) < diff)
    FlyTestFailed();

  // ISO formatting
  FlyDtnTimeStrIso(850938549123LL, szIso, sizeof(szIso));
  if(strcmp(szIso, "2026-12-18T19:49:04.123Z") != 0)
  {
    FlyLogPrintf("ISO mismatch: got '%s'\n", szIso);
    FlyTestFailed();
  }

  // Unknown time -> "unknown"
  FlyDtnTimeStrIso(FLY_DTN_TIME_UNKNOWN, szIso, sizeof(szIso));
  if(strcmp(szIso, "unknown") != 0)
    FlyTestFailed();

  // Bounds safety on tiny / NULL buffers
  FlyDtnTimeStrIso(850938549123LL, NULL, 10);
  FlyDtnTimeStrIso(850938549123LL, szIso, 0);
  FlyDtnTimeStrIso(850938549123LL, szIso, 5);
  if(strcmp(szIso, "2026") != 0)
    FlyTestFailed();

  FlyTestEnd();
}

int main(int argc, const char *argv[])
{
  const char        szName[] = "test_dtn_time";
  const sTestCase_t aTestCases[] =
  {
    { "TcDtnLeapSeconds",     TcDtnLeapSeconds, NULL },
    { "TcDtnEpochRoundTrip",  TcDtnEpochRoundTrip, NULL },
    { "TcDtnNowDiffSleepIso", TcDtnNowDiffSleepIso, NULL }
  };
  hTestSuite_t      hSuite;
  int               ret;

  FlyTestInit(szName, argc, argv);
  hSuite = FlyTestNew(szName, NumElements(aTestCases), aTestCases);
  FlyTestRun(hSuite);
  ret = FlyTestSummary(hSuite);
  FlyTestFree(hSuite);

  return ret;
}
