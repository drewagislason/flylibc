/**************************************************************************************************
  FlyDtnTime.c - Delay-Tolerant Network Time
  Copyright 2026 Drew Gislason
  License: MIT <https://mit-license.org>
*///***********************************************************************************************
// gmtime_r(), nanosleep(): make POSIX/BSD functions visible even with -std=c99
// (_DEFAULT_SOURCE: Linux/glibc, _DARWIN_C_SOURCE: macOS)
#ifndef _DEFAULT_SOURCE
  #define _DEFAULT_SOURCE
#endif
#ifndef _DARWIN_C_SOURCE
  #define _DARWIN_C_SOURCE
#endif
#include "FlyDtnTime.h"
#include "FlyTime.h"
#include <time.h>

#ifndef FLY_DTN_TIME_GET
#define FLY_DTN_TIME_GET DtnGet
#endif

/*!
  @defgroup   FlyDtnTime  Delay-Tolerant Network Time

  This defines a small set of functions for getting, comparing, and converting DTN timestamps, as
  defined by Bundle Protocol Version 7 (RFC 9171, sections 4.2.6 and 4.2.7).

  DTN time is the number of TAI-rate milliseconds elapsed since the DTN Epoch,
  2000-01-01 00:00:00 UTC. Because DTN time advances at TAI rate (every second is counted,
  including leap seconds), elapsed time between two DTN timestamps is exact even across a UTC
  leap second.

  This API uses signed 64-bit integers (flydtntime_t), giving a range of about 292 million years
  into the past or future. A value of 0 (FLY_DTN_TIME_UNKNOWN) indicates the time is unknown per
  RFC 9171 section 4.2.6.

  Unix epoch time from the system clock (FlyTimeMsGet()) does not count leap seconds. Converting
  between Unix epoch milliseconds and DTN milliseconds adds or subtracts the cumulative leap
  seconds inserted relative to 2000-01-01 00:00:00 UTC (where TAI - UTC was 32 seconds).

  Small embedded systems (with no OS) may override FLY_DTN_TIME_GET at compile time to provide a
  custom clock source.

  Features:

  1. Embeddable: small footprint, no malloc(), redefine clock input via FLY_DTN_TIME_GET
  2. Signed 64-bit TAI-rate DTN time with IERS leap-second table (1972 through 2027-06-28)
  3. Exact conversion to/from Unix epoch milliseconds and ISO 8601 UTC formatting
*/

// UTC Unix time (in seconds) at which TAI - UTC stepped to the listed value.
// Source: IERS leap-seconds.list (valid through 28 June 2027).
typedef struct
{
  int64_t   utcSec;
  int       taiMinusUtc;
} flyDtnLeap_t;

static const flyDtnLeap_t sLeapTable[] =
{
  {   63072000LL, 10 },  // 1972-01-01
  {   78796800LL, 11 },  // 1972-07-01
  {   94694400LL, 12 },  // 1973-01-01
  {  126230400LL, 13 },  // 1974-01-01
  {  157766400LL, 14 },  // 1975-01-01
  {  189302400LL, 15 },  // 1976-01-01
  {  220924800LL, 16 },  // 1977-01-01
  {  252460800LL, 17 },  // 1978-01-01
  {  283996800LL, 18 },  // 1979-01-01
  {  315532800LL, 19 },  // 1980-01-01
  {  362793600LL, 20 },  // 1981-07-01
  {  394329600LL, 21 },  // 1982-07-01
  {  425865600LL, 22 },  // 1983-07-01
  {  489024000LL, 23 },  // 1985-07-01
  {  567993600LL, 24 },  // 1988-01-01
  {  631152000LL, 25 },  // 1990-01-01
  {  662688000LL, 26 },  // 1991-01-01
  {  709948800LL, 27 },  // 1992-07-01
  {  741484800LL, 28 },  // 1993-07-01
  {  773020800LL, 29 },  // 1994-07-01
  {  820454400LL, 30 },  // 1996-01-01
  {  867715200LL, 31 },  // 1997-07-01
  {  915148800LL, 32 },  // 1999-01-01
  { 1136073600LL, 33 },  // 2006-01-01
  { 1230768000LL, 34 },  // 2009-01-01
  { 1341100800LL, 35 },  // 2012-07-01
  { 1435708800LL, 36 },  // 2015-07-01
  { 1483228800LL, 37 }   // 2017-01-01
};

/*-------------------------------------------------------------------------------------------------
  Floor division by 1000 so negative millisecond values round toward the earlier second.
-------------------------------------------------------------------------------------------------*/
static int64_t DtnFloorSec(int64_t ms)
{
  int64_t sec = ms / 1000;
  if((ms < 0) && (ms % 1000 != 0))
    sec--;
  return sec;
}

/*-------------------------------------------------------------------------------------------------
  Default clock source using FlyTimeMsGet() and converting from Unix epoch ms to DTN time.
-------------------------------------------------------------------------------------------------*/
static flydtntime_t DtnGet(void)
{
  flytime_t epochMs = FlyTimeMsGet();
  return FlyDtnTimeFromEpoch((int64_t)epochMs);
}

/*!-----------------------------------------------------------------------------------------------
  Get TAI minus UTC in seconds at a given Unix epoch millisecond timestamp.

  The leap-second table covers 1972-01-01 (TAI - UTC = 10s) through the IERS bulletin expiring
  28 June 2027 (TAI - UTC = 37s since 2017-01-01). For timestamps prior to 1972-01-01, returns 10.

  @param    epochMs   Unix epoch time in milliseconds since 1970-01-01 00:00:00 UTC
  @return   TAI minus UTC in seconds (e.g., 32 at 2000-01-01, 37 since 2017-01-01)
*///-----------------------------------------------------------------------------------------------
int FlyDtnTimeLeapSeconds(int64_t epochMs)
{
  int64_t   utcSec = DtnFloorSec(epochMs);
  int       leap = sLeapTable[0].taiMinusUtc;
  unsigned  i;

  for(i = 0; i < NumElements(sLeapTable); ++i)
  {
    if(utcSec >= sLeapTable[i].utcSec)
      leap = sLeapTable[i].taiMinusUtc;
    else
      break;
  }

  return leap;
}

/*!-----------------------------------------------------------------------------------------------
  Return the current DTN time, in TAI-rate milliseconds since 2000-01-01 00:00:00 UTC.

  Note: 0 (FLY_DTN_TIME_UNKNOWN) means DTN time is not available (unknown).

  @return   current DTN time in milliseconds since 2000-01-01 00:00:00 UTC
*///-----------------------------------------------------------------------------------------------
flydtntime_t FlyDtnTimeGet(void)
{
  return FLY_DTN_TIME_GET();
}

/*!-----------------------------------------------------------------------------------------------
  Determine the signed time difference in milliseconds between two DTN times: timeMs1 - timeMs2.

  Because DTN time advances at TAI rate, this difference is the true elapsed time even across
  UTC leap seconds.

  @param    timeMs1   later (or first) DTN time in milliseconds
  @param    timeMs2   earlier (or second) DTN time in milliseconds
  @return   signed difference (timeMs1 - timeMs2) in milliseconds
*///-----------------------------------------------------------------------------------------------
flydtntime_t FlyDtnTimeDiff(flydtntime_t timeMs1, flydtntime_t timeMs2)
{
  return timeMs1 - timeMs2;
}

/*!-----------------------------------------------------------------------------------------------
  Determine the signed time difference in milliseconds from timeMs to the current DTN time:
  FlyDtnTimeGet() - timeMs.

  @param    timeMs    reference DTN time in milliseconds
  @return   elapsed milliseconds since timeMs, or FLY_DTN_TIME_UNKNOWN if current time is unknown
*///-----------------------------------------------------------------------------------------------
flydtntime_t FlyDtnTimeDiffNow(flydtntime_t timeMs)
{
  flydtntime_t now = FlyDtnTimeGet();
  if(now == FLY_DTN_TIME_UNKNOWN)
    return FLY_DTN_TIME_UNKNOWN;
  return now - timeMs;
}

/*!-----------------------------------------------------------------------------------------------
  Sleep for the specified number of milliseconds. Values <= 0 return immediately.

  @param    milliseconds   number of milliseconds to sleep
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyDtnTimeMsSleep(flydtntime_t milliseconds)
{
  if(milliseconds <= 0)
    return;
  FlyTimeMsSleep((flytime_t)milliseconds);
}

/*!-----------------------------------------------------------------------------------------------
  Convert Unix epoch milliseconds (since 1970-01-01 00:00:00 UTC, not counting leap seconds) to
  DTN time (TAI-rate milliseconds since 2000-01-01 00:00:00 UTC).

  Works for both positive (post-2000) and negative (pre-2000) DTN times.

  @param    epochMs   Unix epoch time in milliseconds since 1970-01-01 00:00:00 UTC
  @return   DTN time in milliseconds since 2000-01-01 00:00:00 UTC
*///-----------------------------------------------------------------------------------------------
flydtntime_t FlyDtnTimeFromEpoch(int64_t epochMs)
{
  int64_t leapDeltaMs = (int64_t)(FlyDtnTimeLeapSeconds(epochMs) - FLY_DTN_TIME_EPOCH_LEAP_SEC) * 1000LL;
  return (flydtntime_t)((epochMs - FLY_DTN_TIME_EPOCH_UNIX_MS) + leapDeltaMs);
}

/*!-----------------------------------------------------------------------------------------------
  Convert DTN time (TAI-rate milliseconds since 2000-01-01 00:00:00 UTC) to Unix epoch
  milliseconds (since 1970-01-01 00:00:00 UTC, not counting leap seconds).

  Because Unix epoch time cannot represent an inserted leap second (23:59:60), a DTN timestamp
  falling inside an inserted leap second is clamped to the last millisecond before the new day
  (23:59:59.999 UTC) so conversion remains monotonically non-decreasing.

  @param    dtnMs     DTN time in milliseconds since 2000-01-01 00:00:00 UTC
  @return   Unix epoch time in milliseconds since 1970-01-01 00:00:00 UTC
*///-----------------------------------------------------------------------------------------------
int64_t FlyDtnTimeToEpoch(flydtntime_t dtnMs)
{
  int i;

  for(i = (int)NumElements(sLeapTable) - 1; i >= 0; --i)
  {
    int64_t entryUtcMs = sLeapTable[i].utcSec * 1000LL;
    int64_t leapDeltaMs = (int64_t)(sLeapTable[i].taiMinusUtc - FLY_DTN_TIME_EPOCH_LEAP_SEC) * 1000LL;
    int64_t entryDtnMs = (entryUtcMs - FLY_DTN_TIME_EPOCH_UNIX_MS) + leapDeltaMs;

    if((int64_t)dtnMs >= entryDtnMs)
      return ((int64_t)dtnMs - leapDeltaMs) + FLY_DTN_TIME_EPOCH_UNIX_MS;

    // Check if dtnMs falls inside the inserted leap second just before this entry (for i > 0)
    if((i > 0) && ((int64_t)dtnMs >= (entryDtnMs - 1000LL)))
      return entryUtcMs - 1LL;
  }

  // Before 1972-01-01: use the initial table offset (TAI - UTC = 10s)
  {
    int64_t leapDeltaMs = (int64_t)(sLeapTable[0].taiMinusUtc - FLY_DTN_TIME_EPOCH_LEAP_SEC) * 1000LL;
    return ((int64_t)dtnMs - leapDeltaMs) + FLY_DTN_TIME_EPOCH_UNIX_MS;
  }
}

/*!-----------------------------------------------------------------------------------------------
  Format a DTN time as a UTC ISO 8601 string with milliseconds, e.g. "2026-12-22T19:49:04.123Z".

  If dtnMs is FLY_DTN_TIME_UNKNOWN (0), writes "unknown". Always NUL-terminates szDst when
  szDst != NULL and size > 0.

  @param    dtnMs     DTN time in milliseconds since 2000-01-01 00:00:00 UTC
  @param    szDst     destination buffer
  @param    size      size of szDst in bytes (use at least FLY_DTN_TIME_ISO_SIZE)
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlyDtnTimeStrIso(flydtntime_t dtnMs, char *szDst, size_t size)
{
  int64_t     epochMs;
  int64_t     sec64;
  time_t      utcSec;
  struct tm   tmUtc;
  unsigned    ms;

  if((szDst == NULL) || (size == 0))
    return;
  szDst[0] = '\0';

  if(dtnMs == FLY_DTN_TIME_UNKNOWN)
  {
    snprintf(szDst, size, "unknown");
    szDst[size - 1] = '\0';
    return;
  }

  epochMs = FlyDtnTimeToEpoch(dtnMs);
  sec64 = DtnFloorSec(epochMs);
  ms = (unsigned)(epochMs - sec64 * 1000LL);
  utcSec = (time_t)sec64;
  if(gmtime_r(&utcSec, &tmUtc) == NULL)
    return;

  snprintf(szDst, size, "%04d-%02d-%02dT%02d:%02d:%02d.%03uZ",
    tmUtc.tm_year + 1900, tmUtc.tm_mon + 1, tmUtc.tm_mday,
    tmUtc.tm_hour, tmUtc.tm_min, tmUtc.tm_sec, ms);
  szDst[size - 1] = '\0';
}
